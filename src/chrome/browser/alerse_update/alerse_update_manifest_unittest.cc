// Copyright 2026 The Alerse Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "chrome/browser/alerse_update/alerse_update_manifest.h"

#include <array>
#include <string>

#include "base/strings/strcat.h"
#include "testing/gtest/include/gtest/gtest.h"
#include "third_party/boringssl/src/include/openssl/curve25519.h"

namespace alerse {
namespace {

constexpr char kManifest[] = R"({
  "version": "0.1.31",
  "url": "https://github.com/VizzleTF/alerse-win/releases/download/v0.1.31/alerse_v0.1.31_installer_x64.exe",
  "size": 3000000000,
  "sha256": "0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef",
  "rollout": 25
})";

std::string With(std::string_view field, std::string_view value) {
  std::string json = kManifest;
  const size_t start = json.find(base::StrCat({"\"", field, "\""}));
  const size_t end = json.find_first_of(",\n}", json.find(':', start));
  return json.replace(start, end - start,
                      base::StrCat({"\"", field, "\": ", value}));
}

TEST(AlerseUpdateManifestTest, Parses) {
  std::optional<UpdateManifest> manifest = ParseManifest(kManifest);
  ASSERT_TRUE(manifest);
  EXPECT_EQ(manifest->version, "0.1.31");
  EXPECT_EQ(manifest->url.host(), "github.com");
  EXPECT_EQ(manifest->size, 3000000000);
  EXPECT_EQ(manifest->rollout, 25);
  // Rollout is optional: everyone.
  EXPECT_EQ(ParseManifest(R"({"version": "1.2.3",
      "url": "https://github.com/a/b/c.exe", "size": 1,
      "sha256": "0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef"})")
                ->rollout,
            100);
}

TEST(AlerseUpdateManifestTest, RejectsMalformedFields) {
  EXPECT_FALSE(ParseManifest("not json"));
  EXPECT_FALSE(ParseManifest("[]"));
  EXPECT_FALSE(ParseManifest(With("version", R"("v0.1.31")")));
  EXPECT_FALSE(ParseManifest(With("version", R"("0.1")")));
  EXPECT_FALSE(ParseManifest(
      With("url", R"("http://github.com/a/b/c.exe")")));
  EXPECT_FALSE(ParseManifest(
      With("url", R"("https://example.com/a/b/c.exe")")));
  EXPECT_FALSE(ParseManifest(With("size", "0")));
  EXPECT_FALSE(ParseManifest(With("size", "1.5")));
  EXPECT_FALSE(ParseManifest(With("size", "9999999999999")));
  EXPECT_FALSE(ParseManifest(With("sha256", R"("0123")")));
  EXPECT_FALSE(ParseManifest(With(
      "sha256",
      R"("0123456789ABCDEF0123456789abcdef0123456789abcdef0123456789abcdef")")));
  EXPECT_FALSE(ParseManifest(With("rollout", "101")));
  EXPECT_FALSE(ParseManifest(With("rollout", "-1")));
}

TEST(AlerseUpdateManifestTest, VerifiesSignature) {
  std::array<uint8_t, 32> seed = {1, 2, 3};
  UpdateKey public_key;
  std::array<uint8_t, 64> private_key;
  ED25519_keypair_from_seed(public_key.data(), private_key.data(),
                            seed.data());
  const std::string json = kManifest;
  std::array<uint8_t, 64> signature;
  ASSERT_TRUE(ED25519_sign(signature.data(),
                           reinterpret_cast<const uint8_t*>(json.data()),
                           json.size(), private_key.data()));
  const std::string sig(signature.begin(), signature.end());

  UpdateKey other_key = public_key;
  other_key[0] ^= 1;
  const std::array<UpdateKey, 2> keys = {other_key, public_key};
  EXPECT_TRUE(VerifyManifest(json, sig, keys));
  EXPECT_FALSE(VerifyManifest(json, sig, base::span(keys).first(1u)));
  EXPECT_FALSE(VerifyManifest(json, sig, {}));
  // Any change to the manifest, the signature's length or its bytes fails.
  EXPECT_FALSE(VerifyManifest(json + " ", sig, keys));
  EXPECT_FALSE(VerifyManifest(json, sig.substr(1), keys));
  std::string bad_sig = sig;
  bad_sig[10] ^= 1;
  EXPECT_FALSE(VerifyManifest(json, bad_sig, keys));
}

TEST(AlerseUpdateManifestTest, Rollout) {
  EXPECT_TRUE(InRollout(0, 1));
  EXPECT_FALSE(InRollout(1, 1));
  EXPECT_TRUE(InRollout(99, 100));
  EXPECT_FALSE(InRollout(0, 0));
  EXPECT_FALSE(InRollout(-1, 100));
}

TEST(AlerseUpdateManifestTest, ManifestUrlNamesTheRelease) {
  const std::string url = GetManifestUrl("0.1.31").spec();
  EXPECT_TRUE(url.starts_with("https://github.com/VizzleTF/alerse-"));
  EXPECT_NE(url.find("/releases/download/v0.1.31/update-"), std::string::npos);
  EXPECT_TRUE(url.ends_with(".json"));
}

}  // namespace
}  // namespace alerse
