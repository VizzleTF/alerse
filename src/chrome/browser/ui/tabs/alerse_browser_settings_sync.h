// Copyright 2026 The Alerse Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_TABS_ALERSE_BROWSER_SETTINGS_SYNC_H_
#define CHROME_BROWSER_UI_TABS_ALERSE_BROWSER_SETTINGS_SYNC_H_

// The settings every Space shares, synced through home's bookmarks.

#include <optional>
#include <set>
#include <string>
#include <utility>

#include "base/auto_reset.h"
#include "base/functional/bind.h"
#include "base/json/json_reader.h"
#include "base/json/json_writer.h"
#include "base/location.h"
#include "base/memory/raw_ptr.h"
#include "base/no_destructor.h"
#include "base/scoped_observation.h"
#include "base/task/sequenced_task_runner.h"
#include "base/values.h"
#include "chrome/browser/browser_process.h"
#include "chrome/browser/profiles/profile_attributes_entry.h"
#include "chrome/browser/profiles/profile_attributes_storage.h"
#include "chrome/browser/profiles/profile_manager.h"
#include "chrome/browser/ui/tabs/alerse_link_routes.h"
#include "chrome/browser/ui/tabs/alerse_space_folder.h"
#include "chrome/browser/ui/tabs/alerse_space_list.h"
#include "chrome/browser/ui/tabs/alerse_space_registry.h"
#include "chrome/browser/ui/webui/alerse_links/alerse_settings_sync.h"
#include "components/bookmarks/browser/base_bookmark_model_observer.h"
#include "components/bookmarks/browser/bookmark_model.h"
#include "components/bookmarks/browser/bookmark_node.h"
#include "components/prefs/pref_change_registrar.h"
#include "components/prefs/pref_service.h"
#include "components/sync/service/alerse_sync_account.h"

namespace alerse {

// Meta info of home's Space folder: the settings every Space shares, which
// are Local State prefs on a device, in their synced form
// (alerse_settings_sync.h). Home's bookmarks carry them to the other devices
// with the list of Spaces.
inline constexpr char kSettingsMetaKey[] = "alerse.settings";

// Brings the shared settings of this device and of the account, in `model`,
// home's loaded bookmarks, in line (settings_sync::Reconcile).
inline void SyncBrowserSettings(bookmarks::BookmarkModel* model) {
  static bool syncing = false;
  PrefService* local_state = g_browser_process->local_state();
  if (syncing || !model || !model->loaded() ||
      syncer::AlerseSyncAccount::IsJoining(*local_state)) {
    return;
  }
  base::AutoReset<bool> reset(&syncing, true);

  settings_sync::IdOfDirectory ids = {{std::string(), std::string()}};
  std::set<std::string> here;
  for (const ProfileAttributesEntry* entry :
       g_browser_process->profile_manager()
           ->GetProfileAttributesStorage()
           .GetAllProfilesAttributes()) {
    if (entry->IsOmitted() || IsHomeSpacePath(entry->GetPath())) {
      continue;
    }
    const std::string id = entry->GetAlerseValue(kSpaceEntryIdKey);
    ids[LinkRouteSpaceOf(entry->GetPath())] = id;
    here.insert(id);
  }
  std::set<std::string> pending;
  for (const auto [id, value] : ReadSpaceList(model)) {
    const base::DictValue* space = value.GetIfDict();
    if (space && !space->FindBool("deleted").value_or(false) &&
        !here.contains(id)) {
      pending.insert(id);
    }
  }

  settings_sync::LocalSettings own;
  own.routes = local_state->GetList(kLinkRoutesPref).Clone();
  own.google_accounts = local_state->GetDict(kGoogleAccountsPref).Clone();
  own.peek = local_state->GetBoolean(kPeekPref);
  own.little_window = local_state->GetBoolean(kLittleWindowPref);
  const std::optional<base::DictValue> local =
      settings_sync::ToSynced(own, ids);
  if (!local) {
    return;
  }
  const bookmarks::BookmarkNode* folder = FindSpaceFolder(model);
  std::string json;
  if (folder) {
    folder->GetMetaInfo(kSettingsMetaKey, &json);
  }
  const std::optional<base::DictValue> remote =
      base::JSONReader::ReadDict(json, base::JSON_PARSE_RFC);
  const std::optional<base::DictValue> seen = base::JSONReader::ReadDict(
      local_state->GetString(kSettingsSeenPref), base::JSON_PARSE_RFC);
  const base::DictValue target =
      settings_sync::Reconcile(remote, seen, *local);

  if (target != *local) {
    std::optional<settings_sync::LocalSettings> apply =
        settings_sync::FromSynced(target, ids, pending);
    if (!apply) {
      // Retried once the Space it names is made here.
      return;
    }
    local_state->SetList(kLinkRoutesPref, std::move(apply->routes));
    local_state->SetDict(kGoogleAccountsPref,
                         std::move(apply->google_accounts));
    local_state->SetBoolean(kPeekPref, apply->peek);
    local_state->SetBoolean(kLittleWindowPref, apply->little_window);
  }
  const std::string target_json = base::WriteJson(target).value_or("");
  if (!remote || target != *remote) {
    if (!folder) {
      folder = GetOrAddSpaceFolder(model, u"home");
    }
    model->SetNodeMetaInfo(folder, kSettingsMetaKey, target_json);
  }
  local_state->SetString(kSettingsSeenPref, target_json);
}

// Syncs the shared settings when this device changes them or home's
// bookmarks bring the account's.
class BrowserSettingsWatcher : public bookmarks::BaseBookmarkModelObserver {
 public:
  static void WatchHome(bookmarks::BookmarkModel* home) {
    static base::NoDestructor<BrowserSettingsWatcher> watcher;
    watcher->Observe(home);
  }

  BrowserSettingsWatcher() {
    prefs_.Init(g_browser_process->local_state());
    for (const char* pref : {kLinkRoutesPref, kGoogleAccountsPref, kPeekPref,
                             kLittleWindowPref}) {
      prefs_.Add(pref, base::BindRepeating(&BrowserSettingsWatcher::Schedule,
                                           base::Unretained(this)));
    }
  }

  // bookmarks::BaseBookmarkModelObserver:
  void BookmarkModelChanged() override {}
  void BookmarkMetaInfoChanged(const bookmarks::BookmarkNode* node) override {
    if (node == FindSpaceFolder(model_)) {
      Schedule();
    }
  }
  void ExtensiveBookmarkChangesEnded() override { Schedule(); }
  void BookmarkModelBeingDeleted() override {
    observation_.Reset();
    model_ = nullptr;
  }

 private:
  void Observe(bookmarks::BookmarkModel* home) {
    if (model_ == home) {
      return;
    }
    observation_.Reset();
    model_ = home;
    observation_.Observe(home);
  }

  // Once for a burst of changes, such as a page that sets several prefs.
  void Schedule() {
    if (scheduled_) {
      return;
    }
    scheduled_ = true;
    base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
        FROM_HERE, base::BindOnce(
                       [](BrowserSettingsWatcher* watcher) {
                         watcher->scheduled_ = false;
                         SyncBrowserSettings(watcher->model_);
                       },
                       base::Unretained(this)));
  }

  raw_ptr<bookmarks::BookmarkModel> model_ = nullptr;
  bool scheduled_ = false;
  PrefChangeRegistrar prefs_;
  base::ScopedObservation<bookmarks::BookmarkModel,
                          bookmarks::BaseBookmarkModelObserver>
      observation_{this};
};

}  // namespace alerse

#endif  // CHROME_BROWSER_UI_TABS_ALERSE_BROWSER_SETTINGS_SYNC_H_
