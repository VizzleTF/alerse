// Copyright 2026 The Alerse Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "chrome/browser/ui/webui/alerse_links/alerse_google_account_throttle.h"

#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "base/functional/bind.h"
#include "base/location.h"
#include "base/memory/weak_ptr.h"
#include "base/task/sequenced_task_runner.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/ui/tabs/alerse_link_routes.h"
#include "chrome/browser/ui/webui/alerse_links/alerse_google_account.h"
#include "content/public/browser/navigation_controller.h"
#include "content/public/browser/navigation_handle.h"
#include "content/public/browser/navigation_throttle.h"
#include "content/public/browser/navigation_throttle_registry.h"
#include "content/public/browser/reload_type.h"
#include "content/public/browser/web_contents.h"
#include "content/public/common/referrer.h"
#include "third_party/blink/public/mojom/loader/referrer.mojom.h"
#include "ui/base/page_transition_types.h"
#include "url/gurl.h"
#include "url/origin.h"

namespace alerse {

namespace {

bool IsGoogleHost(std::string_view host) {
  return host == "google.com" || host.ends_with(".google.com");
}

class GoogleAccountThrottle : public content::NavigationThrottle {
 public:
  using content::NavigationThrottle::NavigationThrottle;

  ThrottleCheckResult WillStartRequest() override { return Check(); }
  // A short link (bit.ly/x) reaches Google only here.
  ThrottleCheckResult WillRedirectRequest() override { return Check(); }
  const char* GetNameForLogging() override {
    return "AlerseGoogleAccountThrottle";
  }

 private:
  ThrottleCheckResult Check() {
    content::NavigationHandle* handle = navigation_handle();
    if (handle->IsPost() ||
        handle->GetReloadType() != content::ReloadType::NONE ||
        (handle->GetPageTransition() & ui::PAGE_TRANSITION_FORWARD_BACK)) {
      return PROCEED;
    }
    const std::optional<url::Origin>& initiator = handle->GetInitiatorOrigin();
    if (initiator && IsGoogleHost(initiator->host())) {
      return PROCEED;
    }
    const std::vector<GURL>& chain = handle->GetRedirectChain();
    if (chain.size() > 1 && IsGoogleHost(chain[chain.size() - 2].host())) {
      return PROCEED;
    }
    content::WebContents* contents = handle->GetWebContents();
    Profile* profile = Profile::FromBrowserContext(contents->GetBrowserContext());
    if (profile->IsOffTheRecord()) {
      return PROCEED;
    }
    const GURL url = WithGoogleAccount(
        handle->GetURL(),
        GetGoogleAccount(LinkRouteSpaceOf(profile->GetPath())));
    if (!url.is_valid()) {
      return PROCEED;
    }
    // Posted: a navigation cannot start another while it is being decided.
    // The new one names its account, so it passes.
    base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
        FROM_HERE,
        base::BindOnce(
            [](base::WeakPtr<content::WebContents> contents, GURL url,
               content::Referrer referrer, ui::PageTransition transition) {
              if (contents) {
                contents->GetController().LoadURL(url, referrer, transition,
                                                  std::string());
              }
            },
            contents->GetWeakPtr(), url, content::Referrer(handle->GetReferrer()),
            handle->GetPageTransition()));
    return CANCEL_AND_IGNORE;
  }
};

}  // namespace

void MaybeAddGoogleAccountThrottle(
    content::NavigationThrottleRegistry& registry) {
  if (registry.GetNavigationHandle().IsInPrimaryMainFrame()) {
    registry.AddThrottle(std::make_unique<GoogleAccountThrottle>(registry));
  }
}

}  // namespace alerse
