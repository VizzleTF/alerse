// Copyright 2026 The Alerse Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CHROME_BROWSER_ALERSE_UPDATE_ALERSE_UPDATE_MANIFEST_H_
#define CHROME_BROWSER_ALERSE_UPDATE_ALERSE_UPDATE_MANIFEST_H_

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

#include "base/containers/span.h"
#include "url/gurl.h"

namespace alerse {

// An Ed25519 public key that signs update manifests.
using UpdateKey = std::array<uint8_t, 32>;

// What a release's update-<platform>-<arch>.json says about the package that
// installs it. The release workflow writes and signs it once that
// architecture's package is uploaded, so a release without the package has no
// manifest for it.
struct UpdateManifest {
  // MAJOR.MINOR.PATCH.
  std::string version;
  // An https URL on github.com.
  GURL url;
  int64_t size = 0;
  // Lowercase hex.
  std::string sha256;
  // The percentage of installations offered the update, 0 to 100.
  int rollout = 100;
};

// The manifest asset of release `version` for this platform and architecture.
GURL GetManifestUrl(std::string_view version);

// The manifest in `json`, or nullopt when a field is missing or malformed.
std::optional<UpdateManifest> ParseManifest(std::string_view json);

// Whether `signature` (raw, 64 bytes) is one of `keys`' Ed25519 signature of
// `json`, byte for byte as downloaded.
bool VerifyManifest(std::string_view json,
                    std::string_view signature,
                    base::span<const UpdateKey> keys);

// Whether an installation in `bucket` (0 to 99) takes an update rolled out to
// `rollout` percent.
bool InRollout(int bucket, int rollout);

}  // namespace alerse

#endif  // CHROME_BROWSER_ALERSE_UPDATE_ALERSE_UPDATE_MANIFEST_H_
