// Copyright 2026 The Alerse Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "chrome/browser/alerse_update/alerse_update_manifest.h"

#include "base/json/json_reader.h"
#include "base/strings/strcat.h"
#include "base/values.h"
#include "build/build_config.h"
#include "chrome/browser/alerse_update/alerse_update_checker.h"
#include "third_party/boringssl/src/include/openssl/curve25519.h"

namespace alerse {

namespace {

#if BUILDFLAG(IS_WIN)
constexpr char kPlatform[] = "windows";
#elif BUILDFLAG(IS_MAC)
constexpr char kPlatform[] = "macos";
#else
constexpr char kPlatform[] = "linux";
#endif

#if defined(ARCH_CPU_ARM64)
constexpr char kArch[] = "arm64";
#else
constexpr char kArch[] = "x64";
#endif

// Packages are about 100 MB; anything far off is not one.
constexpr int64_t kMaxPackageSize = int64_t{2} * 1024 * 1024 * 1024;

bool IsLowerHex(std::string_view text) {
  for (char c : text) {
    if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'))) {
      return false;
    }
  }
  return true;
}

}  // namespace

GURL GetManifestUrl(std::string_view version) {
  return GURL(base::StrCat({GetReleaseDownloadBase(), "v", version,
                            "/update-", kPlatform, "-", kArch, ".json"}));
}

std::optional<UpdateManifest> ParseManifest(std::string_view json) {
  std::optional<base::DictValue> dict =
      base::JSONReader::ReadDict(json, base::JSON_PARSE_RFC);
  if (!dict) {
    return std::nullopt;
  }
  const std::string* version = dict->FindString("version");
  const std::string* url = dict->FindString("url");
  const std::string* sha256 = dict->FindString("sha256");
  // JSON numbers past 2^31 come back as doubles.
  const std::optional<double> size = dict->FindDouble("size");
  const std::optional<int> rollout = dict->FindInt("rollout");
  if (!version || !ParseReleaseTag(*version) || version->starts_with('v') ||
      !url || !sha256 || sha256->size() != 64 || !IsLowerHex(*sha256) ||
      !size || *size <= 0 || *size > kMaxPackageSize) {
    return std::nullopt;
  }
  UpdateManifest manifest;
  manifest.version = *version;
  manifest.url = GURL(*url);
  if (!manifest.url.is_valid() || !manifest.url.SchemeIs("https") ||
      manifest.url.host() != "github.com") {
    return std::nullopt;
  }
  manifest.size = static_cast<int64_t>(*size);
  if (manifest.size != *size) {
    return std::nullopt;
  }
  manifest.sha256 = *sha256;
  if (rollout) {
    if (*rollout < 0 || *rollout > 100) {
      return std::nullopt;
    }
    manifest.rollout = *rollout;
  }
  return manifest;
}

bool VerifyManifest(std::string_view json,
                    std::string_view signature,
                    base::span<const UpdateKey> keys) {
  if (signature.size() != 64) {
    return false;
  }
  for (const UpdateKey& key : keys) {
    if (ED25519_verify(reinterpret_cast<const uint8_t*>(json.data()),
                       json.size(),
                       reinterpret_cast<const uint8_t*>(signature.data()),
                       key.data())) {
      return true;
    }
  }
  return false;
}

bool InRollout(int bucket, int rollout) {
  return bucket >= 0 && bucket < rollout;
}

}  // namespace alerse
