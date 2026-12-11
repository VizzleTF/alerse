// Copyright 2026 The Alerse Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "chrome/browser/ui/webui/alerse_links/alerse_google_account.h"

#include <algorithm>
#include <array>

#include "base/strings/escape.h"
#include "base/strings/string_util.h"
#include "net/base/url_util.h"

namespace alerse {

namespace {

constexpr auto kGoogleServiceHosts = std::to_array<std::string_view>({
    "admin.google.com",
    "analytics.google.com",
    "calendar.google.com",
    "chat.google.com",
    "console.cloud.google.com",
    "contacts.google.com",
    "docs.google.com",
    "drive.google.com",
    "groups.google.com",
    "keep.google.com",
    "lookerstudio.google.com",
    "mail.google.com",
    "meet.google.com",
    "myaccount.google.com",
    "photos.google.com",
    "script.google.com",
    "sites.google.com",
    "tasks.google.com",
});

}  // namespace

bool IsGoogleServiceHost(std::string_view host) {
  return std::ranges::find(kGoogleServiceHosts, host) !=
         kGoogleServiceHosts.end();
}

GURL WithGoogleAccount(const GURL& url, std::string_view email) {
  std::string value;
  if (email.empty() || !url.SchemeIs(url::kHttpsScheme) ||
      !IsGoogleServiceHost(url.host()) ||
      net::GetValueForKeyInQuery(url, "authuser", &value)) {
    return GURL();
  }
  std::string path(url.path());
  // The /u/<account>/ segment of mail.google.com/mail/u/0/ and the like.
  for (size_t at = path.find("/u/"); at != std::string::npos;
       at = path.find("/u/", at + 1)) {
    const size_t start = at + 3;
    const size_t end = std::min(path.find('/', start), path.size());
    if (end == start) {
      continue;
    }
    // An index names whichever account was signed in N-th, which changes as
    // accounts are added; an address names one account and is kept.
    if (!std::ranges::all_of(std::string_view(path).substr(start, end - start),
                             base::IsAsciiDigit<char>)) {
      return GURL();
    }
    path.erase(at, end - at);
    break;
  }
  if (path.empty()) {
    path = "/";
  }
  std::string query(url.query());
  if (!query.empty()) {
    query += '&';
  }
  query += "authuser=" + base::EscapeQueryParamValue(email, /*use_plus=*/true);
  GURL::Replacements replacements;
  replacements.SetPathStr(path);
  replacements.SetQueryStr(query);
  return url.ReplaceComponents(replacements);
}

std::string NormalizeGoogleAccount(std::string_view typed) {
  const std::string email =
      base::ToLowerASCII(base::TrimWhitespaceASCII(typed, base::TRIM_ALL));
  const size_t at = email.find('@');
  if (at == 0 || at == std::string::npos || email.find('@', at + 1) !=
          std::string::npos) {
    return std::string();
  }
  const size_t dot = email.find('.', at + 1);
  if (dot == std::string::npos || dot == at + 1 || email.back() == '.') {
    return std::string();
  }
  for (char c : email) {
    if (c <= ' ' || c == 0x7f || c == '/' || c == '?' || c == '#' ||
        c == '&') {
      return std::string();
    }
  }
  return email;
}

}  // namespace alerse
