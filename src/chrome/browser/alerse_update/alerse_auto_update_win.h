// Copyright 2026 The Alerse Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CHROME_BROWSER_ALERSE_UPDATE_ALERSE_AUTO_UPDATE_WIN_H_
#define CHROME_BROWSER_ALERSE_UPDATE_ALERSE_AUTO_UPDATE_WIN_H_

#include <memory>
#include <optional>
#include <string>
#include <string_view>

#include "base/files/file_path.h"
#include "base/functional/callback.h"
#include "base/memory/weak_ptr.h"
#include "chrome/browser/alerse_update/alerse_update_manifest.h"

namespace network {
class SimpleURLLoader;
}  // namespace network

namespace alerse {

// Whether this browser runs from an installation its installer made
// (BASE\Alerse\Application\chrome.exe beside VERSION\Installer\setup.exe),
// which the installer of a newer release can update. The portable zip is not
// one.
bool IsInstalledBuild(const base::FilePath& exe, std::string_view version);

// Whether the installer's exit code says it installed: a new version, or the
// same one repaired, or a new version beside the running one (in use).
bool IsInstallerSuccess(int exit_code);

// Installs release `version` unattended: downloads its signed manifest, checks
// the signature and the rollout, downloads the installer, checks its size and
// SHA-256 and runs it with --do-not-launch-chrome. With the browser running,
// the installer leaves new_chrome.exe beside chrome.exe, which takes its place
// at the next start. `done` gets whether the installer succeeded; never runs
// if this is destroyed first.
class AutoUpdate {
 public:
  using Done = base::OnceCallback<void(bool installed)>;

  AutoUpdate(std::string version, int bucket, Done done);
  AutoUpdate(const AutoUpdate&) = delete;
  AutoUpdate& operator=(const AutoUpdate&) = delete;
  ~AutoUpdate();

  void Start();

 private:
  void OnManifest(std::optional<std::string> body);
  void OnSignature(std::optional<std::string> body);
  void OnInstaller(base::FilePath file);
  void Finish(bool installed);

  const std::string version_;
  const int bucket_;
  Done done_;
  std::unique_ptr<network::SimpleURLLoader> loader_;
  std::string manifest_json_;
  std::optional<UpdateManifest> manifest_;
  base::WeakPtrFactory<AutoUpdate> weak_factory_{this};
};

}  // namespace alerse

#endif  // CHROME_BROWSER_ALERSE_UPDATE_ALERSE_AUTO_UPDATE_WIN_H_
