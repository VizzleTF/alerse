// Copyright 2027 The Alerse Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CHROME_BROWSER_ALERSE_TABS_ALERSE_TAB_MERGE_H_
#define CHROME_BROWSER_ALERSE_TABS_ALERSE_TAB_MERGE_H_

#include <map>
#include <string>
#include <utility>
#include <vector>

#include "url/gurl.h"

namespace alerse {

// An entry of a Space's shared list of tabs.
struct SharedTab {
  std::string id;
  GURL url;
  std::u16string title;

  friend bool operator==(const SharedTab&, const SharedTab&) = default;
};

// A tab of this device.
struct LocalTab {
  int id = 0;
  // The entry it stands for, empty if none.
  std::string shared_id;
  GURL url;
  std::u16string title;
  // On screen: never closed or moved to another page from afar.
  bool shown = false;
  // A favorite's or a pinned item's tab: those sync as bookmarks.
  bool pinned = false;
  // The user went to another page since the last merge.
  bool navigated = false;
};

// What makes this device's tabs and the shared list the same.
struct TabMergePlan {
  TabMergePlan();
  TabMergePlan(TabMergePlan&&);
  TabMergePlan& operator=(TabMergePlan&&);
  ~TabMergePlan();

  // On this device; the ints are LocalTab ids.
  std::vector<SharedTab> open;
  std::vector<std::pair<int, SharedTab>> navigate;
  std::vector<int> close;
  std::vector<std::pair<int, SharedTab>> bind;
  std::vector<int> unbind;

  // In the shared list.
  std::vector<LocalTab> add;
  std::vector<LocalTab> update;
  std::vector<std::string> remove;
};

// `agreed` holds the entries this device had a tab for since it started, with
// the address the two last had in common. A tab whose entry is gone was closed
// elsewhere only if its entry is there: without that memory the list may have
// been lost, and the tab is shared again instead of closed.
TabMergePlan MergeTabs(const std::vector<LocalTab>& tabs,
                       const std::vector<SharedTab>& shared,
                       const std::map<std::string, GURL>& agreed);

}  // namespace alerse

#endif  // CHROME_BROWSER_ALERSE_TABS_ALERSE_TAB_MERGE_H_
