// Copyright 2026 The Alerse Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CHROME_BROWSER_ALERSE_UPDATE_ALERSE_UPDATE_KEYS_H_
#define CHROME_BROWSER_ALERSE_UPDATE_ALERSE_UPDATE_KEYS_H_

#include <array>

#include "chrome/browser/alerse_update/alerse_update_manifest.h"

namespace alerse {

// The Ed25519 public keys whose signature on an update manifest lets Alerse
// install the update unattended: the release key, and the next one ahead of a
// rotation. Without a key Alerse only tells about updates. Make a key with
// `tools/update_manifest.sh key`; its private half lives only in the platform
// repository's release-signing environment.
inline constexpr std::array<UpdateKey, 0> kUpdateKeys = {};

}  // namespace alerse

#endif  // CHROME_BROWSER_ALERSE_UPDATE_ALERSE_UPDATE_KEYS_H_
