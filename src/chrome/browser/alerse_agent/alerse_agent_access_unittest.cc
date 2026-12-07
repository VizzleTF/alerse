// Copyright 2026 The Alerse Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "chrome/browser/alerse_agent/alerse_agent_access.h"

#include "testing/gtest/include/gtest/gtest.h"

namespace alerse::agent {
namespace {

TEST(AgentAccessTest, NothingBeforeApproval) {
  base::DictValue clients;
  EXPECT_FALSE(ClientDecision(clients, "claude-code"));
  EXPECT_EQ(AccessFor(clients, "claude-code", "Profile 2", "Profile 2"),
            Access::kNone);
  clients = WithDecision(std::move(clients), "claude-code", false);
  EXPECT_EQ(ClientDecision(clients, "claude-code"), false);
  EXPECT_EQ(AccessFor(clients, "claude-code", "Default", "Profile 2"),
            Access::kNone);
}

TEST(AgentAccessTest, DefaultsAfterApproval) {
  base::DictValue clients =
      WithDecision(base::DictValue(), "claude-code", true);
  EXPECT_EQ(AccessFor(clients, "claude-code", "Profile 2", "Profile 2"),
            Access::kRead);
  EXPECT_EQ(AccessFor(clients, "claude-code", "Default", "Profile 2"),
            Access::kMeta);
  // No agents' Space yet: every Space is kMeta.
  EXPECT_EQ(AccessFor(clients, "claude-code", "Default", ""), Access::kMeta);
  // Another client is not approved by this one's answer.
  EXPECT_EQ(AccessFor(clients, "other", "Profile 2", "Profile 2"),
            Access::kNone);
}

TEST(AgentAccessTest, SpaceLevelWins) {
  base::DictValue clients =
      WithDecision(base::DictValue(), "claude-code", true);
  clients = WithSpaceAccess(std::move(clients), "claude-code", "Profile 1",
                            Access::kNone);
  clients = WithSpaceAccess(std::move(clients), "claude-code", "Default",
                            Access::kRead);
  EXPECT_EQ(AccessFor(clients, "claude-code", "Profile 1", "Profile 2"),
            Access::kNone);
  EXPECT_EQ(AccessFor(clients, "claude-code", "Default", "Profile 2"),
            Access::kRead);
}

TEST(AgentAccessTest, Names) {
  for (Access access :
       {Access::kNone, Access::kMeta, Access::kOpen, Access::kRead}) {
    EXPECT_EQ(ParseAccess(AccessName(access)), access);
  }
  EXPECT_FALSE(ParseAccess("act"));
}

}  // namespace
}  // namespace alerse::agent
