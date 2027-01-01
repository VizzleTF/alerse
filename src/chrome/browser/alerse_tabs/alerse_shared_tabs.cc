// Copyright 2027 The Alerse Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "chrome/browser/alerse_tabs/alerse_shared_tabs.h"

#include <memory>
#include <utility>

#include "base/functional/bind.h"
#include "base/location.h"
#include "base/uuid.h"
#include "components/sync/model/data_type_controller_delegate.h"
#include "components/sync/model/data_type_local_change_processor.h"

namespace alerse {

namespace {

// Long enough for a page to give its title and for a burst of changes.
constexpr base::TimeDelta kLocalDelay = base::Seconds(1);

}  // namespace

SharedTabs::SharedTabs(
    std::unique_ptr<syncer::DataTypeLocalChangeProcessor> processor,
    syncer::OnceDataTypeStoreFactory create_store)
    : store_(std::move(processor), std::move(create_store), this) {}

SharedTabs::~SharedTabs() = default;

base::WeakPtr<syncer::DataTypeControllerDelegate>
SharedTabs::GetControllerDelegate() {
  return store_.change_processor()->GetControllerDelegate();
}

void SharedTabs::SetDelegate(Delegate* delegate) {
  delegate_ = delegate;
  if (delegate_) {
    OnTabsChanged();
  }
}

void SharedTabs::OnTabsChanged() {
  UpdateAfter(kLocalDelay);
}

void SharedTabs::OnTabNavigated(int id) {
  navigated_.insert(id);
  OnTabsChanged();
}

void SharedTabs::OnTabClosed(int id, const std::string& shared_id) {
  navigated_.erase(id);
  if (shared_id.empty() || !store_.IsReady()) {
    return;
  }
  agreed_.erase(shared_id);
  store_.Remove(shared_id);
}

void SharedTabs::OnSharedTabsChanged(const SharedTab* before) {
  if (before) {
    before_.try_emplace(before->id, before->url);
    return;
  }
  if (!store_.IsReady()) {
    agreed_.clear();
    before_.clear();
  }
  // Posted: this runs inside sync's own work.
  UpdateAfter(base::TimeDelta());
}

void SharedTabs::Shutdown() {
  timer_.Stop();
  delegate_ = nullptr;
}

void SharedTabs::UpdateAfter(base::TimeDelta delay) {
  if (timer_.IsRunning() && timer_.GetCurrentDelay() <= delay) {
    return;
  }
  // Unretained: the timer is this object's.
  timer_.Start(FROM_HERE, delay,
               base::BindOnce(&SharedTabs::Update, base::Unretained(this)));
}

void SharedTabs::Update() {
  if (!delegate_ || !store_.IsReady()) {
    return;
  }
  std::optional<std::vector<LocalTab>> tabs = delegate_->GetTabs();
  if (!tabs) {
    return;
  }
  for (LocalTab& tab : *tabs) {
    tab.navigated = navigated_.contains(tab.id);
    if (const auto it = before_.find(tab.shared_id); it != before_.end()) {
      agreed_.try_emplace(it->first, it->second);
    }
  }
  before_.clear();
  navigated_.clear();

  const TabMergePlan plan = MergeTabs(*tabs, store_.GetTabs(), agreed_);

  for (const std::string& id : plan.remove) {
    store_.Remove(id);
    agreed_.erase(id);
  }
  for (int id : plan.unbind) {
    delegate_->Bind(id, std::string());
  }
  for (const auto& [id, entry] : plan.bind) {
    delegate_->Bind(id, entry.id);
  }
  for (const LocalTab& tab : plan.add) {
    const SharedTab entry{base::Uuid::GenerateRandomV4().AsLowercaseString(),
                          tab.url, tab.title};
    store_.Put(entry);
    delegate_->Bind(tab.id, entry.id);
    agreed_[entry.id] = entry.url;
  }
  for (const LocalTab& tab : plan.update) {
    store_.Put({tab.shared_id, tab.url, tab.title});
    agreed_[tab.shared_id] = tab.url;
  }

  // What waits for the user to leave the tab stays to be agreed on.
  std::set<std::string> waiting;
  for (const LocalTab& tab : *tabs) {
    if (tab.shown) {
      waiting.insert(tab.shared_id);
    }
  }
  for (const SharedTab& entry : store_.GetTabs()) {
    if (!waiting.contains(entry.id)) {
      agreed_[entry.id] = entry.url;
    } else {
      agreed_.try_emplace(entry.id, entry.url);
    }
  }

  // Last: these come back as changes of the tabs.
  for (const auto& [id, entry] : plan.navigate) {
    delegate_->Navigate(id, entry);
  }
  for (const SharedTab& entry : plan.open) {
    delegate_->Open(entry);
  }
  for (int id : plan.close) {
    delegate_->Close(id);
  }
}

}  // namespace alerse
