// Copyright 2026 The Alerse Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "chrome/browser/ui/webui/alerse_links/alerse_google_account.h"

#include "testing/gtest/include/gtest/gtest.h"
#include "url/gurl.h"

namespace alerse {
namespace {

std::string With(std::string_view url) {
  return WithGoogleAccount(GURL(url), "me@work.com").spec();
}

TEST(AlerseGoogleAccountTest, AddsTheAccount) {
  EXPECT_EQ("https://docs.google.com/document/d/abc/edit?authuser=me%40work.com",
            With("https://docs.google.com/document/d/abc/edit"));
  EXPECT_EQ("https://meet.google.com/abc-defg-hij?pli=1&authuser=me%40work.com",
            With("https://meet.google.com/abc-defg-hij?pli=1"));
  EXPECT_EQ("https://calendar.google.com/?authuser=me%40work.com",
            With("https://calendar.google.com"));
}

TEST(AlerseGoogleAccountTest, AccountIndexGivesWay) {
  EXPECT_EQ("https://mail.google.com/mail/?authuser=me%40work.com#inbox",
            With("https://mail.google.com/mail/u/0/#inbox"));
  EXPECT_EQ("https://calendar.google.com/calendar/r?authuser=me%40work.com",
            With("https://calendar.google.com/calendar/u/0/r"));
  EXPECT_EQ("https://mail.google.com/mail?authuser=me%40work.com",
            With("https://mail.google.com/mail/u/0"));
  EXPECT_EQ("https://mail.google.com/mail/?authuser=me%40work.com#inbox",
            With("https://mail.google.com/mail/u/2/#inbox"));
}

TEST(AlerseGoogleAccountTest, KeepsAnAccountTheLinkNames) {
  EXPECT_EQ("", With("https://mail.google.com/mail/u/you@home.com/"));
  EXPECT_EQ("", With("https://docs.google.com/document/d/abc/edit?authuser=1"));
  EXPECT_EQ("", With("https://drive.google.com/?usp=x&authuser=you%40home.com"));
}

TEST(AlerseGoogleAccountTest, OnlyGoogleServices) {
  EXPECT_EQ("", With("https://www.google.com/search?q=x"));
  EXPECT_EQ("", With("https://accounts.google.com/ServiceLogin"));
  EXPECT_EQ("", With("https://mail.google.com.evil.com/"));
  EXPECT_EQ("", With("http://mail.google.com/"));
  EXPECT_FALSE(WithGoogleAccount(GURL("https://mail.google.com/"), "").is_valid());
}

TEST(AlerseGoogleAccountTest, NormalizesAddresses) {
  EXPECT_EQ("me@work.com", NormalizeGoogleAccount("  Me@Work.com "));
  EXPECT_EQ("", NormalizeGoogleAccount(""));
  EXPECT_EQ("", NormalizeGoogleAccount("me"));
  EXPECT_EQ("", NormalizeGoogleAccount("@work.com"));
  EXPECT_EQ("", NormalizeGoogleAccount("me@work"));
  EXPECT_EQ("", NormalizeGoogleAccount("me@@work.com"));
  EXPECT_EQ("", NormalizeGoogleAccount("me@work.com."));
  EXPECT_EQ("", NormalizeGoogleAccount("me @work.com"));
  EXPECT_EQ("", NormalizeGoogleAccount("me@work.com&x=1"));
}

}  // namespace
}  // namespace alerse
