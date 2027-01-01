// Copyright 2027 The Alerse Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "chrome/browser/alerse_tabs/alerse_tab_navigation.h"

#include "chrome/browser/tab_group_sync/tab_group_sync_utils.h"
#include "content/public/browser/navigation_handle.h"
#include "content/public/browser/reload_type.h"
#include "content/public/browser/restore_type.h"

namespace alerse {

bool IsUserNavigation(content::NavigationHandle* handle) {
  return handle->IsInPrimaryMainFrame() &&
         handle->GetReloadType() == content::ReloadType::NONE &&
         handle->GetRestoreType() != content::RestoreType::kRestored &&
         tab_groups::TabGroupSyncUtils::IsSaveableNavigation(
             /*is_extension_navigation_allowed=*/false, handle);
}

}  // namespace alerse
