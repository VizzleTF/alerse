// Copyright 2026 The Alerse Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CHROME_BROWSER_ALERSE_AGENT_ALERSE_AGENT_ACCESS_H_
#define CHROME_BROWSER_ALERSE_AGENT_ALERSE_AGENT_ACCESS_H_

// What a client may do in each Space (docs/adr/0004-agent-mcp.md). A Space
// is a Chromium profile, so a grant for a Space is a grant on a real
// boundary of logins and history. Read from kAgentClientsPref, which this
// file only reads and returns changed copies of.

#include <optional>
#include <string>
#include <string_view>

#include "base/values.h"

namespace alerse::agent {

// Each level allows what the ones before it allow.
enum class Access {
  // The Space is not listed.
  kNone = 0,
  // Its tabs' titles and addresses, its history and pinned items.
  kMeta = 1,
  // Opening, switching to and closing tabs; navigating the agent's own.
  kOpen = 2,
  // The text of its pages.
  kRead = 3,
};

std::optional<Access> ParseAccess(std::string_view name);
std::string_view AccessName(Access access);

// Whether the user allowed `client`; nullopt while they were never asked.
std::optional<bool> ClientDecision(const base::DictValue& clients,
                                   std::string_view client);

// `clients` with the user's answer for `client` recorded.
base::DictValue WithDecision(base::DictValue clients,
                             std::string_view client,
                             bool approved);

// `clients` with the level of `space` for `client` set.
base::DictValue WithSpaceAccess(base::DictValue clients,
                                std::string_view client,
                                std::string_view space,
                                Access access);

// What `client` may do in the Space whose profile directory is `space`
// ("Default", "Profile 1"). Nothing until the client is approved; then the
// level the user set for the Space, else kRead in the agents' Space
// (`agent_space`) and kMeta in the others.
Access AccessFor(const base::DictValue& clients,
                 std::string_view client,
                 std::string_view space,
                 std::string_view agent_space);

}  // namespace alerse::agent

#endif  // CHROME_BROWSER_ALERSE_AGENT_ALERSE_AGENT_ACCESS_H_
