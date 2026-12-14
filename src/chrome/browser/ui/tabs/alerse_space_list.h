// Copyright 2026 The Alerse Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_TABS_ALERSE_SPACE_LIST_H_
#define CHROME_BROWSER_UI_TABS_ALERSE_SPACE_LIST_H_

// The list of Spaces that the user's devices share
// (docs/adr/0001-space-profiles.md, Sync). Each Space syncs as a chain of
// its own, named by the Space's id, so a device learns which Spaces exist
// from home's chain: home's Space folder carries the list as bookmark meta
// info, which syncs with home's bookmarks. A device that reads an id it has
// no profile for makes one, which then joins that Space's chain.

#include <algorithm>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "base/files/file_path.h"
#include "base/memory/raw_ptr.h"
#include "base/auto_reset.h"
#include "base/scoped_observation.h"
#include "base/functional/bind.h"
#include "base/json/json_reader.h"
#include "base/json/json_writer.h"
#include "base/location.h"
#include "base/no_destructor.h"
#include "base/strings/utf_string_conversions.h"
#include "base/task/sequenced_task_runner.h"
#include "base/uuid.h"
#include "base/values.h"
#include "chrome/browser/browser_process.h"
#include "chrome/browser/lifetime/application_lifetime.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/profiles/profile_attributes_entry.h"
#include "chrome/browser/profiles/profile_attributes_storage.h"
#include "chrome/browser/profiles/profile_manager.h"
#include "chrome/browser/sync/sync_service_factory.h"
#include "chrome/browser/ui/tabs/alerse_link_routes.h"
#include "chrome/browser/ui/tabs/alerse_space_folder.h"
#include "chrome/browser/ui/tabs/alerse_space_registry.h"
#include "chrome/browser/ui/webui/alerse_links/alerse_settings_sync.h"
#include "chrome/common/chrome_constants.h"
#include "components/bookmarks/browser/base_bookmark_model_observer.h"
#include "components/bookmarks/browser/bookmark_model.h"
#include "components/bookmarks/browser/bookmark_node.h"
#include "components/bookmarks/common/bookmark_metrics.h"
#include "components/prefs/pref_change_registrar.h"
#include "components/prefs/pref_service.h"
#include "components/sync/base/data_type.h"
#include "components/sync/service/alerse_sync_account.h"
#include "components/sync/service/sync_service.h"
#include "components/sync/service/sync_service_observer.h"

namespace alerse {

// Meta info of home's Space folder: JSON object {Space id: {"name", "icon",
// "color"}}, or {"deleted": true} for a Space some device deleted. The name,
// icon and color are what the Space had when it was listed: they label it
// until its own chain brings the current ones.
inline constexpr char kSpaceListMetaKey[] = "arcomium.spaces";

// The Spaces whose profiles are being made from the list.
inline std::set<std::string>& SpacesBeingMade() {
  static base::NoDestructor<std::set<std::string>> spaces;
  return *spaces;
}

// Records the id of the Space of `profile` in its registry entry, where the
// list finds it without loading the profile.
inline void RecordSpaceId(Profile* profile) {
  ProfileAttributesEntry* entry =
      g_browser_process->profile_manager()
          ->GetProfileAttributesStorage()
          .GetProfileAttributesWithPath(profile->GetPath());
  const std::string id =
      syncer::AlerseSyncAccount::GetSpaceId(*profile->GetPrefs());
  if (entry && !id.empty() && entry->GetAlerseValue(kSpaceEntryIdKey) != id) {
    entry->SetAlerseValue(kSpaceEntryIdKey, id);
    // Home's window lists it.
    SpacesChangedCallbacks().Notify();
  }
}

// Tells the list that the Space in `path` is being deleted, so that its
// other devices' copies of the list do not bring it back here.
inline void RecordSpaceDeleted(const base::FilePath& path) {
  ProfileAttributesStorage& storage =
      g_browser_process->profile_manager()->GetProfileAttributesStorage();
  const ProfileAttributesEntry* entry =
      storage.GetProfileAttributesWithPath(path);
  const std::string id =
      entry ? entry->GetAlerseValue(kSpaceEntryIdKey) : std::string();
  // A second profile of the same Space (made before its first one recorded
  // its id) goes alone: the Space stays on the other devices.
  const bool shared = std::ranges::any_of(
      storage.GetAllProfilesAttributes(),
      [&](const ProfileAttributesEntry* other) {
        return other != entry && !other->IsOmitted() &&
               other->GetAlerseValue(kSpaceEntryIdKey) == id;
      });
  if (!id.empty() && !shared) {
    syncer::AlerseSyncAccount::AddDeletedSpace(g_browser_process->local_state(),
                                               id);
  }
}

// Makes a profile for the Space `id` of the list.
inline void MakeSpaceOfList(const std::string& id,
                            const std::string& name,
                            const std::string& icon,
                            const std::string& color) {
  ProfileManager* manager = g_browser_process->profile_manager();
  const base::FilePath path = manager->GenerateNextProfileDirectoryPath();
  SpacesBeingMade().insert(id);
  syncer::AlerseSyncAccount::SetSpaceIdOfNewProfile(
      g_browser_process->local_state(), path.BaseName().AsUTF8Unsafe(), id);
  manager->CreateProfileAsync(
      path, base::BindOnce(
                [](std::string id, std::string name, std::string icon,
                   std::string color, Profile* profile) {
                  SpacesBeingMade().erase(id);
                  if (!profile) {
                    return;
                  }
                  RecordSpaceId(profile);
                  UpdateSpaceCopy(profile->GetPath(), base::UTF8ToUTF16(name),
                                  icon, color);
                },
                id, name, icon, color));
}

// The list of Spaces in home's bookmarks `model`, or an empty one.
inline base::DictValue ReadSpaceList(bookmarks::BookmarkModel* model) {
  const bookmarks::BookmarkNode* folder = FindSpaceFolder(model);
  std::string json;
  if (folder) {
    folder->GetMetaInfo(kSpaceListMetaKey, &json);
  }
  return base::JSONReader::ReadDict(json, base::JSON_PARSE_RFC)
      .value_or(base::DictValue());
}

// A device that signed in to an account brings Spaces of its own. Each one
// named as a Space of the account's list, which this device has no profile
// for, takes that Space's id from the next start on, so the two become one
// and Chromium merges their data, as it does home's. Returns whether one
// did.
inline bool AdoptSpacesOfTheSameName(const base::DictValue& list) {
  std::vector<ProfileAttributesEntry*> entries =
      g_browser_process->profile_manager()
          ->GetProfileAttributesStorage()
          .GetAllProfilesAttributes();
  std::set<std::string> here;
  for (const ProfileAttributesEntry* entry : entries) {
    here.insert(entry->GetAlerseValue(kSpaceEntryIdKey));
  }
  bool adopted = false;
  std::set<const ProfileAttributesEntry*> taken;
  for (const auto [id, value] : list) {
    const base::DictValue* space = value.GetIfDict();
    const std::string* name = space ? space->FindString("name") : nullptr;
    if (!name || space->FindBool("deleted").value_or(false) ||
        here.contains(id)) {
      continue;
    }
    for (ProfileAttributesEntry* entry : entries) {
      const std::string own = entry->GetAlerseValue(kSpaceEntryIdKey);
      if (entry->IsOmitted() || IsHomeSpacePath(entry->GetPath()) ||
          own.empty() || list.FindDict(own) || taken.contains(entry) ||
          base::UTF16ToUTF8(SpaceInfoOfEntry(entry).name) != *name) {
        continue;
      }
      syncer::AlerseSyncAccount::SetSpaceIdOfNewProfile(
          g_browser_process->local_state(),
          entry->GetPath().BaseName().AsUTF8Unsafe(), id);
      entry->SetAlerseValue(kSpaceEntryIdKey, id);
      taken.insert(entry);
      adopted = true;
      break;
    }
  }
  return adopted;
}

inline void UpdateSpaceList(bookmarks::BookmarkModel* model, Profile* home);

// Bookmark sync merges folders by title, so a device that joins with a home
// named otherwise keeps its own Space folder beside the account's. Moves the
// pinned items of every other Space folder of `model` into the first one that
// is not `own`, the folder this device had before the merge, and removes the
// emptied folders, so that one folder marks the Space.
inline void MergeSpaceFolders(bookmarks::BookmarkModel* model,
                              const base::Uuid& own) {
  std::vector<const bookmarks::BookmarkNode*> folders;
  for (const auto& node : model->other_node()->children()) {
    std::string value;
    if (node->is_folder() && node->GetMetaInfo(kSpaceFolderMetaKey, &value) &&
        value == kSpaceFolderMetaValue) {
      folders.push_back(node.get());
    }
  }
  if (folders.size() < 2) {
    return;
  }
  const bookmarks::BookmarkNode* kept = *std::ranges::find_if(
      folders, [&](const bookmarks::BookmarkNode* folder) {
        return folder->uuid() != own;
      });
  for (const bookmarks::BookmarkNode* folder : folders) {
    if (folder == kept) {
      continue;
    }
    while (!folder->children().empty()) {
      const bookmarks::BookmarkNode* item = folder->children().front().get();
      if (item->is_url() &&
          std::ranges::any_of(kept->children(), [&](const auto& pinned) {
            return pinned->is_url() && pinned->url() == item->url();
          })) {
        model->Remove(item, bookmarks::metrics::BookmarkEditSource::kOther,
                      FROM_HERE);
      } else {
        model->Move(item, kept, kept->children().size());
      }
    }
    model->Remove(folder, bookmarks::metrics::BookmarkEditSource::kOther,
                  FROM_HERE);
  }
}

// Waits, on a device that signed in, for home's first sync to bring the
// account's list of Spaces (AlerseSyncAccount::IsJoining), then takes the
// list's Spaces of the same names over, lists the others and restarts, so
// that every Space starts syncing as the account's.
class SpaceJoinWatcher : public syncer::SyncServiceObserver {
 public:
  static void WatchHome(Profile* home) {
    static base::NoDestructor<std::unique_ptr<SpaceJoinWatcher>> watcher;
    syncer::SyncService* sync = SyncServiceFactory::GetForProfile(home);
    if (!*watcher && sync) {
      *watcher = std::make_unique<SpaceJoinWatcher>(home, sync);
      (*watcher)->OnStateChanged(sync);
    }
  }

  SpaceJoinWatcher(Profile* home, syncer::SyncService* sync) : home_(home) {
    observation_.Observe(sync);
    bookmarks::BookmarkModel* model =
        BookmarkModelFactory::GetForBrowserContext(home);
    if (model && model->loaded() &&
        !sync->GetActiveDataTypes().Has(syncer::BOOKMARKS)) {
      if (const bookmarks::BookmarkNode* folder = FindSpaceFolder(model)) {
        own_folder_ = folder->uuid();
      }
    }
  }

  // syncer::SyncServiceObserver:
  void OnStateChanged(syncer::SyncService* sync) override {
    // Bookmarks are active once their first download and merge are done.
    if (done_ || !sync->GetActiveDataTypes().Has(syncer::BOOKMARKS)) {
      return;
    }
    done_ = true;
    bookmarks::BookmarkModel* model =
        BookmarkModelFactory::GetForBrowserContext(home_);
    if (!model || !model->loaded()) {
      done_ = false;
      return;
    }
    MergeSpaceFolders(model, own_folder_);
    AdoptSpacesOfTheSameName(ReadSpaceList(model));
    PrefService* local_state = g_browser_process->local_state();
    syncer::AlerseSyncAccount::SetJoining(local_state, false);
    UpdateSpaceList(model, home_);
    local_state->CommitPendingWrite();
    // The other Spaces' sync services did not start while the device joined.
    chrome::AttemptRestart();
  }
  void OnSyncShutdown(syncer::SyncService* sync) override {
    observation_.Reset();
  }

 private:
  raw_ptr<Profile> home_;
  // Home's Space folder as it was before the first merge, if known.
  base::Uuid own_folder_;
  bool done_ = false;
  base::ScopedObservation<syncer::SyncService, syncer::SyncServiceObserver>
      observation_{this};
};

// Brings the list in `model`, home's loaded bookmarks, and this device's
// Spaces in line: lists the Spaces the list lacks, marks the ones deleted
// here, and makes the ones this device lacks. While the device joins an
// account it waits for the account's list instead (SpaceJoinWatcher).
inline void UpdateSpaceList(bookmarks::BookmarkModel* model, Profile* home) {
  if (syncer::AlerseSyncAccount::IsJoining(
          *g_browser_process->local_state())) {
    SpaceJoinWatcher::WatchHome(home);
    return;
  }
  const bookmarks::BookmarkNode* folder = FindSpaceFolder(model);
  base::DictValue list = ReadSpaceList(model);
  bool changed = false;
  for (const std::string& id : syncer::AlerseSyncAccount::TakeDeletedSpaces(
           g_browser_process->local_state())) {
    list.Set(id, base::DictValue().Set("deleted", true));
    changed = true;
  }

  std::set<std::string> here;
  // A Space whose id its registry entry does not have yet (it is recorded
  // once its profile loads) may be one of the list's: making the list's
  // Spaces now could make a second profile for it.
  bool ids_known = true;
  for (const ProfileAttributesEntry* entry :
       g_browser_process->profile_manager()
           ->GetProfileAttributesStorage()
           .GetAllProfilesAttributes()) {
    const std::string id = entry->GetAlerseValue(kSpaceEntryIdKey);
    if (entry->IsOmitted() || IsHomeSpacePath(entry->GetPath())) {
      continue;
    }
    if (id.empty()) {
      ids_known = false;
      continue;
    }
    here.insert(id);
    if (!list.FindDict(id)) {
      const SpaceInfo space = SpaceInfoOfEntry(entry);
      list.Set(id, base::DictValue()
                       .Set("name", base::UTF16ToUTF8(space.name))
                       .Set("icon", space.icon)
                       .Set("color", space.color));
      changed = true;
    }
  }
  for (const auto [id, value] : list) {
    const base::DictValue* space = value.GetIfDict();
    if (!ids_known || !space || space->FindBool("deleted").value_or(false) ||
        here.contains(id) || SpacesBeingMade().contains(id)) {
      continue;
    }
    auto text = [&](const char* key) {
      const std::string* found = space->FindString(key);
      return found ? *found : std::string();
    };
    MakeSpaceOfList(id, text("name"), text("icon"), text("color"));
  }
  if (changed) {
    if (!folder) {
      folder = GetOrAddSpaceFolder(model, u"home");
    }
    model->SetNodeMetaInfo(folder, kSpaceListMetaKey,
                           base::WriteJson(list).value_or(std::string()));
  }
}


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

#endif  // CHROME_BROWSER_UI_TABS_ALERSE_SPACE_LIST_H_
