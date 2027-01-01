// Copyright 2027 The Alerse Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CHROME_BROWSER_ALERSE_TABS_ALERSE_SHARED_TABS_WINDOWS_H_
#define CHROME_BROWSER_ALERSE_TABS_ALERSE_SHARED_TABS_WINDOWS_H_

// Ties each Space's shared list of tabs to its desktop windows
// (alerse_shared_tabs.h). Declared apart from its implementation, which needs
// the browser's UI, so that chrome_browser_main.cc can add it.

#include <memory>

class ChromeBrowserMainExtraParts;

namespace alerse {

std::unique_ptr<ChromeBrowserMainExtraParts> CreateSharedTabsWindows();

}  // namespace alerse

#endif  // CHROME_BROWSER_ALERSE_TABS_ALERSE_SHARED_TABS_WINDOWS_H_
