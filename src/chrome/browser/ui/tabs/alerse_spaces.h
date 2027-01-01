// Copyright 2026 The Alerse Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_TABS_ALERSE_SPACES_H_
#define CHROME_BROWSER_UI_TABS_ALERSE_SPACES_H_

// What a tab carries for the sidebar. A Space is a Chromium profile
// (docs/adr/0001-space-profiles.md): the list of Spaces is
// alerse_space_registry.h, their windows are alerse_window_stack.h.

#include <memory>
#include <string>
#include <utility>

#include "base/supports_user_data.h"
#include "content/public/browser/web_contents.h"

namespace alerse {

// Tab extra data: uuid of the sidebar's pinned item (a bookmark) the tab is
// bound to, "" once unbound. A uuid, unlike a node id, survives sync.
inline constexpr char kPinnedTabExtraDataKey[] = "arcomium.pinned";

// Tab extra data: the entry of the shared list of tabs the tab stands for
// (alerse_tabs/alerse_shared_tabs.h), and after a space the page it goes to
// once it is shown, if another device took it there.
inline constexpr char kSharedTabExtraDataKey[] = "alerse.shared_tab";

// Extra data on a tab's contents, so a rewrite of the session file keeps it
// and a restored tab has it again.
struct TabExtraData : public base::SupportsUserData::Data {
  explicit TabExtraData(std::string value) : value(std::move(value)) {}
  std::string value;
};

inline std::string GetTabExtraData(const content::WebContents* contents,
                                   const char* key) {
  const auto* data =
      static_cast<const TabExtraData*>(contents->GetUserData(key));
  return data ? data->value : std::string();
}

inline void SetTabExtraData(content::WebContents* contents,
                            const char* key,
                            const std::string& value) {
  if (value.empty()) {
    contents->RemoveUserData(key);
  } else {
    contents->SetUserData(key, std::make_unique<TabExtraData>(value));
  }
}

inline std::string GetPinnedTabUuid(const content::WebContents* contents) {
  return GetTabExtraData(contents, kPinnedTabExtraDataKey);
}

inline void SetPinnedTabUuid(content::WebContents* contents,
                             const std::string& uuid) {
  SetTabExtraData(contents, kPinnedTabExtraDataKey, uuid);
}

}  // namespace alerse

#endif  // CHROME_BROWSER_UI_TABS_ALERSE_SPACES_H_
