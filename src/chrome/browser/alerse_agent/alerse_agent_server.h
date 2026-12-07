// Copyright 2026 The Alerse Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CHROME_BROWSER_ALERSE_AGENT_ALERSE_AGENT_SERVER_H_
#define CHROME_BROWSER_ALERSE_AGENT_ALERSE_AGENT_SERVER_H_

// The agent socket (docs/adr/0004-agent-mcp.md): a Unix domain socket in
// the user data directory, readable and writable by its owner only, that
// takes one MCP session per connection. It moves lines; the session lives
// on the UI thread. Lives on a thread with an IO message pump.

#include <map>
#include <memory>
#include <string>

#include "base/files/file_path.h"
#include "base/functional/callback.h"
#include "base/memory/scoped_refptr.h"
#include "base/memory/weak_ptr.h"
#include "base/task/sequenced_task_runner.h"

namespace net {
class StreamSocket;
class UnixDomainServerSocket;
}  // namespace net

namespace alerse::agent {

// The socket's file in the user data directory; alerse-mcp looks for it
// there.
inline constexpr char kAgentSocketName[] = "AgentSocket";

class AgentServer {
 public:
  // Both run on `reply_runner`: a line from `connection`, and the end of
  // `connection` (it closed, or the server stopped it).
  using MessageCallback =
      base::RepeatingCallback<void(int connection, std::string message)>;
  using ClosedCallback = base::RepeatingCallback<void(int connection)>;
  // The peer sent all it will (it half-closed): the server closes the
  // connection once Close() is called and what was sent has gone out.
  using EndCallback = base::RepeatingCallback<void(int connection)>;

  AgentServer(scoped_refptr<base::SequencedTaskRunner> reply_runner,
              MessageCallback on_message,
              EndCallback on_end,
              ClosedCallback on_closed);
  AgentServer(const AgentServer&) = delete;
  AgentServer& operator=(const AgentServer&) = delete;
  ~AgentServer();

  // Listens at `path`; a net error code, net::OK when it listens.
  int Start(const base::FilePath& path);

  // Sends `message` and a "\n".
  void Send(int connection, std::string message);
  // Closes `connection` once what was sent has been written.
  void Close(int connection);

 private:
  class Connection;

  void Accept();
  void OnAccepted(int result);
  void OnConnectionDone(int id);

  scoped_refptr<base::SequencedTaskRunner> reply_runner_;
  MessageCallback on_message_;
  EndCallback on_end_;
  ClosedCallback on_closed_;
  base::FilePath path_;
  std::unique_ptr<net::UnixDomainServerSocket> socket_;
  std::unique_ptr<net::StreamSocket> accepted_;
  std::map<int, std::unique_ptr<Connection>> connections_;
  int next_id_ = 1;
  base::WeakPtrFactory<AgentServer> weak_factory_{this};
};

}  // namespace alerse::agent

#endif  // CHROME_BROWSER_ALERSE_AGENT_ALERSE_AGENT_SERVER_H_
