// Copyright 2026 The Alerse Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_TABS_ALERSE_SETTINGS_WINDOW_H_
#define CHROME_BROWSER_UI_TABS_ALERSE_SETTINGS_WINDOW_H_

// Settings in a window of their own, as Arc's and its successors' are: the
// Settings menu item and Cmd+, open chrome://alerse-settings/ in a popup
// window, or bring forward the one already open. A popup has no tab strip
// and stays out of the Space window stacks (alerse_window_stack.h).

#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface_iterator.h"
#include "chrome/browser/ui/navigator/browser_navigator.h"
#include "chrome/browser/ui/navigator/browser_navigator_params.h"
#include "components/tabs/public/tab_interface.h"
#include "content/public/browser/web_contents.h"
#include "ui/base/base_window.h"
#include "ui/base/page_transition_types.h"
#include "ui/base/window_open_disposition.h"
#include "url/gurl.h"

namespace alerse {

inline constexpr char kSettingsWindowHost[] = "alerse-settings";
inline constexpr int kSettingsWindowWidth = 920;
inline constexpr int kSettingsWindowHeight = 680;

// The open settings window of `profile`, if there is one.
inline BrowserWindowInterface* FindSettingsWindow(Profile* profile) {
  BrowserWindowInterface* found = nullptr;
  ForEachCurrentBrowserWindowInterfaceOrderedByActivation(
      [&](BrowserWindowInterface* browser) {
        if (browser->GetProfile() != profile ||
            browser->GetType() != BrowserWindowInterface::TYPE_POPUP) {
          return true;
        }
        tabs::TabInterface* tab = browser->GetActiveTabInterface();
        if (tab && tab->GetContents() &&
            tab->GetContents()->GetVisibleURL().host() ==
                kSettingsWindowHost) {
          found = browser;
          return false;
        }
        return true;
      });
  return found;
}

inline void ShowSettingsWindow(Profile* profile) {
  if (!profile || profile->IsOffTheRecord()) {
    return;
  }
  if (BrowserWindowInterface* open = FindSettingsWindow(profile)) {
    open->GetWindow()->Show();
    open->GetWindow()->Activate();
    return;
  }
  NavigateParams params(profile, GURL("chrome://alerse-settings/"),
                        ui::PAGE_TRANSITION_AUTO_TOPLEVEL);
  params.disposition = WindowOpenDisposition::NEW_POPUP;
  params.window_features.bounds.set_width(kSettingsWindowWidth);
  params.window_features.bounds.set_height(kSettingsWindowHeight);
  params.window_features.has_width = true;
  params.window_features.has_height = true;
  params.window_action = NavigateParams::WindowAction::kShowWindow;
  Navigate(&params);
}

}  // namespace alerse

#endif  // CHROME_BROWSER_UI_TABS_ALERSE_SETTINGS_WINDOW_H_
