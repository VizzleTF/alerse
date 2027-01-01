// Copyright 2027 The Alerse Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CHROME_BROWSER_ALERSE_TABS_ALERSE_TAB_STORE_H_
#define CHROME_BROWSER_ALERSE_TABS_ALERSE_TAB_STORE_H_

#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "base/memory/raw_ptr.h"
#include "base/memory/weak_ptr.h"
#include "chrome/browser/alerse_tabs/alerse_tab_merge.h"
#include "components/sync/model/data_type_store.h"
#include "components/sync/model/data_type_sync_bridge.h"

namespace alerse {

// A Space's shared list of tabs, one sync entity for each. It travels as
// WORKSPACE_DESK, which only ChromeOS uses: a data type of Alerse's own would
// need a field number in Chromium's protocol. There is a list only while the
// Space syncs.
class TabStore : public syncer::DataTypeSyncBridge {
 public:
  class Observer {
   public:
    // Another device changed or removed `before`, or the list came or went if
    // it is null.
    virtual void OnSharedTabsChanged(const SharedTab* before) = 0;

   protected:
    virtual ~Observer() = default;
  };

  TabStore(std::unique_ptr<syncer::DataTypeLocalChangeProcessor> processor,
           syncer::OnceDataTypeStoreFactory create_store,
           Observer* observer);
  ~TabStore() override;

  // Whether the list is the account's: loaded, and merged with it once.
  bool IsReady() const;
  std::vector<SharedTab> GetTabs() const;
  void Put(const SharedTab& tab);
  void Remove(const std::string& id);

  // syncer::DataTypeSyncBridge:
  std::optional<syncer::ModelError> MergeFullSyncData(
      std::unique_ptr<syncer::MetadataChangeList> metadata_change_list,
      syncer::EntityChangeList entity_data) override;
  std::optional<syncer::ModelError> ApplyIncrementalSyncChanges(
      std::unique_ptr<syncer::MetadataChangeList> metadata_change_list,
      syncer::EntityChangeList entity_changes) override;
  std::unique_ptr<syncer::DataBatch> GetDataForCommit(
      StorageKeyList storage_keys) override;
  std::unique_ptr<syncer::DataBatch> GetAllDataForDebugging() override;
  std::string GetClientTag(const syncer::EntityData& data) const override;
  std::string GetStorageKey(const syncer::EntityData& data) const override;
  void ApplyDisableSyncChanges(std::unique_ptr<syncer::MetadataChangeList>
                                   delete_metadata_change_list) override;
  sync_pb::EntitySpecifics TrimAllSupportedFieldsFromRemoteSpecifics(
      const sync_pb::EntitySpecifics& specifics) const override;
  bool IsEntityDataValid(const syncer::EntityData& data) const override;

 private:
  void OnStoreCreated(const std::optional<syncer::ModelError>& error,
                      std::unique_ptr<syncer::DataTypeStore> store);
  void OnRead(const std::optional<syncer::ModelError>& error,
              std::unique_ptr<syncer::DataTypeStore::RecordList> records,
              std::unique_ptr<syncer::MetadataBatch> metadata);
  void OnWritten(const std::optional<syncer::ModelError>& error);

  const raw_ptr<Observer> observer_;
  std::unique_ptr<syncer::DataTypeStore> store_;
  bool loaded_ = false;
  std::map<std::string, SharedTab> tabs_;
  base::WeakPtrFactory<TabStore> weak_factory_{this};
};

}  // namespace alerse

#endif  // CHROME_BROWSER_ALERSE_TABS_ALERSE_TAB_STORE_H_
