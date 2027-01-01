// Copyright 2027 The Alerse Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "chrome/browser/alerse_tabs/alerse_tab_store.h"

#include <utility>

#include "base/functional/bind.h"
#include "base/strings/utf_string_conversions.h"
#include "components/sync/base/data_type.h"
#include "components/sync/base/deletion_origin.h"
#include "components/sync/model/data_type_local_change_processor.h"
#include "components/sync/model/entity_change.h"
#include "components/sync/model/metadata_batch.h"
#include "components/sync/model/metadata_change_list.h"
#include "components/sync/model/model_error.h"
#include "components/sync/model/mutable_data_batch.h"
#include "components/sync/protocol/entity_data.h"
#include "components/sync/protocol/entity_specifics.pb.h"
#include "components/sync/protocol/workspace_desk_specifics.pb.h"

namespace alerse {

namespace {

sync_pb::WorkspaceDeskSpecifics ToSpecifics(const SharedTab& tab) {
  sync_pb::WorkspaceDeskSpecifics specifics;
  specifics.set_uuid(tab.id);
  auto* page = specifics.mutable_desk()
                   ->add_apps()
                   ->mutable_app()
                   ->mutable_browser_app_window()
                   ->add_tabs();
  page->set_url(tab.url.spec());
  page->set_title(base::UTF16ToUTF8(tab.title));
  return specifics;
}

// Only web addresses: what the list holds opens by itself.
std::optional<SharedTab> FromSpecifics(
    const sync_pb::WorkspaceDeskSpecifics& specifics) {
  if (specifics.uuid().empty() || specifics.desk().apps_size() != 1 ||
      specifics.desk().apps(0).app().browser_app_window().tabs_size() != 1) {
    return std::nullopt;
  }
  const auto& page =
      specifics.desk().apps(0).app().browser_app_window().tabs(0);
  SharedTab tab{specifics.uuid(), GURL(page.url()),
                base::UTF8ToUTF16(page.title())};
  if (!tab.url.is_valid() || !tab.url.SchemeIsHTTPOrHTTPS()) {
    return std::nullopt;
  }
  return tab;
}

std::unique_ptr<syncer::EntityData> ToEntityData(const SharedTab& tab) {
  auto data = std::make_unique<syncer::EntityData>();
  data->name = tab.id;
  *data->specifics.mutable_workspace_desk() = ToSpecifics(tab);
  return data;
}

}  // namespace

TabStore::TabStore(
    std::unique_ptr<syncer::DataTypeLocalChangeProcessor> processor,
    syncer::OnceDataTypeStoreFactory create_store,
    Observer* observer)
    : DataTypeSyncBridge(std::move(processor)), observer_(observer) {
  std::move(create_store)
      .Run(syncer::WORKSPACE_DESK,
           base::BindOnce(&TabStore::OnStoreCreated,
                          weak_factory_.GetWeakPtr()));
}

TabStore::~TabStore() = default;

bool TabStore::IsReady() const {
  return loaded_ && change_processor()->IsTrackingMetadata();
}

std::vector<SharedTab> TabStore::GetTabs() const {
  std::vector<SharedTab> tabs;
  for (const auto& [id, tab] : tabs_) {
    tabs.push_back(tab);
  }
  return tabs;
}

void TabStore::Put(const SharedTab& tab) {
  CHECK(IsReady());
  auto batch = store_->CreateWriteBatch();
  change_processor()->Put(tab.id, ToEntityData(tab),
                          batch->GetMetadataChangeList());
  batch->WriteData(tab.id, ToSpecifics(tab).SerializeAsString());
  tabs_[tab.id] = tab;
  store_->CommitWriteBatch(
      std::move(batch),
      base::BindOnce(&TabStore::OnWritten, weak_factory_.GetWeakPtr()));
}

void TabStore::Remove(const std::string& id) {
  CHECK(IsReady());
  if (!tabs_.erase(id)) {
    return;
  }
  auto batch = store_->CreateWriteBatch();
  change_processor()->Delete(id, syncer::DeletionOrigin::Unspecified(),
                             batch->GetMetadataChangeList());
  batch->DeleteData(id);
  store_->CommitWriteBatch(
      std::move(batch),
      base::BindOnce(&TabStore::OnWritten, weak_factory_.GetWeakPtr()));
}

std::optional<syncer::ModelError> TabStore::MergeFullSyncData(
    std::unique_ptr<syncer::MetadataChangeList> metadata_change_list,
    syncer::EntityChangeList entity_data) {
  // The account's list is the list. This device's tabs join it through the
  // merge that follows, so an old copy, if any is left, is not uploaded.
  if (!tabs_.empty()) {
    auto batch = store_->CreateWriteBatch();
    for (const auto& [id, tab] : tabs_) {
      batch->DeleteData(id);
    }
    store_->CommitWriteBatch(
        std::move(batch),
        base::BindOnce(&TabStore::OnWritten, weak_factory_.GetWeakPtr()));
    tabs_.clear();
  }
  return ApplyIncrementalSyncChanges(std::move(metadata_change_list),
                                     std::move(entity_data));
}

std::optional<syncer::ModelError> TabStore::ApplyIncrementalSyncChanges(
    std::unique_ptr<syncer::MetadataChangeList> metadata_change_list,
    syncer::EntityChangeList entity_changes) {
  auto batch = store_->CreateWriteBatch(std::move(metadata_change_list));
  std::vector<SharedTab> changed;
  for (const auto& change : entity_changes) {
    const std::string& id = change->storage_key();
    if (const auto it = tabs_.find(id); it != tabs_.end()) {
      changed.push_back(it->second);
    }
    if (change->type() == syncer::EntityChange::ACTION_DELETE) {
      tabs_.erase(id);
      batch->DeleteData(id);
      continue;
    }
    // IsEntityDataValid() let it in.
    const SharedTab tab =
        *FromSpecifics(change->data().specifics.workspace_desk());
    batch->WriteData(id, ToSpecifics(tab).SerializeAsString());
    tabs_[id] = tab;
  }
  store_->CommitWriteBatch(
      std::move(batch),
      base::BindOnce(&TabStore::OnWritten, weak_factory_.GetWeakPtr()));
  for (const SharedTab& tab : changed) {
    observer_->OnSharedTabsChanged(&tab);
  }
  observer_->OnSharedTabsChanged(nullptr);
  return std::nullopt;
}

std::unique_ptr<syncer::DataBatch> TabStore::GetDataForCommit(
    StorageKeyList storage_keys) {
  auto batch = std::make_unique<syncer::MutableDataBatch>();
  for (const std::string& id : storage_keys) {
    if (const auto it = tabs_.find(id); it != tabs_.end()) {
      batch->Put(id, ToEntityData(it->second));
    }
  }
  return batch;
}

std::unique_ptr<syncer::DataBatch> TabStore::GetAllDataForDebugging() {
  auto batch = std::make_unique<syncer::MutableDataBatch>();
  for (const auto& [id, tab] : tabs_) {
    batch->Put(id, ToEntityData(tab));
  }
  return batch;
}

std::string TabStore::GetClientTag(const syncer::EntityData& data) const {
  return GetStorageKey(data);
}

std::string TabStore::GetStorageKey(const syncer::EntityData& data) const {
  return data.specifics.workspace_desk().uuid();
}

void TabStore::ApplyDisableSyncChanges(
    std::unique_ptr<syncer::MetadataChangeList> delete_metadata_change_list) {
  // The tabs themselves stay open.
  tabs_.clear();
  store_->DeleteAllDataAndMetadata(
      std::move(delete_metadata_change_list),
      base::BindOnce(&TabStore::OnWritten, weak_factory_.GetWeakPtr()));
  observer_->OnSharedTabsChanged(nullptr);
}

sync_pb::EntitySpecifics TabStore::TrimAllSupportedFieldsFromRemoteSpecifics(
    const sync_pb::EntitySpecifics& specifics) const {
  return sync_pb::EntitySpecifics();
}

bool TabStore::IsEntityDataValid(const syncer::EntityData& data) const {
  return FromSpecifics(data.specifics.workspace_desk()).has_value();
}

void TabStore::OnStoreCreated(const std::optional<syncer::ModelError>& error,
                              std::unique_ptr<syncer::DataTypeStore> store) {
  if (error) {
    change_processor()->ReportError(*error);
    return;
  }
  store_ = std::move(store);
  store_->ReadAllDataAndMetadata(
      base::BindOnce(&TabStore::OnRead, weak_factory_.GetWeakPtr()));
}

void TabStore::OnRead(
    const std::optional<syncer::ModelError>& error,
    std::unique_ptr<syncer::DataTypeStore::RecordList> records,
    std::unique_ptr<syncer::MetadataBatch> metadata) {
  if (error) {
    change_processor()->ReportError(*error);
    return;
  }
  for (const syncer::DataTypeStore::Record& record : *records) {
    sync_pb::WorkspaceDeskSpecifics specifics;
    if (!specifics.ParseFromString(record.value)) {
      continue;
    }
    if (std::optional<SharedTab> tab = FromSpecifics(specifics)) {
      tabs_[tab->id] = *std::move(tab);
    }
  }
  loaded_ = true;
  change_processor()->ModelReadyToSync(std::move(metadata));
  observer_->OnSharedTabsChanged(nullptr);
}

void TabStore::OnWritten(const std::optional<syncer::ModelError>& error) {
  if (error) {
    change_processor()->ReportError(*error);
  }
}

}  // namespace alerse
