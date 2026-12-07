// Copyright 2026 The Alerse Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CHROME_BROWSER_ALERSE_AGENT_ALERSE_AGENT_H_
#define CHROME_BROWSER_ALERSE_AGENT_ALERSE_AGENT_H_

// The MCP server built into Alerse (docs/adr/0004-agent-mcp.md): a session
// of Claude Code or Claude Desktop on this computer lists, opens and reads
// the user's tabs through alerse-mcp and the agent socket, within what the
// user allows. Declared apart from its implementation, which needs the
// browser's UI, so that chrome_browser_main.cc can add it.

#include <memory>

class ChromeBrowserMainExtraParts;

namespace alerse::agent {

// Listens on the agent socket from browser start to shutdown, unless the
// switch is off, the browser is headless, or the platform has no Unix
// domain sockets in Chromium (Windows, for now).
std::unique_ptr<ChromeBrowserMainExtraParts> CreateAgentService();

}  // namespace alerse::agent

#endif  // CHROME_BROWSER_ALERSE_AGENT_ALERSE_AGENT_H_
