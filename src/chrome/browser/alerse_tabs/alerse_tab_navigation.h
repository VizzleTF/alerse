// Copyright 2027 The Alerse Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CHROME_BROWSER_ALERSE_TABS_ALERSE_TAB_NAVIGATION_H_
#define CHROME_BROWSER_ALERSE_TABS_ALERSE_TAB_NAVIGATION_H_

namespace content {
class NavigationHandle;
}  // namespace content

namespace alerse {

// Whether the user took the tab to another page, one to take it to on the
// other devices too: not a page that redirected itself, nor a tab that came
// back or reloaded.
bool IsUserNavigation(content::NavigationHandle* handle);

}  // namespace alerse

#endif  // CHROME_BROWSER_ALERSE_TABS_ALERSE_TAB_NAVIGATION_H_
