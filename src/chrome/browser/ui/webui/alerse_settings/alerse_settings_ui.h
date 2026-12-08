// Copyright 2026 The Alerse Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_WEBUI_ALERSE_SETTINGS_ALERSE_SETTINGS_UI_H_
#define CHROME_BROWSER_UI_WEBUI_ALERSE_SETTINGS_ALERSE_SETTINGS_UI_H_

#include "base/values.h"
#include "content/public/browser/web_ui_controller.h"
#include "content/public/browser/web_ui_message_handler.h"
#include "content/public/browser/webui_config.h"
#include "content/public/common/url_constants.h"

class AlerseSettingsUI;

inline constexpr char kChromeUIAlerseSettingsHost[] = "alerse-settings";
inline constexpr char kChromeUIAlerseSettingsURL[] = "chrome://alerse-settings/";

class AlerseSettingsUIConfig
    : public content::DefaultWebUIConfig<AlerseSettingsUI> {
 public:
  AlerseSettingsUIConfig()
      : DefaultWebUIConfig(content::kChromeUIScheme,
                           kChromeUIAlerseSettingsHost) {}

  // content::WebUIConfig: only in a regular profile, as the welcome page,
  // whose handler it shares.
  bool IsWebUIEnabled(content::BrowserContext* browser_context) override;
};

// chrome://alerse-settings: the General section of the settings window (the
// search engine, light or dark, Peek and the Little window, the Web Store,
// the default browser, updates), with the sidebar every settings page shares
// (alerse_settings_nav.inc).
class AlerseSettingsUI : public content::WebUIController {
 public:
  explicit AlerseSettingsUI(content::WebUI* web_ui);
  AlerseSettingsUI(const AlerseSettingsUI&) = delete;
  AlerseSettingsUI& operator=(const AlerseSettingsUI&) = delete;
  ~AlerseSettingsUI() override;
};

// The update rows. The page calls:
//
//   getUpdateState()           -> {version, available, releaseUrl, enabled,
//                                  beta, betaAlways}
//   setUpdateOption(name, on)  -> state; name is "enabled" or "beta"
class AlerseSettingsUpdateHandler : public content::WebUIMessageHandler {
 public:
  AlerseSettingsUpdateHandler();
  AlerseSettingsUpdateHandler(const AlerseSettingsUpdateHandler&) = delete;
  AlerseSettingsUpdateHandler& operator=(const AlerseSettingsUpdateHandler&) =
      delete;
  ~AlerseSettingsUpdateHandler() override;

  // content::WebUIMessageHandler:
  void RegisterMessages() override;

 private:
  void HandleGetUpdateState(const base::ListValue& args);
  void HandleSetUpdateOption(const base::ListValue& args);
};

#endif  // CHROME_BROWSER_UI_WEBUI_ALERSE_SETTINGS_ALERSE_SETTINGS_UI_H_
