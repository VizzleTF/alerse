// Copyright 2027 The Alerse Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "chrome/browser/alerse_tabs/alerse_shared_tabs_windows.h"

#include <map>
#include <optional>
#include <string>
#include <vector>

#include "base/containers/span.h"
#include "base/memory/raw_ptr.h"
#include "base/memory/raw_ref.h"
#include "base/scoped_observation.h"
#include "base/time/time.h"
#include "chrome/browser/alerse_tabs/alerse_shared_tabs.h"
#include "chrome/browser/alerse_tabs/alerse_shared_tabs_factory.h"
#include "chrome/browser/alerse_tabs/alerse_tab_navigation.h"
#include "chrome/browser/chrome_browser_main_extra_parts.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/sessions/session_restore.h"
#include "chrome/browser/sessions/session_service.h"
#include "chrome/browser/sessions/session_service_factory.h"
#include "chrome/browser/ui/browser_tabrestore.h"
#include "chrome/browser/ui/browser_window/public/browser_collection_observer.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/browser_window/public/global_browser_collection.h"
#include "chrome/browser/ui/tab_ui_helper.h"
#include "chrome/browser/ui/tabs/alerse_spaces.h"
#include "chrome/browser/ui/tabs/tab_enums.h"
#include "chrome/browser/ui/tabs/tab_strip_model.h"
#include "chrome/browser/ui/tabs/tab_strip_model_observer.h"
#include "components/sessions/content/session_tab_helper.h"
#include "components/sessions/core/serialized_navigation_entry.h"
#include "components/sessions/core/serialized_user_agent_override.h"
#include "components/tabs/public/tab_interface.h"
#include "content/public/browser/navigation_controller.h"
#include "content/public/browser/navigation_entry.h"
#include "content/public/browser/navigation_handle.h"
#include "content/public/browser/web_contents.h"
#include "content/public/browser/web_contents_observer.h"

namespace alerse {

namespace {

// What kSharedTabExtraDataKey holds.
struct Binding {
  std::string shared_id;
  GURL next_page;
};

Binding GetBinding(const content::WebContents* contents) {
  const std::string data = GetTabExtraData(contents, kSharedTabExtraDataKey);
  const size_t space = data.find(' ');
  if (space == std::string::npos) {
    return {data, GURL()};
  }
  return {data.substr(0, space), GURL(data.substr(space + 1))};
}

void SetBinding(Profile* profile,
                content::WebContents* contents,
                const Binding& binding) {
  std::string data = binding.shared_id;
  if (!data.empty() && binding.next_page.is_valid()) {
    data += " " + binding.next_page.spec();
  }
  if (data == GetTabExtraData(contents, kSharedTabExtraDataKey)) {
    return;
  }
  SetTabExtraData(contents, kSharedTabExtraDataKey, data);
  SessionService* session = SessionServiceFactory::GetForProfile(profile);
  const SessionID window_id =
      sessions::SessionTabHelper::IdForWindowContainingTab(contents);
  const SessionID tab_id = sessions::SessionTabHelper::IdForTab(contents);
  if (session && window_id.is_valid() && tab_id.is_valid()) {
    session->AddTabExtraData(window_id, tab_id, kSharedTabExtraDataKey, data);
  }
}

// The windows of one Space, all stacks' together.
class SpaceTabs : public SharedTabs::Delegate, public TabStripModelObserver {
 public:
  SpaceTabs(Profile* profile, SharedTabs* shared)
      : profile_(profile), shared_(shared) {
    shared_->SetDelegate(this);
  }

  ~SpaceTabs() override {
    while (!browsers_.empty()) {
      RemoveBrowser(browsers_.back());
    }
    shared_->SetDelegate(nullptr);
  }

  void AddBrowser(BrowserWindowInterface* browser) {
    browsers_.push_back(browser);
    TabStripModel* const strip = browser->GetTabStripModel();
    strip->AddObserver(this);
    for (int i = 0; i < strip->count(); ++i) {
      Watch(strip->GetTabAtIndex(i));
    }
  }

  // Whether any window is left.
  bool RemoveBrowser(BrowserWindowInterface* browser) {
    if (std::erase(browsers_, browser)) {
      browser->GetTabStripModel()->RemoveObserver(this);
    }
    return !browsers_.empty();
  }

  void OnBrowserActivated(BrowserWindowInterface* browser) {
    if (std::erase(browsers_, browser)) {
      browsers_.push_back(browser);
    }
  }

  // SharedTabs::Delegate:
  std::optional<std::vector<LocalTab>> GetTabs() override {
    if (browsers_.empty() || SessionRestore::IsRestoring(profile_)) {
      return std::nullopt;
    }
    std::vector<LocalTab> tabs;
    for (BrowserWindowInterface* browser : browsers_) {
      TabStripModel* const strip = browser->GetTabStripModel();
      tabs::TabInterface* const active = strip->GetActiveTab();
      for (int i = 0; i < strip->count(); ++i) {
        tabs::TabInterface* const tab = strip->GetTabAtIndex(i);
        content::WebContents* const contents = tab->GetContents();
        const Binding binding = GetBinding(contents);
        LocalTab& local = tabs.emplace_back();
        local.id = IdOf(tab);
        local.shared_id = binding.shared_id;
        if (binding.next_page.is_valid()) {
          local.url = binding.next_page;
        } else if (content::NavigationEntry* entry =
                       contents->GetController().GetLastCommittedEntry()) {
          local.url = entry->GetVirtualURL();
          local.title = entry->GetTitle();
        }
        local.shown =
            tab == active || (active && tab->IsSplit() &&
                              tab->GetSplit() == active->GetSplit());
        local.pinned =
            strip->IsTabPinned(i) || !GetPinnedTabUuid(contents).empty();
      }
    }
    return tabs;
  }

  void Open(const SharedTab& tab) override {
    BrowserWindowInterface* const browser = browsers_.back();
    sessions::SerializedNavigationEntry page;
    page.set_index(0);
    page.set_virtual_url(tab.url);
    page.set_original_request_url(tab.url);
    page.set_title(tab.title);
    page.set_timestamp(base::Time::Now());
    // Restored rather than opened: it loads once it is shown.
    chrome::AddRestoredTab(
        browser, base::span_from_ref(page),
        browser->GetTabStripModel()->IndexOfFirstNonPinnedTab(),
        /*selected_navigation=*/0, /*extension_app_id=*/std::string(),
        /*group=*/std::nullopt, /*select=*/false, /*pin=*/false,
        base::TimeTicks(), base::Time(), /*storage_namespace=*/nullptr,
        sessions::SerializedUserAgentOverride(),
        {{kSharedTabExtraDataKey, tab.id}}, /*from_session_restore=*/false,
        /*is_active_browser=*/std::nullopt);
  }

  // The tab goes there once it is shown: until then the page would load, and
  // enter this device's history, for nobody.
  void Navigate(int id, const SharedTab& tab) override {
    if (tabs::TabInterface* const local = Find(id)) {
      SetBinding(profile_, local->GetContents(), {tab.id, tab.url});
      TabUIHelper::From(local)->SetPendingNavigationState(tab.url, tab.title);
    }
  }

  void Close(int id) override {
    for (BrowserWindowInterface* browser : browsers_) {
      TabStripModel* const strip = browser->GetTabStripModel();
      for (int i = 0; i < strip->count(); ++i) {
        if (IdOf(strip->GetTabAtIndex(i)) == id) {
          strip->CloseWebContentsAt(i, CLOSE_CREATE_HISTORICAL_TAB);
          return;
        }
      }
    }
  }

  void Bind(int id, const std::string& shared_id) override {
    if (tabs::TabInterface* const tab = Find(id)) {
      SetBinding(profile_, tab->GetContents(), {shared_id, GURL()});
    }
  }

  // TabStripModelObserver:
  void OnTabStripModelChanged(
      TabStripModel* strip,
      const TabStripModelChange& change,
      const TabStripSelectionChange& selection) override {
    switch (change.type()) {
      case TabStripModelChange::kInserted:
        for (const auto& inserted : change.GetInsert()->contents) {
          Watch(inserted.tab);
        }
        break;
      case TabStripModelChange::kRemoved:
        for (const auto& removed : change.GetRemove()->contents) {
          watchers_.erase(IdOf(removed.tab));
          // A window's tabs go with it, and come back with the session.
          if (TabRemoveReasonUtils::WillDeleteTab(removed.remove_reason) &&
              !strip->closing_all()) {
            shared_->OnTabClosed(IdOf(removed.tab),
                                 GetBinding(removed.contents).shared_id);
          }
        }
        break;
      case TabStripModelChange::kReplaced: {
        const auto* replaced = change.GetReplace();
        // Before the session hears of the new contents.
        SetBinding(profile_, replaced->new_contents,
                   GetBinding(replaced->old_contents));
        Watch(replaced->tab);
        break;
      }
      case TabStripModelChange::kMoved:
      case TabStripModelChange::kSelectionOnly:
        break;
    }
    if (selection.active_tab_changed() && selection.new_tab) {
      LoadNextPage(selection.new_tab);
    }
    if (change.type() != TabStripModelChange::kMoved) {
      shared_->OnTabsChanged();
    }
  }

  void OnTabPinnedStateChanged(tabs::TabInterface* tab, int index) override {
    shared_->OnTabsChanged();
  }

 private:
  // Tells of a tab's navigations.
  class Watcher : public content::WebContentsObserver {
   public:
    Watcher(SpaceTabs* space, tabs::TabInterface* tab)
        : content::WebContentsObserver(tab->GetContents()),
          space_(*space),
          id_(IdOf(tab)) {}

    void DidFinishNavigation(content::NavigationHandle* handle) override {
      if (!handle->IsInPrimaryMainFrame() || !handle->HasCommitted()) {
        return;
      }
      if (!IsUserNavigation(handle)) {
        return;
      }
      // The user got ahead of the page another device took the tab to. The
      // page's own moves and the load of a restored tab leave it waiting.
      SetBinding(space_->profile_, web_contents(),
                 {GetBinding(web_contents()).shared_id, GURL()});
      space_->shared_->OnTabNavigated(id_);
    }

    void TitleWasSet(content::NavigationEntry* entry) override {
      space_->shared_->OnTabsChanged();
    }

   private:
    const raw_ref<SpaceTabs> space_;
    const int id_;
  };

  static int IdOf(const tabs::TabInterface* tab) {
    return tab->GetHandle().raw_value();
  }

  tabs::TabInterface* Find(int id) {
    return watchers_.contains(id) ? tabs::TabHandle(id).Get() : nullptr;
  }

  void Watch(tabs::TabInterface* tab) {
    watchers_[IdOf(tab)] = std::make_unique<Watcher>(this, tab);
  }

  void LoadNextPage(tabs::TabInterface* tab) {
    const Binding binding = GetBinding(tab->GetContents());
    if (!binding.next_page.is_valid()) {
      return;
    }
    SetBinding(profile_, tab->GetContents(), {binding.shared_id, GURL()});
    TabUIHelper::From(tab)->ClearPendingNavigationState();
    tab->GetContents()->GetController().LoadURLWithParams(
        content::NavigationController::LoadURLParams(binding.next_page));
  }

  const raw_ptr<Profile> profile_;
  const raw_ptr<SharedTabs> shared_;
  // The last one is the last the user was in.
  std::vector<raw_ptr<BrowserWindowInterface>> browsers_;
  std::map<int, std::unique_ptr<Watcher>> watchers_;
};

class SharedTabsWindows : public ChromeBrowserMainExtraParts,
                          public BrowserCollectionObserver {
 public:
  // ChromeBrowserMainExtraParts:
  void PreBrowserStart() override {
    observation_.Observe(GlobalBrowserCollection::GetInstance());
  }

  void PostMainMessageLoopRun() override {
    observation_.Reset();
    spaces_.clear();
  }

  // BrowserCollectionObserver:
  void OnBrowserCreated(BrowserWindowInterface* browser) override {
    SharedTabs* const shared =
        browser->GetType() == BrowserWindowInterface::TYPE_NORMAL
            ? SharedTabsFactory::GetForProfile(browser->GetProfile())
            : nullptr;
    if (!shared) {
      return;
    }
    std::unique_ptr<SpaceTabs>& space = spaces_[browser->GetProfile()];
    if (!space) {
      space = std::make_unique<SpaceTabs>(browser->GetProfile(), shared);
    }
    space->AddBrowser(browser);
  }

  void OnBrowserClosed(BrowserWindowInterface* browser) override {
    const auto it = spaces_.find(browser->GetProfile());
    if (it != spaces_.end() && !it->second->RemoveBrowser(browser)) {
      spaces_.erase(it);
    }
  }

  void OnBrowserActivated(BrowserWindowInterface* browser) override {
    const auto it = spaces_.find(browser->GetProfile());
    if (it != spaces_.end()) {
      it->second->OnBrowserActivated(browser);
    }
  }

 private:
  std::map<Profile*, std::unique_ptr<SpaceTabs>> spaces_;
  base::ScopedObservation<GlobalBrowserCollection, BrowserCollectionObserver>
      observation_{this};
};

}  // namespace

std::unique_ptr<ChromeBrowserMainExtraParts> CreateSharedTabsWindows() {
  return std::make_unique<SharedTabsWindows>();
}

}  // namespace alerse
