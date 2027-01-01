// Copyright 2027 The Alerse Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CHROME_BROWSER_ALERSE_TABS_ALERSE_SHARED_TABS_H_
#define CHROME_BROWSER_ALERSE_TABS_ALERSE_SHARED_TABS_H_

#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include "base/memory/raw_ptr.h"
#include "base/memory/weak_ptr.h"
#include "base/timer/timer.h"
#include "chrome/browser/alerse_tabs/alerse_tab_merge.h"
#include "chrome/browser/alerse_tabs/alerse_tab_store.h"
#include "components/keyed_service/core/keyed_service.h"
#include "components/sync/model/data_type_store.h"

namespace syncer {
class DataTypeControllerDelegate;
}  // namespace syncer

namespace alerse {

// Keeps a Space's open tabs the same on every device of the account: a tab
// opened, closed or taken to another page on one is so on the others. What is
// on screen waits until the user leaves it.
class SharedTabs : public KeyedService, public TabStore::Observer {
 public:
  // The Space's windows.
  class Delegate {
   public:
    virtual ~Delegate() = default;
    // The Space's tabs, or nothing while they are not all there: no window is
    // open, or the last session is still being restored.
    virtual std::optional<std::vector<LocalTab>> GetTabs() = 0;
    // Opens a tab in the background, not loaded, that stands for `tab`.
    virtual void Open(const SharedTab& tab) = 0;
    virtual void Navigate(int id, const SharedTab& tab) = 0;
    virtual void Close(int id) = 0;
    // Stores with the tab which entry it stands for, empty for none.
    virtual void Bind(int id, const std::string& shared_id) = 0;
  };

  SharedTabs(std::unique_ptr<syncer::DataTypeLocalChangeProcessor> processor,
             syncer::OnceDataTypeStoreFactory create_store);
  ~SharedTabs() override;

  base::WeakPtr<syncer::DataTypeControllerDelegate> GetControllerDelegate();

  // Null when the Space's windows are going.
  void SetDelegate(Delegate* delegate);

  // Something about the tabs changed: one came, was shown, pinned or restored.
  void OnTabsChanged();
  // The user took the tab to another page: see IsUserNavigation().
  void OnTabNavigated(int id);
  // The user closed the tab itself, not its window or the browser.
  void OnTabClosed(int id, const std::string& shared_id);

  TabStore& store_for_testing() { return store_; }

  // TabStore::Observer:
  void OnSharedTabsChanged(const SharedTab* before) override;

  // KeyedService:
  void Shutdown() override;

 private:
  void UpdateAfter(base::TimeDelta delay);
  void Update();

  raw_ptr<Delegate> delegate_ = nullptr;
  // See MergeTabs().
  std::map<std::string, GURL> agreed_;
  // Entries as they were before another device changed or removed them while
  // this one's tabs were still being restored.
  std::map<std::string, GURL> before_;
  std::set<int> navigated_;
  base::OneShotTimer timer_;
  TabStore store_;
};

}  // namespace alerse

#endif  // CHROME_BROWSER_ALERSE_TABS_ALERSE_SHARED_TABS_H_
