// Copyright 2026 The Alerse Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "chrome/browser/ui/webui/alerse_links/alerse_settings_sync.h"

#include "base/json/json_reader.h"
#include "testing/gtest/include/gtest/gtest.h"

namespace alerse::settings_sync {
namespace {

base::DictValue Json(std::string_view json) {
  return base::JSONReader::ReadDict(json, base::JSON_PARSE_RFC).value();
}

base::ListValue Route(std::string_view pattern, std::string_view space) {
  return base::ListValue().Append(
      base::DictValue().Set("pattern", pattern).Set("space", space).Set(
          "name", "Work"));
}

const IdOfDirectory kIds = {{"", ""}, {"Profile 1", "work-id"}};

TEST(AlerseSettingsSyncTest, NamesSpacesByTheirIds) {
  LocalSettings local;
  local.routes = Route("github.com/acme", "Profile 1");
  local.google_accounts.Set("Profile 1", "me@work.com");
  local.google_accounts.Set("", "me@home.com");
  local.peek = false;
  EXPECT_EQ(Json(R"({"routes": [{"pattern": "github.com/acme",
                                 "space": "work-id", "name": "Work"}],
                     "google_accounts": {"work-id": "me@work.com",
                                         "": "me@home.com"},
                     "peek": false, "little_window": true})"),
            ToSynced(local, kIds).value());
}

TEST(AlerseSettingsSyncTest, WaitsForASpaceWithoutAnId) {
  LocalSettings local;
  local.routes = Route("github.com", "Profile 2");
  EXPECT_FALSE(ToSynced(local, {{"", ""}, {"Profile 2", ""}}));
}

TEST(AlerseSettingsSyncTest, KeepsRoutesOfDeletedSpacesLocal) {
  LocalSettings local;
  local.routes = Route("github.com", "Profile 9");
  EXPECT_TRUE(ToSynced(local, kIds)->FindList("routes")->empty());
}

TEST(AlerseSettingsSyncTest, NamesSpacesByTheirDirectories) {
  // Another device's directory for the same Space is "Profile 3".
  const base::DictValue synced = Json(R"({
      "routes": [{"pattern": "github.com", "space": "work-id", "name": "Work"},
                 {"pattern": "gone.com", "space": "deleted-id", "name": "X"}],
      "google_accounts": {"work-id": "me@work.com"},
      "peek": true, "little_window": false})");
  const std::optional<LocalSettings> local = FromSynced(
      synced, {{"", ""}, {"Profile 3", "work-id"}}, /*pending=*/{});
  ASSERT_TRUE(local);
  EXPECT_EQ(Route("github.com", "Profile 3"), local->routes);
  EXPECT_EQ(base::DictValue().Set("Profile 3", "me@work.com"),
            local->google_accounts);
  EXPECT_FALSE(local->little_window);
}

TEST(AlerseSettingsSyncTest, WaitsForASpaceBeingMade) {
  const base::DictValue synced = Json(
      R"({"routes": [{"pattern": "github.com", "space": "work-id"}]})");
  EXPECT_FALSE(FromSynced(synced, {{"", ""}}, {"work-id"}));
}

TEST(AlerseSettingsSyncTest, ChangedSideWins) {
  const base::DictValue a = Json(R"({"peek": true})");
  const base::DictValue b = Json(R"({"peek": false})");
  // Nothing synced yet.
  EXPECT_EQ(a, Reconcile(std::nullopt, std::nullopt, a));
  // Changed here.
  EXPECT_EQ(b, Reconcile(a.Clone(), a.Clone(), b));
  // Changed on another device.
  EXPECT_EQ(b, Reconcile(b.Clone(), a.Clone(), a));
}

TEST(AlerseSettingsSyncTest, FirstSyncMergesAndAccountWins) {
  const base::DictValue remote = Json(R"({
      "routes": [{"pattern": "github.com", "space": "work-id"}],
      "google_accounts": {"work-id": "me@work.com"}, "peek": false})");
  const base::DictValue local = Json(R"({
      "routes": [{"pattern": "github.com", "space": ""},
                 {"pattern": "jira.acme.com", "space": "work-id"}],
      "google_accounts": {"work-id": "old@work.com", "": "me@home.com"},
      "peek": true, "little_window": true})");
  EXPECT_EQ(Json(R"({
                "routes": [{"pattern": "github.com", "space": "work-id"},
                           {"pattern": "jira.acme.com", "space": "work-id"}],
                "google_accounts": {"work-id": "me@work.com",
                                    "": "me@home.com"},
                "peek": false, "little_window": true})"),
            Reconcile(remote.Clone(), std::nullopt, local));
}

}  // namespace
}  // namespace alerse::settings_sync
