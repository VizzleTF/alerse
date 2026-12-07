// Copyright 2026 The Alerse Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CHROME_BROWSER_ALERSE_AGENT_ALERSE_MCP_H_
#define CHROME_BROWSER_ALERSE_AGENT_ALERSE_MCP_H_

// The Model Context Protocol of the agent socket (docs/adr/0004-agent-mcp.md):
// JSON-RPC 2.0 messages, one per line, as MCP's stdio transport frames them,
// so that alerse-mcp only copies bytes. Nothing here touches the browser; the
// tools are the delegate's.

#include <string>
#include <string_view>
#include <vector>

#include "base/functional/callback.h"
#include "base/memory/raw_ptr.h"
#include "base/memory/weak_ptr.h"
#include "base/values.h"

namespace alerse::agent {

// The protocol versions this server speaks, newest first. A client asking
// for another gets the newest.
inline constexpr const char* kProtocolVersions[] = {"2025-11-25", "2025-06-18",
                                                    "2025-03-26"};

// A message longer than this closes the connection.
inline constexpr size_t kMaxMessageBytes = 8 * 1024 * 1024;

// Splits a byte stream into lines without their "\n" (or "\r\n").
class LineFramer {
 public:
  // Adds `bytes` and appends each line they complete to `lines`. False once
  // a line grows past kMaxMessageBytes.
  bool Append(std::string_view bytes, std::vector<std::string>* lines);

 private:
  std::string pending_;
};

// Who is calling, as the client said in `initialize`.
struct ClientInfo {
  std::string name;
  std::string version;
};

// What a tool returns: a value for the model, or an error it can read.
struct ToolResult {
  static ToolResult Ok(base::Value value);
  static ToolResult Error(std::string message);

  base::Value value;
  std::string error;
};

using ToolDone = base::OnceCallback<void(ToolResult)>;

// One connection's protocol state: answers requests, sends what it answers
// through `send`, one line each without the "\n".
class McpSession {
 public:
  class Delegate {
   public:
    virtual ~Delegate() = default;
    // Each tool's name, description and inputSchema, as tools/list lists
    // them.
    virtual base::ListValue ListTools() = 0;
    virtual bool HasTool(std::string_view name) = 0;
    // Runs a tool; `done` may run later, or never once the session is gone.
    virtual void CallTool(const ClientInfo& client,
                          const std::string& name,
                          const base::DictValue& arguments,
                          ToolDone done) = 0;
  };

  using SendCallback = base::RepeatingCallback<void(std::string)>;

  McpSession(Delegate* delegate, SendCallback send);
  McpSession(const McpSession&) = delete;
  McpSession& operator=(const McpSession&) = delete;
  ~McpSession();

  void HandleMessage(std::string_view message);

  const ClientInfo& client() const { return client_; }

 private:
  void HandleRequest(const base::Value& id,
                     const std::string& method,
                     const base::DictValue& params);
  void SendResult(const base::Value& id, base::DictValue result);
  void SendError(const base::Value& id, int code, std::string_view message);
  void OnToolDone(base::Value id, ToolResult result);

  raw_ptr<Delegate> delegate_;
  SendCallback send_;
  ClientInfo client_;
  base::WeakPtrFactory<McpSession> weak_factory_{this};
};

// The result of tools/call for `result`, as MCP shapes it: the value as JSON
// text for the model, the same as structuredContent when it is an object.
base::DictValue ToolCallResult(const ToolResult& result);

}  // namespace alerse::agent

#endif  // CHROME_BROWSER_ALERSE_AGENT_ALERSE_MCP_H_
