// Copyright 2026 The Alerse Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "chrome/browser/alerse_update/alerse_auto_update_win.h"

#include <utility>

#include "base/command_line.h"
#include "base/files/file.h"
#include "base/files/file_util.h"
#include "base/functional/bind.h"
#include "base/logging.h"
#include "base/process/launch.h"
#include "base/process/process.h"
#include "base/strings/string_number_conversions.h"
#include "base/task/thread_pool.h"
#include "base/time/time.h"
#include "chrome/browser/alerse_update/alerse_update_keys.h"
#include "chrome/browser/browser_process.h"
#include "crypto/hash.h"
#include "net/traffic_annotation/network_traffic_annotation.h"
#include "services/network/public/cpp/resource_request.h"
#include "services/network/public/cpp/shared_url_loader_factory.h"
#include "services/network/public/cpp/simple_url_loader.h"
#include "services/network/public/mojom/fetch_api.mojom-shared.h"

namespace alerse {

namespace {

constexpr size_t kMaxManifestSize = 64 * 1024;
constexpr base::TimeDelta kDownloadTimeout = base::Minutes(30);
// A silent update takes a minute or two; one that hangs is given up on (and
// left running).
constexpr base::TimeDelta kInstallerTimeout = base::Minutes(10);

constexpr net::NetworkTrafficAnnotationTag kTrafficAnnotation =
    net::DefineNetworkTrafficAnnotation("alerse_auto_update", R"(
        semantics {
          sender: "Alerse automatic update"
          description:
            "Downloads the signed update manifest and the installer of a "
            "newer Alerse release the update check found, from that "
            "release's assets on GitHub, to install it in the background."
          trigger:
            "The update check found a newer release for this installation."
          data:
            "None: plain GETs of public URLs, without cookies."
          destination: OTHER
          destination_other: "GitHub release assets (github.com)."
        }
        policy {
          cookies_allowed: NO
          setting:
            "Off when the Local State pref alerse.update.auto_install or "
            "arcomium.update_check.enabled is false."
          policy_exception_justification:
            "Alerse has no enterprise policy for it."
        })");

std::unique_ptr<network::SimpleURLLoader> MakeLoader(const GURL& url) {
  auto request = std::make_unique<network::ResourceRequest>();
  request->url = url;
  request->credentials_mode = network::mojom::CredentialsMode::kOmit;
  return network::SimpleURLLoader::Create(std::move(request),
                                          kTrafficAnnotation);
}

bool SameName(const base::FilePath& path, const wchar_t* name) {
  return base::FilePath::CompareEqualIgnoreCase(path.BaseName().value(),
                                                name);
}

// Checks the downloaded installer and runs it; returns whether it installed.
// Runs where blocking is allowed. The installer is deleted either way.
bool VerifyAndRun(base::FilePath file, int64_t size, std::string sha256) {
  bool installed = false;
  std::optional<int64_t> file_size = base::GetFileSize(file);
  std::optional<std::vector<uint8_t>> data;
  if (file_size && *file_size == size) {
    data = base::ReadFileToBytes(file);
  }
  if (data && base::HexEncodeLower(crypto::hash::Sha256(*data)) == sha256) {
    // The installer must end in .exe to start; the temp file does not.
    const base::FilePath exe = file.AddExtension(L".exe");
    if (base::Move(file, exe)) {
      file = exe;
      base::CommandLine command(exe);
      command.AppendSwitch("do-not-launch-chrome");
      base::LaunchOptions options;
      options.start_hidden = true;
      base::Process process = base::LaunchProcess(command, options);
      int exit_code = -1;
      if (process.IsValid() &&
          process.WaitForExitWithTimeout(kInstallerTimeout, &exit_code)) {
        installed = IsInstallerSuccess(exit_code);
        LOG_IF(WARNING, !installed)
            << "Alerse: the update installer failed with " << exit_code;
      } else {
        LOG(WARNING) << "Alerse: the update installer did not run or finish";
      }
    }
  } else {
    LOG(WARNING) << "Alerse: the downloaded installer does not match its "
                    "manifest";
  }
  base::DeleteFile(file);
  return installed;
}

}  // namespace

bool IsInstalledBuild(const base::FilePath& exe, std::string_view version) {
  const base::FilePath application = exe.DirName();
  return SameName(exe, L"chrome.exe") && SameName(application, L"Application") &&
         SameName(application.DirName(), L"Alerse") &&
         base::PathExists(application.AppendASCII(version)
                              .Append(L"Installer")
                              .Append(L"setup.exe"));
}

bool IsInstallerSuccess(int exit_code) {
  // installer::InstallStatus: FIRST_INSTALL_SUCCESS, INSTALL_REPAIRED,
  // NEW_VERSION_UPDATED, IN_USE_UPDATED.
  return exit_code == 0 || exit_code == 1 || exit_code == 2 ||
         exit_code == 30;
}

AutoUpdate::AutoUpdate(std::string version, int bucket, Done done)
    : version_(std::move(version)), bucket_(bucket), done_(std::move(done)) {}

AutoUpdate::~AutoUpdate() = default;

void AutoUpdate::Start() {
  loader_ = MakeLoader(GetManifestUrl(version_));
  loader_->DownloadToString(
      g_browser_process->shared_url_loader_factory().get(),
      base::BindOnce(&AutoUpdate::OnManifest, weak_factory_.GetWeakPtr()),
      kMaxManifestSize);
}

void AutoUpdate::OnManifest(std::optional<std::string> body) {
  if (!body) {
    Finish(false);
    return;
  }
  manifest_json_ = std::move(*body);
  loader_ = MakeLoader(GURL(GetManifestUrl(version_).spec() + ".sig"));
  loader_->DownloadToString(
      g_browser_process->shared_url_loader_factory().get(),
      base::BindOnce(&AutoUpdate::OnSignature, weak_factory_.GetWeakPtr()),
      1024);
}

void AutoUpdate::OnSignature(std::optional<std::string> body) {
  if (!body || !VerifyManifest(manifest_json_, *body, kUpdateKeys)) {
    LOG_IF(WARNING, body) << "Alerse: the update manifest of " << version_
                          << " has no valid signature";
    Finish(false);
    return;
  }
  manifest_ = ParseManifest(manifest_json_);
  // The signed manifest must be for the release asked for, so an old signed
  // manifest cannot stand in for a newer release's.
  if (!manifest_ || manifest_->version != version_ ||
      !InRollout(bucket_, manifest_->rollout)) {
    Finish(false);
    return;
  }
  loader_ = MakeLoader(manifest_->url);
  loader_->SetTimeoutDuration(kDownloadTimeout);
  loader_->DownloadToTempFile(
      g_browser_process->shared_url_loader_factory().get(),
      base::BindOnce(&AutoUpdate::OnInstaller, weak_factory_.GetWeakPtr()),
      manifest_->size);
}

void AutoUpdate::OnInstaller(base::FilePath file) {
  loader_.reset();
  if (file.empty()) {
    Finish(false);
    return;
  }
  base::ThreadPool::PostTaskAndReplyWithResult(
      FROM_HERE,
      {base::MayBlock(), base::WithBaseSyncPrimitives(),
       base::TaskPriority::BEST_EFFORT,
       base::TaskShutdownBehavior::CONTINUE_ON_SHUTDOWN},
      base::BindOnce(&VerifyAndRun, std::move(file), manifest_->size,
                     manifest_->sha256),
      base::BindOnce(&AutoUpdate::Finish, weak_factory_.GetWeakPtr()));
}

void AutoUpdate::Finish(bool installed) {
  loader_.reset();
  std::move(done_).Run(installed);
}

}  // namespace alerse
