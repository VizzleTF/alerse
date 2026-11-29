// Copyright 2026 The Alerse Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CHROME_BROWSER_ON_DEVICE_TRANSLATION_ALERSE_TRANSLATE_PACKS_H_
#define CHROME_BROWSER_ON_DEVICE_TRANSLATION_ALERSE_TRANSLATE_PACKS_H_

// Where Alerse's on-device translation finds its library and language packs,
// in place of Chrome's component updater (docs/adr/0003-on-device-translation.md).
// The library, alerse_translate_kit, ships next to chrome.dll. A language pack
// is downloaded the first time a translation needs it, from a release of
// github.com/VizzleTF/alerse-translate-models: manifest.json there names each
// pack's zip and its SHA-256.

#include <memory>
#include <optional>
#include <string>
#include <utility>

#include "base/files/file_path.h"
#include "base/files/file_util.h"
#include "base/functional/bind.h"
#include "base/functional/callback.h"
#include "base/json/json_reader.h"
#include "base/path_service.h"
#include "base/strings/string_number_conversions.h"
#include "base/task/thread_pool.h"
#include "base/values.h"
#include "build/build_config.h"
#include "chrome/browser/browser_process.h"
#include "chrome/common/chrome_paths.h"
#include "crypto/hash.h"
#include "net/traffic_annotation/network_traffic_annotation.h"
#include "services/network/public/cpp/resource_request.h"
#include "services/network/public/cpp/shared_url_loader_factory.h"
#include "services/network/public/cpp/simple_url_loader.h"
#include "third_party/zlib/google/zip.h"
#include "url/gurl.h"

#if BUILDFLAG(IS_MAC)
#include "base/apple/bundle_locations.h"
#endif

namespace alerse_translate {

// Whether this build ships alerse_translate_kit: Windows x64 and macOS arm64.
// Elsewhere Chrome's own installer code runs, which ungoogled-chromium keeps
// from downloading anything.
#if (BUILDFLAG(IS_WIN) && defined(ARCH_CPU_X86_64)) || \
    (BUILDFLAG(IS_MAC) && defined(ARCH_CPU_ARM64))
inline constexpr bool kLibraryShipped = true;
#else
inline constexpr bool kLibraryShipped = false;
#endif

// The release whose packs this build uses.
inline constexpr char kPacksRelease[] =
    "https://github.com/VizzleTF/alerse-translate-models/releases/download/"
    "models-1/";

// The pack for Chromium's language pair `language1`_`language2` ("en_ru").
inline std::string PackName(const std::string& language1,
                            const std::string& language2) {
  return language1 + "_" + language2;
}

inline base::FilePath LibraryPath() {
#if BUILDFLAG(IS_MAC)
  return base::apple::FrameworkBundlePath()
      .Append("Libraries")
      .Append("alerse_translate_kit.dylib");
#else
  base::FilePath dir;
  base::PathService::Get(base::DIR_MODULE, &dir);
#if BUILDFLAG(IS_WIN)
  return dir.AppendASCII("alerse_translate_kit.dll");
#else
  return dir.AppendASCII("alerse_translate_kit.so");
#endif
#endif
}

// <user data>/AlerseTranslate: one folder per installed pack.
inline base::FilePath PacksDir() {
  base::FilePath dir;
  base::PathService::Get(chrome::DIR_USER_DATA, &dir);
  return dir.AppendASCII("AlerseTranslate");
}

inline constexpr net::NetworkTrafficAnnotationTag kTrafficAnnotation =
    net::DefineNetworkTrafficAnnotation("alerse_translate_packs", R"(
      semantics {
        sender: "Alerse on-device translation"
        description:
          "Downloads the language pack a translation needs: Mozilla's "
          "translation models for one language pair, from Alerse's GitHub "
          "releases. No page text is sent."
        trigger:
          "The user translates a page, or a site uses the Translator API, "
          "between two languages whose pack is not installed."
        data: "None; the request names only the language pair."
        destination: OTHER
        destination_other: "github.com"
      }
      policy {
        cookies_allowed: NO
        setting: "Turn off Offer to translate in Settings > Languages."
        policy_exception_justification: "Not implemented."
      })");

// Checks a downloaded pack and unpacks it into PacksDir(); returns the pack's
// folder, or an empty path. Runs where blocking is allowed.
inline base::FilePath VerifyAndUnpack(const base::FilePath& zip,
                                      const std::string& sha256,
                                      const std::string& name) {
  base::FilePath result;
  std::optional<std::vector<uint8_t>> data = base::ReadFileToBytes(zip);
  if (data && base::HexEncodeLower(crypto::hash::Sha256(*data)) == sha256) {
    const base::FilePath target = PacksDir().AppendASCII(name);
    const base::FilePath staging = PacksDir().AppendASCII(name + ".new");
    base::DeletePathRecursively(staging);
    if (zip::Unzip(zip, staging)) {
      base::DeletePathRecursively(target);
      if (base::Move(staging, target)) {
        result = target;
      }
    }
    base::DeletePathRecursively(staging);
  }
  base::DeleteFile(zip);
  return result;
}

// Downloads, checks and unpacks one pack. Owns itself until `done` runs with
// the pack's folder, or an empty path on any failure.
class PackDownload {
 public:
  using Progress = base::RepeatingCallback<void(int percent)>;
  using Done = base::OnceCallback<void(base::FilePath)>;

  static void Start(std::string name, Progress progress, Done done) {
    auto* download = new PackDownload(std::move(name), std::move(progress),
                                      std::move(done));
    download->FetchManifest();
  }

 private:
  PackDownload(std::string name, Progress progress, Done done)
      : name_(std::move(name)),
        progress_(std::move(progress)),
        done_(std::move(done)) {}

  std::unique_ptr<network::SimpleURLLoader> MakeLoader(const std::string& file) {
    auto request = std::make_unique<network::ResourceRequest>();
    request->url = GURL(std::string(kPacksRelease) + file);
    request->credentials_mode = network::mojom::CredentialsMode::kOmit;
    return network::SimpleURLLoader::Create(std::move(request),
                                            kTrafficAnnotation);
  }

  void FetchManifest() {
    loader_ = MakeLoader("manifest.json");
    loader_->DownloadToString(
        g_browser_process->shared_url_loader_factory().get(),
        base::BindOnce(&PackDownload::OnManifest, base::Unretained(this)),
        1024 * 1024);
  }

  void OnManifest(std::optional<std::string> body) {
    std::optional<base::DictValue> manifest =
        body ? base::JSONReader::ReadDict(*body, base::JSON_PARSE_RFC)
             : std::nullopt;
    const base::ListValue* packs =
        manifest ? manifest->FindList("packs") : nullptr;
    if (packs) {
      for (const base::Value& pack : *packs) {
        const base::DictValue* dict = pack.GetIfDict();
        const std::string* pair = dict ? dict->FindString("pair") : nullptr;
        const std::string* file = dict ? dict->FindString("file") : nullptr;
        const std::string* sha256 = dict ? dict->FindString("sha256") : nullptr;
        const std::optional<double> size =
            dict ? dict->FindDouble("size") : std::nullopt;
        if (pair && *pair == name_ && file && sha256 && size) {
          sha256_ = *sha256;
          size_ = *size;
          FetchPack(*file);
          return;
        }
      }
    }
    Finish(base::FilePath());
  }

  void FetchPack(const std::string& file) {
    loader_ = MakeLoader(file);
    loader_->SetOnDownloadProgressCallback(base::BindRepeating(
        &PackDownload::OnProgress, base::Unretained(this)));
    loader_->DownloadToTempFile(
        g_browser_process->shared_url_loader_factory().get(),
        base::BindOnce(&PackDownload::OnPack, base::Unretained(this)));
  }

  void OnProgress(uint64_t current) {
    if (size_ > 0) {
      progress_.Run(static_cast<int>(current * 100 / size_));
    }
  }

  void OnPack(base::FilePath zip) {
    if (zip.empty()) {
      Finish(base::FilePath());
      return;
    }
    base::ThreadPool::PostTaskAndReplyWithResult(
        FROM_HERE, {base::MayBlock(), base::TaskPriority::USER_VISIBLE},
        base::BindOnce(&VerifyAndUnpack, zip, sha256_, name_),
        base::BindOnce(&PackDownload::Finish, base::Unretained(this)));
  }

  void Finish(base::FilePath folder) {
    std::move(done_).Run(std::move(folder));
    delete this;
  }

  const std::string name_;
  Progress progress_;
  Done done_;
  std::unique_ptr<network::SimpleURLLoader> loader_;
  std::string sha256_;
  double size_ = 0;
};

}  // namespace alerse_translate

#endif  // CHROME_BROWSER_ON_DEVICE_TRANSLATION_ALERSE_TRANSLATE_PACKS_H_
