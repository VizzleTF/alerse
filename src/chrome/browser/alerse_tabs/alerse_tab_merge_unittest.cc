// Copyright 2027 The Alerse Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "chrome/browser/alerse_tabs/alerse_tab_merge.h"

#include "testing/gtest/include/gtest/gtest.h"

namespace alerse {
namespace {

const GURL kA("https://a.test/");
const GURL kB("https://b.test/");

LocalTab Tab(int id, const std::string& shared_id, const GURL& url) {
  LocalTab tab;
  tab.id = id;
  tab.shared_id = shared_id;
  tab.url = url;
  return tab;
}

bool IsEmpty(const TabMergePlan& plan) {
  return plan.open.empty() && plan.navigate.empty() && plan.close.empty() &&
         plan.bind.empty() && plan.unbind.empty() && plan.add.empty() &&
         plan.update.empty() && plan.remove.empty();
}

TEST(AlerseTabMergeTest, FirstMergeIsTheUnionWithoutDoubles) {
  const TabMergePlan plan =
      MergeTabs({Tab(1, "", kA), Tab(2, "", kA)},
                {{"x", kA, u""}, {"y", kB, u""}}, {});
  ASSERT_EQ(1u, plan.bind.size());
  EXPECT_EQ(1, plan.bind[0].first);
  EXPECT_EQ("x", plan.bind[0].second.id);
  ASSERT_EQ(1u, plan.add.size());
  EXPECT_EQ(2, plan.add[0].id);
  ASSERT_EQ(1u, plan.open.size());
  EXPECT_EQ("y", plan.open[0].id);
}

TEST(AlerseTabMergeTest, NothingToDoOnceTheSame) {
  EXPECT_TRUE(IsEmpty(
      MergeTabs({Tab(1, "x", kA)}, {{"x", kA, u""}}, {{"x", kA}})));
}

// A site may send this device elsewhere, such as to its sign-in page.
TEST(AlerseTabMergeTest, ARedirectIsNotSentBack) {
  EXPECT_TRUE(IsEmpty(
      MergeTabs({Tab(1, "x", kB)}, {{"x", kA, u""}}, {{"x", kA}})));
  EXPECT_TRUE(IsEmpty(MergeTabs({Tab(1, "x", kB)}, {{"x", kA, u""}}, {})));
}

TEST(AlerseTabMergeTest, ClosedElsewhereClosesHereOnceOffScreen) {
  LocalTab tab = Tab(1, "x", kA);
  EXPECT_EQ(std::vector<int>{1}, MergeTabs({tab}, {}, {{"x", kA}}).close);
  tab.shown = true;
  EXPECT_TRUE(IsEmpty(MergeTabs({tab}, {}, {{"x", kA}})));
  tab.navigated = true;
  EXPECT_EQ(1u, MergeTabs({tab}, {}, {{"x", kA}}).add.size());
}

TEST(AlerseTabMergeTest, ALostListClosesNothing) {
  const TabMergePlan plan =
      MergeTabs({Tab(1, "x", kA), Tab(2, "y", kB)}, {}, {});
  EXPECT_TRUE(plan.close.empty());
  EXPECT_EQ(2u, plan.add.size());
}

TEST(AlerseTabMergeTest, NavigationGoesBothWays) {
  LocalTab tab = Tab(1, "x", kB);
  tab.navigated = true;
  EXPECT_EQ(1u, MergeTabs({tab}, {{"x", kA, u""}}, {{"x", kA}}).update.size());

  tab = Tab(1, "x", kA);
  TabMergePlan plan = MergeTabs({tab}, {{"x", kB, u""}}, {{"x", kA}});
  ASSERT_EQ(1u, plan.navigate.size());
  EXPECT_EQ(kB, plan.navigate[0].second.url);
  tab.shown = true;
  EXPECT_TRUE(IsEmpty(MergeTabs({tab}, {{"x", kB, u""}}, {{"x", kA}})));
}

TEST(AlerseTabMergeTest, PinningTakesTheTabOffTheList) {
  LocalTab tab = Tab(1, "x", kA);
  tab.pinned = true;
  const TabMergePlan plan = MergeTabs({tab}, {{"x", kA, u""}}, {{"x", kA}});
  EXPECT_EQ(std::vector<std::string>{"x"}, plan.remove);
  EXPECT_EQ(std::vector<int>{1}, plan.unbind);
  EXPECT_TRUE(plan.open.empty());
}

TEST(AlerseTabMergeTest, ATabCopiedWithItsEntryGetsItsOwn) {
  const TabMergePlan plan =
      MergeTabs({Tab(1, "x", kA), Tab(2, "x", kB)}, {{"x", kA, u""}},
                {{"x", kA}});
  ASSERT_EQ(1u, plan.add.size());
  EXPECT_EQ(2, plan.add[0].id);
}

TEST(AlerseTabMergeTest, AClosedWindowsTabsStayShared) {
  EXPECT_TRUE(IsEmpty(MergeTabs({}, {{"x", kA, u""}}, {{"x", kA}})));
}

TEST(AlerseTabMergeTest, BrowserPagesStayHere) {
  EXPECT_TRUE(
      IsEmpty(MergeTabs({Tab(1, "", GURL("chrome://settings/"))}, {}, {})));
}

// The session restored after a crash beside the shared tabs.
TEST(AlerseTabMergeTest, ATabRestoredTwiceClosesOnce) {
  const TabMergePlan plan = MergeTabs({Tab(1, "x", kA), Tab(2, "x", kA)},
                                      {{"x", kA, u"A"}}, {{"x", kA}});
  EXPECT_EQ(std::vector<int>{2}, plan.close);
  EXPECT_EQ(std::vector<int>{2}, plan.unbind);
  EXPECT_TRUE(plan.add.empty());
  EXPECT_TRUE(plan.remove.empty());
}

TEST(AlerseTabMergeTest, ALateTitleIsSentOnce) {
  LocalTab tab = Tab(1, "x", kA);
  tab.title = u"A";
  EXPECT_EQ(1u, MergeTabs({tab}, {{"x", kA, u""}}, {{"x", kA}}).update.size());
  EXPECT_TRUE(IsEmpty(MergeTabs({tab}, {{"x", kA, u"B"}}, {{"x", kA}})));
}

}  // namespace
}  // namespace alerse
