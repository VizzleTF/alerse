// Copyright 2026 The Alerse Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_WEBUI_ALERSE_LINKS_ALERSE_GOOGLE_ACCOUNT_THROTTLE_H_
#define CHROME_BROWSER_UI_WEBUI_ALERSE_LINKS_ALERSE_GOOGLE_ACCOUNT_THROTTLE_H_

namespace content {
class NavigationThrottleRegistry;
}  // namespace content

namespace alerse {

// Opens a link to a Google service in the Space's Google account
// (alerse_google_account.h). Only a link from outside Google: the address
// bar, a pinned item, another app or another site. Google's own pages keep
// the account they choose, so its account switcher still works.
void MaybeAddGoogleAccountThrottle(
    content::NavigationThrottleRegistry& registry);

}  // namespace alerse

#endif  // CHROME_BROWSER_UI_WEBUI_ALERSE_LINKS_ALERSE_GOOGLE_ACCOUNT_THROTTLE_H_
