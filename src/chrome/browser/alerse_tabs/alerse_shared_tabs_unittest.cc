// Copyright 2027 The Alerse Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "chrome/browser/alerse_tabs/alerse_shared_tabs.h"

#include <algorithm>
#include <memory>
#include <utility>

#include "base/memory/raw_ptr.h"
#include "base/test/task_environment.h"
#include "components/sync/model/data_type_store.h"
#include "components/sync/model/entity_change.h"
#include "components/sync/protocol/entity_data.h"
#include "components/sync/protocol/entity_specifics.pb.h"
#include "components/sync/protocol/workspace_desk_specifics.pb.h"
#include "components/sync/test/data_type_store_test_util.h"
#include "components/sync/test/mock_data_type_local_change_processor.h"
#include "testing/gmock/include/gmock/gmock.h"
#include "testing/gtest/include/gtest/gtest.h"

namespace alerse {
namespace {

using ::testing::_;
using ::testing::NiceMock;
using ::testing::Return;

const GURL kA("https://a.test/");
const GURL kB("https://b.test/");

// A device's windows: what the service does to them comes back to it, as it
// does from real ones.
class FakeWindows : public SharedTabs::Delegate {
 public:
  LocalTab& Add(const GURL& url) {
    LocalTab tab;
    tab.id = next_id_++;
    tab.url = url;
    tabs_.push_back(tab);
    service_->OnTabsChanged();
    return tabs_.back();
  }

  LocalTab* Find(int id) {
    const auto it = std::ranges::find(tabs_, id, &LocalTab::id);
    return it == tabs_.end() ? nullptr : &*it;
  }

  // SharedTabs::Delegate:
  std::optional<std::vector<LocalTab>> GetTabs() override {
    return restored_ ? std::optional(tabs_) : std::nullopt;
  }
  void Open(const SharedTab& tab) override { Add(tab.url).shared_id = tab.id; }
  void Navigate(int id, const SharedTab& tab) override {
    Find(id)->url = tab.url;
  }
  void Close(int id) override {
    const std::string shared_id = Find(id)->shared_id;
    std::erase_if(tabs_, [id](const LocalTab& tab) { return tab.id == id; });
    service_->OnTabClosed(id, shared_id);
  }
  void Bind(int id, const std::string& shared_id) override {
    Find(id)->shared_id = shared_id;
  }

  raw_ptr<SharedTabs> service_;
  bool restored_ = true;
  std::vector<LocalTab> tabs_;

 private:
  int next_id_ = 1;
};

syncer::EntityData Entity(const std::string& id, const GURL& url) {
  syncer::EntityData data;
  auto* desk = data.specifics.mutable_workspace_desk();
  desk->set_uuid(id);
  desk->mutable_desk()
      ->add_apps()
      ->mutable_app()
      ->mutable_browser_app_window()
      ->add_tabs()
      ->set_url(url.spec());
  return data;
}

class AlerseSharedTabsTest : public testing::Test {
 public:
  AlerseSharedTabsTest() {
    auto processor =
        std::make_unique<NiceMock<syncer::MockDataTypeLocalChangeProcessor>>();
    processor_ = processor.get();
    ON_CALL(*processor_, IsTrackingMetadata()).WillByDefault(Return(true));
    service_ = std::make_unique<SharedTabs>(
        std::move(processor),
        syncer::DataTypeStoreTestUtil::FactoryForInMemoryStoreForTest());
    windows_.service_ = service_.get();
    service_->SetDelegate(&windows_);
    Settle();
  }

  ~AlerseSharedTabsTest() override {
    processor_ = nullptr;
    windows_.service_ = nullptr;
    service_->Shutdown();
  }

  void Settle() { environment_.FastForwardBy(base::Seconds(5)); }

  void Receive(std::unique_ptr<syncer::EntityChange> change) {
    TabStore& store = service_->store_for_testing();
    syncer::EntityChangeList changes;
    changes.push_back(std::move(change));
    EXPECT_FALSE(store.ApplyIncrementalSyncChanges(
        store.CreateMetadataChangeList(), std::move(changes)));
  }

  std::vector<SharedTab> Shared() {
    return service_->store_for_testing().GetTabs();
  }

 protected:
  base::test::TaskEnvironment environment_{
      base::test::TaskEnvironment::TimeSource::MOCK_TIME};
  FakeWindows windows_;
  std::unique_ptr<SharedTabs> service_;
  raw_ptr<NiceMock<syncer::MockDataTypeLocalChangeProcessor>> processor_;
};

TEST_F(AlerseSharedTabsTest, ATabHereIsSentAndItsCloseToo) {
  EXPECT_CALL(*processor_, Put(_, _, _)).Times(1);
  const int id = windows_.Add(kA).id;
  Settle();
  ASSERT_EQ(1u, Shared().size());
  EXPECT_EQ(kA, Shared()[0].url);
  EXPECT_EQ(Shared()[0].id, windows_.tabs_[0].shared_id);

  EXPECT_CALL(*processor_, Delete(Shared()[0].id, _, _)).Times(1);
  windows_.Close(id);
  Settle();
  EXPECT_TRUE(Shared().empty());
}

TEST_F(AlerseSharedTabsTest, AnotherDevicesTabComesMovesAndGoes) {
  // Nothing received is sent back.
  EXPECT_CALL(*processor_, Put(_, _, _)).Times(0);
  EXPECT_CALL(*processor_, Delete(_, _, _)).Times(0);
  Receive(syncer::EntityChange::CreateAdd("x", Entity("x", kA)));
  Settle();
  ASSERT_EQ(1u, windows_.tabs_.size());
  EXPECT_EQ(kA, windows_.tabs_[0].url);

  Receive(syncer::EntityChange::CreateUpdate("x", Entity("x", kB)));
  Settle();
  ASSERT_EQ(1u, windows_.tabs_.size());
  EXPECT_EQ(kB, windows_.tabs_[0].url);

  Receive(syncer::EntityChange::CreateDelete("x", syncer::EntityData()));
  Settle();
  EXPECT_TRUE(windows_.tabs_.empty());
}

TEST_F(AlerseSharedTabsTest, TheTabOnScreenWaits) {
  Receive(syncer::EntityChange::CreateAdd("x", Entity("x", kA)));
  Settle();
  windows_.tabs_[0].shown = true;
  Receive(syncer::EntityChange::CreateUpdate("x", Entity("x", kB)));
  Settle();
  EXPECT_EQ(kA, windows_.tabs_[0].url);
  windows_.tabs_[0].shown = false;
  service_->OnTabsChanged();
  Settle();
  EXPECT_EQ(kB, windows_.tabs_[0].url);

  windows_.tabs_[0].shown = true;
  Receive(syncer::EntityChange::CreateDelete("x", syncer::EntityData()));
  Settle();
  EXPECT_EQ(1u, windows_.tabs_.size());
  windows_.tabs_[0].shown = false;
  service_->OnTabsChanged();
  Settle();
  EXPECT_TRUE(windows_.tabs_.empty());
}

// The list loads before the last session's tabs are back.
TEST_F(AlerseSharedTabsTest, WaitsForTheSessionToBeRestored) {
  Receive(syncer::EntityChange::CreateAdd("x", Entity("x", kA)));
  Settle();
  windows_.restored_ = false;
  Receive(syncer::EntityChange::CreateDelete("x", syncer::EntityData()));
  Receive(syncer::EntityChange::CreateAdd("y", Entity("y", kB)));
  Settle();
  ASSERT_EQ(1u, windows_.tabs_.size());
  EXPECT_EQ("x", windows_.tabs_[0].shared_id);

  windows_.restored_ = true;
  service_->OnTabsChanged();
  Settle();
  ASSERT_EQ(1u, windows_.tabs_.size());
  EXPECT_EQ("y", windows_.tabs_[0].shared_id);
}

TEST_F(AlerseSharedTabsTest, TurningSyncOffClosesNothing) {
  windows_.Add(kA);
  Settle();
  ON_CALL(*processor_, IsTrackingMetadata()).WillByDefault(Return(false));
  TabStore& store = service_->store_for_testing();
  store.ApplyDisableSyncChanges(store.CreateMetadataChangeList());
  Settle();
  EXPECT_EQ(1u, windows_.tabs_.size());
  EXPECT_TRUE(Shared().empty());
}

TEST_F(AlerseSharedTabsTest, OnlyWebAddressesAreTaken) {
  const TabStore& store = service_->store_for_testing();
  EXPECT_TRUE(store.IsEntityDataValid(Entity("x", kA)));
  EXPECT_FALSE(
      store.IsEntityDataValid(Entity("x", GURL("javascript:alert(1)"))));
  EXPECT_FALSE(store.IsEntityDataValid(Entity("x", GURL("file:///etc"))));
  EXPECT_FALSE(store.IsEntityDataValid(Entity("", kA)));
}

}  // namespace
}  // namespace alerse
