// Copyright 2026 The Alerse Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "chrome/browser/alerse_agent/alerse_agent_server.h"

#include <utility>
#include <vector>

#include "base/containers/circular_deque.h"
#include "base/files/file_util.h"
#include "base/functional/bind.h"
#include "base/logging.h"
#include "base/memory/raw_ptr.h"
#include "base/task/sequenced_task_runner.h"
#include "build/build_config.h"
#include "chrome/browser/alerse_agent/alerse_mcp.h"
#include "net/base/io_buffer.h"
#include "net/base/net_errors.h"
#include "net/socket/stream_socket.h"
#include "net/traffic_annotation/network_traffic_annotation.h"

#if BUILDFLAG(IS_WIN)
#include "base/files/important_file_writer.h"
#include "base/rand_util.h"
#include "base/strings/string_number_conversions.h"
#include "net/base/ip_address.h"
#include "net/base/ip_endpoint.h"
#include "net/log/net_log_source.h"
#include "net/socket/tcp_server_socket.h"
#else
#include <unistd.h>

#include "net/socket/unix_domain_server_socket_posix.h"
#endif

namespace alerse::agent {

namespace {

constexpr int kReadBufferBytes = 64 * 1024;
// More at once is a runaway client.
constexpr size_t kMaxConnections = 16;

constexpr net::NetworkTrafficAnnotationTag kTrafficAnnotation =
    net::DefineNetworkTrafficAnnotation("alerse_agent_socket", R"(
      semantics {
        sender: "Alerse agent socket"
        description:
          "Answers an AI agent on this computer, such as Claude Code, that "
          "connected to Alerse's agent socket through alerse-mcp."
        trigger: "A request from the connected program."
        data: "Tabs, history and page text the user allowed the agent."
        destination: LOCAL
      }
      policy {
        cookies_allowed: NO
        setting: "Settings: the agent socket switch (alerse.agent.enabled)."
        policy_exception_justification: "A local socket of Alerse's own."
      })");

#if !BUILDFLAG(IS_WIN)
// Only the user the browser runs as may connect.
bool SameUser(const net::UnixDomainServerSocket::Credentials& credentials) {
  return credentials.user_id == geteuid();
}
#endif

}  // namespace

// One client: reads lines, writes answers in order.
class AgentServer::Connection {
 public:
  Connection(AgentServer* server,
             int id,
             std::unique_ptr<net::StreamSocket> socket,
             std::string token)
      : server_(server),
        id_(id),
        socket_(std::move(socket)),
        token_(std::move(token)) {}

  void Start() { Read(); }

  void Send(std::string message) {
    if (closing_) {
      return;
    }
    message.push_back('\n');
    queue_.push_back(std::move(message));
    if (!writing_) {
      Write();
    }
  }

  void Close() {
    closing_ = true;
    if (!writing_) {
      Finish();
    }
  }

 private:
  void Read() {
    read_buffer_ =
        base::MakeRefCounted<net::IOBufferWithSize>(kReadBufferBytes);
    const int result = socket_->Read(
        read_buffer_.get(), kReadBufferBytes,
        base::BindOnce(&Connection::OnRead, weak_factory_.GetWeakPtr()));
    if (result != net::ERR_IO_PENDING) {
      OnRead(result);
    }
  }

  void OnRead(int result) {
    if (result == 0) {
      // The client sent all it will. Its answers still go out: the server
      // is told, and closes once it has none left to give.
      server_->reply_runner_->PostTask(FROM_HERE,
                                       base::BindOnce(server_->on_end_, id_));
      return;
    }
    if (result < 0) {
      Finish();
      return;
    }
    std::vector<std::string> lines;
    if (!framer_.Append(
            std::string_view(read_buffer_->data(), static_cast<size_t>(result)),
            &lines)) {
      LOG(WARNING) << "Alerse agent: a message over the size limit";
      Finish();
      return;
    }
    for (std::string& line : lines) {
      if (!token_.empty()) {
        if (line != token_) {
          LOG(WARNING) << "Alerse agent: a connection without the token";
          Finish();
          return;
        }
        token_.clear();
        continue;
      }
      server_->reply_runner_->PostTask(
          FROM_HERE,
          base::BindOnce(server_->on_message_, id_, std::move(line)));
    }
    Read();
  }

  void Write() {
    if (!write_buffer_) {
      if (queue_.empty()) {
        writing_ = false;
        if (closing_) {
          Finish();
        }
        return;
      }
      std::string message = std::move(queue_.front());
      queue_.pop_front();
      const size_t size = message.size();
      write_buffer_ = base::MakeRefCounted<net::DrainableIOBuffer>(
          base::MakeRefCounted<net::StringIOBuffer>(std::move(message)), size);
    }
    writing_ = true;
    const int result = socket_->Write(
        write_buffer_.get(), write_buffer_->BytesRemaining(),
        base::BindOnce(&Connection::OnWritten, weak_factory_.GetWeakPtr()),
        kTrafficAnnotation);
    if (result != net::ERR_IO_PENDING) {
      OnWritten(result);
    }
  }

  void OnWritten(int result) {
    if (result < 0) {
      Finish();
      return;
    }
    write_buffer_->DidConsume(result);
    if (write_buffer_->BytesRemaining() == 0) {
      write_buffer_.reset();
    }
    Write();
  }

  // Deletes this connection.
  void Finish() { server_->OnConnectionDone(id_); }

  raw_ptr<AgentServer> server_;
  const int id_;
  std::unique_ptr<net::StreamSocket> socket_;
  // Expected as the first line, then cleared.
  std::string token_;
  LineFramer framer_;
  scoped_refptr<net::IOBufferWithSize> read_buffer_;
  base::circular_deque<std::string> queue_;
  scoped_refptr<net::DrainableIOBuffer> write_buffer_;
  bool writing_ = false;
  bool closing_ = false;
  base::WeakPtrFactory<Connection> weak_factory_{this};
};

AgentServer::AgentServer(scoped_refptr<base::SequencedTaskRunner> reply_runner,
                         MessageCallback on_message,
                         EndCallback on_end,
                         ClosedCallback on_closed)
    : reply_runner_(std::move(reply_runner)),
      on_message_(std::move(on_message)),
      on_end_(std::move(on_end)),
      on_closed_(std::move(on_closed)) {}

AgentServer::~AgentServer() {
  connections_.clear();
  socket_.reset();
  if (!path_.empty()) {
    base::DeleteFile(path_);
  }
}

#if BUILDFLAG(IS_WIN)
int AgentServer::Start(const base::FilePath& path) {
  auto socket =
      std::make_unique<net::TCPServerSocket>(nullptr, net::NetLogSource());
  int result =
      socket->Listen(net::IPEndPoint(net::IPAddress::IPv4Localhost(), 0),
                     /*backlog=*/4, /*ipv6_only=*/std::nullopt);
  net::IPEndPoint address;
  if (result == net::OK) {
    result = socket->GetLocalAddress(&address);
  }
  if (result != net::OK) {
    return result;
  }
  token_ = base::HexEncode(base::RandBytesAsVector(32));
  // Only the user owns the user data directory: another user on this
  // computer reaches the port but cannot read the token. Written whole, so
  // alerse-mcp never reads half of it.
  if (!base::ImportantFileWriter::WriteFileAtomically(
          path, base::NumberToString(address.port()) + " " + token_ + "\n")) {
    return net::ERR_ACCESS_DENIED;
  }
  path_ = path;
  socket_ = std::move(socket);
  Accept();
  return net::OK;
}
#else
int AgentServer::Start(const base::FilePath& path) {
  // A socket file left by a browser that crashed. Only one browser runs on
  // a user data directory (the process singleton), so it is not in use.
  base::DeleteFile(path);
  auto socket = std::make_unique<net::UnixDomainServerSocket>(
      base::BindRepeating(&SameUser), /*use_abstract_namespace=*/false);
  const int result = socket->BindAndListen(path.value(), /*backlog=*/4);
  if (result != net::OK) {
    return result;
  }
  socket_ = std::move(socket);
  path_ = path;
  // The user data directory is the owner's already; the socket too.
  if (!base::SetPosixFilePermissions(path, 0600)) {
    socket_.reset();
    base::DeleteFile(path);
    path_.clear();
    return net::ERR_ACCESS_DENIED;
  }
  Accept();
  return net::OK;
}
#endif  // BUILDFLAG(IS_WIN)

void AgentServer::Send(int connection, std::string message) {
  auto it = connections_.find(connection);
  if (it != connections_.end()) {
    it->second->Send(std::move(message));
  }
}

void AgentServer::Close(int connection) {
  auto it = connections_.find(connection);
  if (it != connections_.end()) {
    it->second->Close();
  }
}

void AgentServer::Accept() {
  const int result = socket_->Accept(
      &accepted_,
      base::BindOnce(&AgentServer::OnAccepted, weak_factory_.GetWeakPtr()));
  if (result != net::ERR_IO_PENDING) {
    // Posted: a run of connections already waiting must not recurse.
    base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
        FROM_HERE, base::BindOnce(&AgentServer::OnAccepted,
                                  weak_factory_.GetWeakPtr(), result));
  }
}

void AgentServer::OnAccepted(int result) {
  if (result != net::OK) {
    // Peers of another user never get here: the socket drops them itself.
    LOG(ERROR) << "Alerse agent: the socket stopped accepting: "
               << net::ErrorToString(result);
    return;
  }
  if (connections_.size() >= kMaxConnections) {
    accepted_.reset();
  } else {
    const int id = next_id_++;
    auto connection =
        std::make_unique<Connection>(this, id, std::move(accepted_), token_);
    Connection* started = connection.get();
    connections_[id] = std::move(connection);
    started->Start();
  }
  Accept();
}

void AgentServer::OnConnectionDone(int id) {
  // Later: the connection may be in one of its own calls.
  base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
      FROM_HERE, base::BindOnce(
                     [](base::WeakPtr<AgentServer> server, int id) {
                       if (server && server->connections_.erase(id)) {
                         server->reply_runner_->PostTask(
                             FROM_HERE, base::BindOnce(server->on_closed_, id));
                       }
                     },
                     weak_factory_.GetWeakPtr(), id));
}

}  // namespace alerse::agent
