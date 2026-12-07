// Copyright 2026 The Alerse Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_TABS_ALERSE_AGENT_PREFS_H_
#define CHROME_BROWSER_UI_TABS_ALERSE_AGENT_PREFS_H_

// Local State prefs of the agent socket (chrome/browser/alerse_agent,
// docs/adr/0004-agent-mcp.md). The browser's, not a Space's: a client is
// approved once for every Space, as link routes are set once.

#include <string>

#include "components/prefs/pref_registry_simple.h"

namespace alerse {

// Whether the browser listens on its agent socket, read at startup. Off by
// default; the General settings page turns it on.
inline constexpr char kAgentEnabledPref[] = "alerse.agent.enabled";
// The clients the user answered, by the name they give in `initialize`:
// {"claude-code": {"approved": true, "spaces": {"Profile 1": "read"}}}.
inline constexpr char kAgentClientsPref[] = "alerse.agent.clients";
// The directory of the Space agents work in, "Claude"; empty until the
// first client is approved and the Space is made.
inline constexpr char kAgentSpacePref[] = "alerse.agent.space";

inline void RegisterAgentLocalState(PrefRegistrySimple* registry) {
  registry->RegisterBooleanPref(kAgentEnabledPref, false);
  registry->RegisterDictionaryPref(kAgentClientsPref);
  registry->RegisterStringPref(kAgentSpacePref, std::string());
}

}  // namespace alerse

#endif  // CHROME_BROWSER_UI_TABS_ALERSE_AGENT_PREFS_H_
