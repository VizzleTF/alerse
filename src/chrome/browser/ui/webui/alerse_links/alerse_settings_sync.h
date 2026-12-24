// Copyright 2026 The Alerse Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_WEBUI_ALERSE_LINKS_ALERSE_SETTINGS_SYNC_H_
#define CHROME_BROWSER_UI_WEBUI_ALERSE_LINKS_ALERSE_SETTINGS_SYNC_H_

// The browser's settings that every Space shares, in the form they sync in
// (alerse_space_list.h, SyncBrowserSettings): link routes, each Space's
// Google account, Peek and the Little window. On a device they are Local
// State prefs that name a Space by its profile's directory, which differs
// between devices; synced, a Space is named by its id, the same on every
// device, and home by "".
//
// Synced form: {"routes": [{"pattern", "space", "name"}],
//               "google_accounts": {Space id: email},
//               "peek": bool, "little_window": bool}

#include <map>
#include <optional>
#include <set>
#include <string>
#include <utility>

#include "base/values.h"

namespace alerse::settings_sync {

// This device's settings, as its Local State prefs hold them.
struct LocalSettings {
  base::ListValue routes;
  base::DictValue google_accounts;
  bool peek = true;
  bool little_window = true;
};

// This device's Spaces: directory name ("" for home) to id ("" for home, and
// also for a Space whose id is not recorded yet).
using IdOfDirectory = std::map<std::string, std::string>;

inline const std::string* KnownId(const IdOfDirectory& ids,
                                  const std::string& directory,
                                  bool* unknown) {
  auto it = ids.find(directory);
  if (it == ids.end()) {
    // A Space deleted here: its routes stay on this device only.
    return nullptr;
  }
  if (it->second.empty() && !directory.empty()) {
    *unknown = true;
    return nullptr;
  }
  return &it->second;
}

// The synced form of `local`, or nothing while a Space it names has no id
// yet.
inline std::optional<base::DictValue> ToSynced(const LocalSettings& local,
                                               const IdOfDirectory& ids) {
  bool unknown = false;
  base::ListValue routes;
  for (const base::Value& value : local.routes) {
    const base::DictValue* route = value.GetIfDict();
    const std::string* pattern = route ? route->FindString("pattern") : nullptr;
    const std::string* space = route ? route->FindString("space") : nullptr;
    if (!pattern || !space || pattern->empty()) {
      continue;
    }
    const std::string* id = KnownId(ids, *space, &unknown);
    if (!id) {
      continue;
    }
    const std::string* name = route->FindString("name");
    routes.Append(base::DictValue()
                      .Set("pattern", *pattern)
                      .Set("space", *id)
                      .Set("name", name ? *name : std::string()));
  }
  base::DictValue accounts;
  for (const auto [space, email] : local.google_accounts) {
    const std::string* id = KnownId(ids, space, &unknown);
    if (id && email.is_string()) {
      accounts.Set(*id, email.GetString());
    }
  }
  if (unknown) {
    return std::nullopt;
  }
  return base::DictValue()
      .Set("routes", std::move(routes))
      .Set("google_accounts", std::move(accounts))
      .Set("peek", local.peek)
      .Set("little_window", local.little_window);
}

// `synced` as this device's prefs, or nothing while it names a Space that
// this device is still making (`pending`). A Space neither here nor pending
// was deleted: its routes and account are left out.
inline std::optional<LocalSettings> FromSynced(
    const base::DictValue& synced,
    const IdOfDirectory& ids,
    const std::set<std::string>& pending) {
  std::map<std::string, std::string> directory_of_id;
  for (const auto& [dir, id] : ids) {
    if (dir.empty() || !id.empty()) {
      directory_of_id[id] = dir;
    }
  }
  bool waiting = false;
  auto directory = [&](const std::string& id) -> const std::string* {
    auto it = directory_of_id.find(id);
    if (it != directory_of_id.end()) {
      return &it->second;
    }
    waiting = waiting || pending.contains(id);
    return nullptr;
  };
  LocalSettings local;
  if (const base::ListValue* routes = synced.FindList("routes")) {
    for (const base::Value& value : *routes) {
      const base::DictValue* route = value.GetIfDict();
      const std::string* pattern =
          route ? route->FindString("pattern") : nullptr;
      const std::string* space = route ? route->FindString("space") : nullptr;
      const std::string* dir = space ? directory(*space) : nullptr;
      if (!pattern || pattern->empty() || !dir) {
        continue;
      }
      const std::string* name = route->FindString("name");
      local.routes.Append(base::DictValue()
                              .Set("pattern", *pattern)
                              .Set("space", *dir)
                              .Set("name", name ? *name : std::string()));
    }
  }
  if (const base::DictValue* accounts = synced.FindDict("google_accounts")) {
    for (const auto [id, email] : *accounts) {
      const std::string* dir = directory(id);
      if (dir && email.is_string() && !email.GetString().empty()) {
        local.google_accounts.Set(*dir, email.GetString());
      }
    }
  }
  local.peek = synced.FindBool("peek").value_or(true);
  local.little_window = synced.FindBool("little_window").value_or(true);
  if (waiting) {
    return std::nullopt;
  }
  return local;
}

// `remote` with what only `local` has: its routes of other patterns and its
// accounts of other Spaces.
inline base::DictValue Merge(const base::DictValue& remote,
                             const base::DictValue& local) {
  base::DictValue merged = local.Clone();
  base::ListValue routes;
  std::set<std::string> patterns;
  for (const base::ListValue* list :
       {remote.FindList("routes"), local.FindList("routes")}) {
    if (!list) {
      continue;
    }
    for (const base::Value& value : *list) {
      const base::DictValue* route = value.GetIfDict();
      const std::string* pattern =
          route ? route->FindString("pattern") : nullptr;
      if (pattern && patterns.insert(*pattern).second) {
        routes.Append(route->Clone());
      }
    }
  }
  merged.Set("routes", std::move(routes));
  base::DictValue accounts;
  if (const base::DictValue* own = local.FindDict("google_accounts")) {
    accounts = own->Clone();
  }
  if (const base::DictValue* theirs = remote.FindDict("google_accounts")) {
    accounts.Merge(theirs->Clone());
  }
  merged.Set("google_accounts", std::move(accounts));
  for (const char* key : {"peek", "little_window"}) {
    if (std::optional<bool> on = remote.FindBool(key)) {
      merged.Set(key, *on);
    }
  }
  return merged;
}

// What both this device and the account should hold, from the account's
// settings (`remote`, none before any device synced them), this device's
// (`local`), and what the two last agreed on (`seen`, none before the first
// sync). The side that changed since `seen` wins; when both did, or there is
// no `seen` yet, they are merged and the account wins a conflict.
inline base::DictValue Reconcile(const std::optional<base::DictValue>& remote,
                                 const std::optional<base::DictValue>& seen,
                                 const base::DictValue& local) {
  if (!remote) {
    return local.Clone();
  }
  if (seen && *remote == *seen) {
    return local.Clone();
  }
  if (seen && local == *seen) {
    return remote->Clone();
  }
  return Merge(*remote, local);
}

}  // namespace alerse::settings_sync

#endif  // CHROME_BROWSER_UI_WEBUI_ALERSE_LINKS_ALERSE_SETTINGS_SYNC_H_
