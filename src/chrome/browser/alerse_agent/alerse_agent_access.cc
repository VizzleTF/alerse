// Copyright 2026 The Alerse Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "chrome/browser/alerse_agent/alerse_agent_access.h"

#include <utility>

namespace alerse::agent {

namespace {

constexpr char kApprovedKey[] = "approved";
constexpr char kSpacesKey[] = "spaces";

constexpr std::pair<Access, std::string_view> kNames[] = {
    {Access::kNone, "none"},
    {Access::kMeta, "meta"},
    {Access::kOpen, "open"},
    {Access::kRead, "read"},
};

}  // namespace

std::optional<Access> ParseAccess(std::string_view name) {
  for (const auto& [access, access_name] : kNames) {
    if (name == access_name) {
      return access;
    }
  }
  return std::nullopt;
}

std::string_view AccessName(Access access) {
  for (const auto& [known, name] : kNames) {
    if (known == access) {
      return name;
    }
  }
  return "none";
}

std::optional<bool> ClientDecision(const base::DictValue& clients,
                                   std::string_view client) {
  const base::DictValue* entry = clients.FindDict(client);
  return entry ? entry->FindBool(kApprovedKey) : std::nullopt;
}

base::DictValue WithDecision(base::DictValue clients,
                             std::string_view client,
                             bool approved) {
  clients.EnsureDict(client)->Set(kApprovedKey, approved);
  return clients;
}

base::DictValue WithSpaceAccess(base::DictValue clients,
                                std::string_view client,
                                std::string_view space,
                                Access access) {
  clients.EnsureDict(client)
      ->EnsureDict(kSpacesKey)
      ->Set(space, AccessName(access));
  return clients;
}

Access AccessFor(const base::DictValue& clients,
                 std::string_view client,
                 std::string_view space,
                 std::string_view agent_space) {
  const base::DictValue* entry = clients.FindDict(client);
  if (!entry || !entry->FindBool(kApprovedKey).value_or(false)) {
    return Access::kNone;
  }
  if (const base::DictValue* spaces = entry->FindDict(kSpacesKey)) {
    if (const std::string* name = spaces->FindString(space)) {
      if (std::optional<Access> access = ParseAccess(*name)) {
        return *access;
      }
    }
  }
  return !agent_space.empty() && space == agent_space ? Access::kRead
                                                      : Access::kMeta;
}

}  // namespace alerse::agent
