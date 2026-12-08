// Copyright 2026 The Alerse Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include <map>
#include <memory>
#include <string>
#include <utility>

#include "base/functional/bind.h"
#include "base/memory/raw_ptr.h"
#include "base/memory/weak_ptr.h"
#include "base/values.h"
#include "build/build_config.h"
#include "chrome/browser/alerse_agent/alerse_agent.h"
#include "chrome/browser/alerse_agent/alerse_agent_tools.h"
#include "chrome/browser/alerse_agent/alerse_mcp.h"
#include "chrome/browser/chrome_browser_main_extra_parts.h"

#if BUILDFLAG(IS_POSIX) || BUILDFLAG(IS_WIN)
#include "base/files/file_path.h"
#include "base/logging.h"
#include "base/path_service.h"
#include "base/task/sequenced_task_runner.h"
#include "base/task/thread_pool.h"
#include "base/threading/sequence_bound.h"
#include "base/threading/thread.h"
#include "chrome/browser/alerse_agent/alerse_agent_server.h"
#include "chrome/browser/browser_process.h"
#include "chrome/browser/headless/headless_mode_util.h"
#include "chrome/browser/ui/tabs/alerse_agent_prefs.h"
#include "chrome/common/chrome_paths.h"
#include "components/prefs/pref_service.h"
#include "net/base/net_errors.h"
#endif

#if BUILDFLAG(IS_WIN)
#include "base/base_paths.h"
#include "base/files/file_util.h"
#include "base/task/task_traits.h"
#endif

namespace alerse::agent {

namespace {

#if BUILDFLAG(IS_WIN)
constexpr char kShimName[] = "alerse-mcp.exe";

// Puts the shim at `to` unless it is there already. A copy that an MCP client
// is running cannot be overwritten, but it can be renamed.
void CopyShim(const base::FilePath& from, const base::FilePath& to) {
  if (!base::PathExists(from) || base::ContentsEqual(from, to)) {
    return;
  }
  const base::FilePath old = to.AddExtensionASCII("old");
  base::DeleteFile(old);
  if (base::PathExists(to) && !base::Move(to, old)) {
    LOG(WARNING) << "Alerse agent: cannot replace " << to;
    return;
  }
  if (!base::CopyFile(from, to)) {
    LOG(WARNING) << "Alerse agent: cannot copy alerse-mcp to " << to;
  }
}
#endif

#if BUILDFLAG(IS_POSIX) || BUILDFLAG(IS_WIN)

// The sessions of the socket's connections, on the UI thread.
class AgentService : public ChromeBrowserMainExtraParts {
 public:
  AgentService() = default;
  AgentService(const AgentService&) = delete;
  AgentService& operator=(const AgentService&) = delete;
  ~AgentService() override = default;

  // ChromeBrowserMainExtraParts:
  void PostBrowserStart() override {
    PrefService* local_state = g_browser_process->local_state();
    base::FilePath user_data;
    if (headless::IsHeadlessMode() || !local_state ||
        !local_state->GetBoolean(kAgentEnabledPref) ||
        !base::PathService::Get(chrome::DIR_USER_DATA, &user_data)) {
      return;
    }
    tools_ = std::make_unique<AgentTools>();
    thread_ = std::make_unique<base::Thread>("AlerseAgent");
    if (!thread_->StartWithOptions(
            base::Thread::Options(base::MessagePumpType::IO, 0))) {
      thread_.reset();
      return;
    }
    server_ = base::SequenceBound<AgentServer>(
        thread_->task_runner(), base::SequencedTaskRunner::GetCurrentDefault(),
        base::BindRepeating(&AgentService::OnMessage,
                            weak_factory_.GetWeakPtr()),
        base::BindRepeating(&AgentService::OnEnd, weak_factory_.GetWeakPtr()),
        base::BindRepeating(&AgentService::OnClosed,
                            weak_factory_.GetWeakPtr()));
#if BUILDFLAG(IS_WIN)
    const base::FilePath path = user_data.AppendASCII(kAgentEndpointName);
    // alerse-mcp.exe ships in the version directory, which changes with every
    // update; MCP clients run it from the user data directory instead.
    base::FilePath module_dir;
    if (base::PathService::Get(base::DIR_MODULE, &module_dir)) {
      base::ThreadPool::PostTask(
          FROM_HERE, {base::MayBlock(), base::TaskPriority::BEST_EFFORT},
          base::BindOnce(&CopyShim, module_dir.AppendASCII(kShimName),
                         user_data.AppendASCII(kShimName)));
    }
#else
    const base::FilePath path = user_data.AppendASCII(kAgentSocketName);
#endif
    server_.AsyncCall(&AgentServer::Start)
        .WithArgs(path)
        .Then(base::BindOnce(
            [](base::FilePath path, int result) {
              if (result != net::OK) {
                LOG(ERROR) << "Alerse agent: cannot listen at " << path << ": "
                           << net::ErrorToString(result);
              }
            },
            path));
  }

  void PostMainMessageLoopRun() override {
    connections_.clear();
    tools_.reset();
    server_.Reset();
    if (thread_) {
      // Joined where blocking is allowed; the server's deletion, queued
      // above, runs first and removes the socket file. Joining a thread
      // waits on a sync primitive, which MayBlock alone does not allow.
      base::ThreadPool::PostTask(
          FROM_HERE, {base::MayBlock(), base::WithBaseSyncPrimitives()},
          base::BindOnce([](std::unique_ptr<base::Thread> thread) {},
                         std::move(thread_)));
    }
  }

 private:
  // One connection's session; counts the tool calls it waits on, so that a
  // client that sent all it will is closed only once it has its answers.
  class Connection : public McpSession::Delegate {
   public:
    Connection(AgentService* service, int id)
        : service_(service),
          id_(id),
          session_(this,
                   base::BindRepeating(&AgentService::Send,
                                       service->weak_factory_.GetWeakPtr(),
                                       id)) {}

    McpSession& session() { return session_; }
    bool idle() const { return calls_ == 0; }
    bool ended() const { return ended_; }
    void set_ended() { ended_ = true; }

    // McpSession::Delegate:
    base::ListValue ListTools() override {
      return service_->tools_->ListTools();
    }
    bool HasTool(std::string_view name) override {
      return service_->tools_->HasTool(name);
    }
    void CallTool(const ClientInfo& client,
                  const std::string& name,
                  const base::DictValue& arguments,
                  ToolDone done) override {
      ++calls_;
      service_->tools_->CallTool(
          client, name, arguments,
          base::BindOnce(
              [](base::WeakPtr<Connection> self, ToolDone done,
                 ToolResult result) {
                std::move(done).Run(std::move(result));
                if (self) {
                  --self->calls_;
                  self->service_->MaybeClose(self->id_);
                }
              },
              weak_factory_.GetWeakPtr(), std::move(done)));
    }

   private:
    raw_ptr<AgentService> service_;
    const int id_;
    McpSession session_;
    int calls_ = 0;
    bool ended_ = false;
    base::WeakPtrFactory<Connection> weak_factory_{this};
  };

  void OnMessage(int id, std::string message) {
    std::unique_ptr<Connection>& connection = connections_[id];
    if (!connection) {
      connection = std::make_unique<Connection>(this, id);
    }
    connection->session().HandleMessage(message);
  }

  void OnEnd(int id) {
    auto it = connections_.find(id);
    if (it == connections_.end()) {
      server_.AsyncCall(&AgentServer::Close).WithArgs(id);
      return;
    }
    it->second->set_ended();
    MaybeClose(id);
  }

  void MaybeClose(int id) {
    auto it = connections_.find(id);
    if (it != connections_.end() && it->second->ended() && it->second->idle()) {
      server_.AsyncCall(&AgentServer::Close).WithArgs(id);
    }
  }

  void OnClosed(int id) { connections_.erase(id); }

  void Send(int id, std::string message) {
    server_.AsyncCall(&AgentServer::Send).WithArgs(id, std::move(message));
  }

  std::unique_ptr<AgentTools> tools_;
  std::unique_ptr<base::Thread> thread_;
  base::SequenceBound<AgentServer> server_;
  std::map<int, std::unique_ptr<Connection>> connections_;
  base::WeakPtrFactory<AgentService> weak_factory_{this};
};

#else

// No agent socket on this platform yet (docs/adr/0004-agent-mcp.md).
class AgentService : public ChromeBrowserMainExtraParts {};

#endif  // BUILDFLAG(IS_POSIX) || BUILDFLAG(IS_WIN)

}  // namespace

std::unique_ptr<ChromeBrowserMainExtraParts> CreateAgentService() {
  return std::make_unique<AgentService>();
}

}  // namespace alerse::agent
