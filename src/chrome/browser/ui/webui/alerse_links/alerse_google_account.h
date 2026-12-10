// Copyright 2026 The Alerse Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_WEBUI_ALERSE_LINKS_ALERSE_GOOGLE_ACCOUNT_H_
#define CHROME_BROWSER_UI_WEBUI_ALERSE_LINKS_ALERSE_GOOGLE_ACCOUNT_H_

// A Space's Google account. Google opens its services in the account signed
// in first (authuser=0), so adding a second account to a Space moves every
// Gmail, Calendar or Docs link to it. With an account set for the Space, a
// link to a Google service that names no account opens in that one: Alerse
// adds authuser=<email>, which Google reads as "this account".

#include <string>
#include <string_view>

#include "url/gurl.h"

namespace alerse {

// Whether `host` is a Google service that takes authuser.
bool IsGoogleServiceHost(std::string_view host);

// `url` opened in the account `email`, or an empty GURL when it stays as it
// is: not a Google service, or it names an account already (authuser, or a
// /u/N/ path other than /u/0/). /u/0/ is the first account signed in, which
// is what a link copied from Google names when it means "mine", so it gives
// way to `email`.
GURL WithGoogleAccount(const GURL& url, std::string_view email);

// An address as people type it (" Me@Work.com ") in its stored form
// ("me@work.com"); "" for one that is not an address.
std::string NormalizeGoogleAccount(std::string_view typed);

}  // namespace alerse

#endif  // CHROME_BROWSER_UI_WEBUI_ALERSE_LINKS_ALERSE_GOOGLE_ACCOUNT_H_
