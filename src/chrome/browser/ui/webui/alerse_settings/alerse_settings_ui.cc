// Copyright 2026 The Alerse Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "chrome/browser/ui/webui/alerse_settings/alerse_settings_ui.h"

#include <memory>
#include <string>
#include <string_view>

#include "base/functional/bind.h"
#include "base/memory/ref_counted_memory.h"
#include "build/build_config.h"
#include "chrome/browser/alerse_update/alerse_update_checker.h"
#include "chrome/browser/alerse_update/alerse_version.h"
#include "chrome/browser/browser_process.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/ui/webui/alerse_welcome/alerse_welcome_handler.h"
#include "components/prefs/pref_service.h"
#include "content/public/browser/web_ui.h"
#include "content/public/browser/web_ui_data_source.h"

namespace {

#include "chrome/browser/ui/webui/alerse_common/alerse_page_style.inc"
#include "chrome/browser/ui/webui/alerse_common/alerse_settings_nav.inc"
#include "chrome/browser/ui/webui/alerse_settings/alerse_settings_page.inc"

std::string_view FindFile(const std::string& path) {
  if (path.empty() || path == "index.html") {
    return kAlerseSettingsHtml;
  }
  if (path == "base.css") {
    return kAlersePageBaseCss;
  }
  if (path == "settings_nav.css") {
    return kAlerseSettingsNavCss;
  }
  if (path == "settings_nav.js") {
    return kAlerseSettingsNavJs;
  }
  if (path == "alerse_settings.css") {
    return kAlerseSettingsCss;
  }
  if (path == "alerse_settings.js") {
    return kAlerseSettingsJs;
  }
  return {};
}

base::DictValue UpdateState() {
  const PrefService* local_state = g_browser_process->local_state();
  const std::string available = alerse::GetAvailableUpdate(local_state);
  return base::DictValue()
      .Set("version", ALERSE_VERSION)
      .Set("available", available)
      .Set("releaseUrl", available.empty()
                             ? alerse::GetLatestReleaseUrl().spec()
                             : alerse::GetReleaseUrl(available).spec())
      .Set("enabled", local_state->GetBoolean(alerse::kUpdateCheckEnabled))
      .Set("beta", alerse::OnBetaChannel(local_state))
      // macOS takes its pre-releases always (alerse_update_checker.h).
      .Set("betaAlways", static_cast<bool>(BUILDFLAG(IS_MAC)));
}

}  // namespace

bool AlerseSettingsUIConfig::IsWebUIEnabled(
    content::BrowserContext* browser_context) {
  return Profile::FromBrowserContext(browser_context)->IsRegularProfile();
}

AlerseSettingsUI::AlerseSettingsUI(content::WebUI* web_ui)
    : content::WebUIController(web_ui) {
  Profile* profile = Profile::FromWebUI(web_ui);
  content::WebUIDataSource* source = content::WebUIDataSource::CreateAndAdd(
      profile, kChromeUIAlerseSettingsHost);
  // The files are compiled in, so the page needs no resource bundle.
  source->SetRequestFilter(
      base::BindRepeating(
          [](const std::string& path) { return !FindFile(path).empty(); }),
      base::BindRepeating(
          [](const std::string& path,
             content::WebUIDataSource::GotDataCallback callback) {
            std::move(callback).Run(
                base::MakeRefCounted<base::RefCountedString>(
                    std::string(FindFile(path))));
          }));
  // The search engine, theme, Web Store, default browser and link options
  // are the welcome page's, which sets them for every Space.
  web_ui->AddMessageHandler(std::make_unique<AlerseWelcomeHandler>(profile));
  web_ui->AddMessageHandler(std::make_unique<AlerseSettingsUpdateHandler>());
}

AlerseSettingsUI::~AlerseSettingsUI() = default;

AlerseSettingsUpdateHandler::AlerseSettingsUpdateHandler() = default;

AlerseSettingsUpdateHandler::~AlerseSettingsUpdateHandler() = default;

void AlerseSettingsUpdateHandler::RegisterMessages() {
  web_ui()->RegisterMessageCallback(
      "getUpdateState",
      base::BindRepeating(&AlerseSettingsUpdateHandler::HandleGetUpdateState,
                          base::Unretained(this)));
  web_ui()->RegisterMessageCallback(
      "setUpdateOption",
      base::BindRepeating(&AlerseSettingsUpdateHandler::HandleSetUpdateOption,
                          base::Unretained(this)));
}

void AlerseSettingsUpdateHandler::HandleGetUpdateState(
    const base::ListValue& args) {
  AllowJavascript();
  ResolveJavascriptCallback(args[0], UpdateState());
}

// [callback, name, on]. The update checker sees the change and looks again.
void AlerseSettingsUpdateHandler::HandleSetUpdateOption(
    const base::ListValue& args) {
  AllowJavascript();
  if (args.size() != 3 || !args[1].is_string() || !args[2].is_bool()) {
    RejectJavascriptCallback(args[0], base::Value("bad arguments"));
    return;
  }
  PrefService* local_state = g_browser_process->local_state();
  const std::string& name = args[1].GetString();
  if (name == "enabled") {
    local_state->SetBoolean(alerse::kUpdateCheckEnabled, args[2].GetBool());
  } else if (name == "beta" && !BUILDFLAG(IS_MAC)) {
    local_state->SetBoolean(alerse::kUpdateCheckBeta, args[2].GetBool());
  } else {
    RejectJavascriptCallback(args[0], base::Value("unknown option"));
    return;
  }
  ResolveJavascriptCallback(args[0], UpdateState());
}
