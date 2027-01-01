// Copyright 2027 The Alerse Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "components/sync/service/alerse_sync_account.h"

#include "base/test/task_environment.h"
#include "components/prefs/testing_pref_service.h"
#include "testing/gtest/include/gtest/gtest.h"

namespace syncer {
namespace {

class AlerseSyncAccountTest : public testing::Test {
 protected:
  AlerseSyncAccountTest() {
    AlerseSyncAccount::RegisterLocalStatePrefs(local_state_.registry());
  }

  // The id the Space gets when its profile starts with the prefs on disk.
  std::string Start() {
    TestingPrefServiceSimple prefs;
    AlerseSyncAccount::RegisterProfilePrefs(prefs.registry());
    AlerseSyncAccount::PrepareProfile(&local_state_, &prefs, "Profile 1");
    return AlerseSyncAccount::GetSpaceId(prefs);
  }

  base::test::SingleThreadTaskEnvironment task_environment_;
  TestingPrefServiceSimple local_state_;
};

TEST_F(AlerseSyncAccountTest, KeepsTheGivenIdUntilTheProfileIsWritten) {
  AlerseSyncAccount::SetSpaceIdOfNewProfile(&local_state_, "Profile 1", "one");
  EXPECT_EQ(Start(), "one");
  // Killed before the profile's prefs reached the disk.
  EXPECT_EQ(Start(), "one");

  task_environment_.RunUntilIdle();
  EXPECT_NE(Start(), "one");
}

TEST_F(AlerseSyncAccountTest, KeepsAnIdGivenDuringTheWrite) {
  AlerseSyncAccount::SetSpaceIdOfNewProfile(&local_state_, "Profile 1", "one");
  EXPECT_EQ(Start(), "one");
  AlerseSyncAccount::SetSpaceIdOfNewProfile(&local_state_, "Profile 1", "two");
  task_environment_.RunUntilIdle();
  EXPECT_EQ(Start(), "two");
}

}  // namespace
}  // namespace syncer
