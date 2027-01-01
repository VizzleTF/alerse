// Copyright 2027 The Alerse Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "chrome/browser/alerse_tabs/alerse_tab_merge.h"

#include <set>

namespace alerse {

TabMergePlan::TabMergePlan() = default;
TabMergePlan::TabMergePlan(TabMergePlan&&) = default;
TabMergePlan& TabMergePlan::operator=(TabMergePlan&&) = default;
TabMergePlan::~TabMergePlan() = default;

TabMergePlan MergeTabs(const std::vector<LocalTab>& tabs,
                       const std::vector<SharedTab>& shared,
                       const std::map<std::string, GURL>& agreed) {
  TabMergePlan plan;
  std::map<std::string, const SharedTab*> entries;
  for (const SharedTab& entry : shared) {
    entries[entry.id] = &entry;
  }
  std::set<std::string> taken;
  std::vector<const LocalTab*> without_entry;

  for (const LocalTab& tab : tabs) {
    if (tab.pinned) {
      if (!tab.shared_id.empty()) {
        plan.unbind.push_back(tab.id);
        // A copy of the tab may still stand for the entry.
        if (entries.contains(tab.shared_id) &&
            taken.insert(tab.shared_id).second) {
          plan.remove.push_back(tab.shared_id);
        }
      }
      continue;
    }
    const auto known = agreed.find(tab.shared_id);
    const auto found = entries.find(tab.shared_id);
    if (found == entries.end()) {
      if (known == agreed.end() || tab.navigated) {
        without_entry.push_back(&tab);
      } else if (!tab.shown) {
        plan.close.push_back(tab.id);
      }
      continue;
    }
    const SharedTab& entry = *found->second;
    if (!taken.insert(tab.shared_id).second) {
      // A session restored beside the shared tabs, as after a crash, brings
      // each of them a second time.
      if (tab.url == entry.url && !tab.shown && !tab.navigated) {
        plan.unbind.push_back(tab.id);
        plan.close.push_back(tab.id);
      } else {
        without_entry.push_back(&tab);
      }
      continue;
    }
    if (tab.navigated) {
      if (tab.url.SchemeIsHTTPOrHTTPS() && tab.url != entry.url) {
        plan.update.push_back(tab);
      }
    } else if (tab.url == entry.url && entry.title.empty() &&
               !tab.title.empty()) {
      // The title came after the address was sent.
      plan.update.push_back(tab);
    } else if (known != agreed.end() && known->second != entry.url &&
               tab.url != entry.url && !tab.shown) {
      plan.navigate.emplace_back(tab.id, entry);
    }
  }

  for (const LocalTab* tab : without_entry) {
    if (!tab->url.SchemeIsHTTPOrHTTPS()) {
      continue;
    }
    // The same page open on two devices that start to share is one tab.
    const SharedTab* same = nullptr;
    for (const SharedTab& entry : shared) {
      if (entry.url == tab->url && !taken.contains(entry.id) &&
          !agreed.contains(entry.id)) {
        same = &entry;
        break;
      }
    }
    if (same) {
      taken.insert(same->id);
      plan.bind.emplace_back(tab->id, *same);
    } else {
      plan.add.push_back(*tab);
    }
  }

  for (const SharedTab& entry : shared) {
    // One that had a tab here went with its window: it stays closed here
    // until the next start.
    if (!taken.contains(entry.id) && !agreed.contains(entry.id)) {
      plan.open.push_back(entry);
    }
  }
  return plan;
}

}  // namespace alerse
