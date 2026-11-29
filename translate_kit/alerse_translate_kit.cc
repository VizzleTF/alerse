// Copyright 2026 The Alerse Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

// libtranslatekit for Alerse: the C ABI that Chromium's on-device translation
// service loads (components/on_device_translation/service/translate_kit_client.cc),
// implemented on Mozilla's Bergamot engine and Firefox Translations models.
//
// A language package is a folder with one subfolder per direction, named by
// the two language codes ("en_ru", "ru_en"), each holding model.bin,
// lex.bin and either vocab.spm or srcvocab.spm and trgvocab.spm. Files are
// read through the storage backend Chromium passes in, since the service
// runs in a sandbox.

#include <cstdint>
#include <cstring>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "translator/definitions.h"
#include "translator/response_options.h"
#include "translator/service.h"
#include "translator/translation_model.h"

#if defined(_WIN32)
#define TRANSLATE_KIT_EXPORT __declspec(dllexport)
#else
#define TRANSLATE_KIT_EXPORT __attribute__((visibility("default")))
#endif

extern "C" {

// Mirrors components/on_device_translation/service/translate_kit_structs.h.
typedef struct {
  const char* language_code;
  size_t language_code_size;
} TranslateKitLanguage;
typedef struct {
  const char* input_text;
  size_t input_text_size;
} TranslateKitInputText;
typedef struct {
  const char* buffer;
  size_t buffer_size;
} TranslateKitOutputText;
typedef struct {
  char* buffer;
  size_t buffer_size;
} TranslateKitVersion;
typedef struct {
  const char* package_config;
  size_t package_config_size;
} TranslateKitSetLanguagePackagesArgs;

typedef bool (*FileExistsFn)(const char*, size_t, bool*, std::uintptr_t);
typedef std::uintptr_t (*OpenForReadOnlyMemoryMapFn)(const char*, size_t, std::uintptr_t);
typedef void (*DeleteReadOnlyMemoryRegionFn)(std::uintptr_t, std::uintptr_t);
typedef const void* (*ReadOnlyMemoryRegionDataFn)(std::uintptr_t, std::uintptr_t);
typedef uint64_t (*ReadOnlyMemoryRegionLengthFn)(std::uintptr_t, std::uintptr_t);
typedef void (*TranslateCallbackFn)(TranslateKitOutputText, std::uintptr_t);
typedef void (*SentenceSplitCallbackFn)(TranslateKitOutputText, std::uintptr_t);

}  // extern "C"

namespace {

using marian::bergamot::AlignedMemory;
using marian::bergamot::BlockingService;
using marian::bergamot::MemoryBundle;
using marian::bergamot::ResponseOptions;
using marian::bergamot::TranslationModel;

// The engine options Firefox uses (translations-engine.worker.mjs), plus
// vocabulary names: the vocabularies come from memory, but Marian's embedding
// layer still reads options["vocabs"][i], which is out of range without them
// (harmless in WebAssembly, a crash natively).
constexpr char kModelConfig[] =
    "vocabs: [source.spm, target.spm]\n"
    "beam-size: 1\n"
    "normalize: 1.0\n"
    "word-penalty: 0\n"
    "max-length-break: 128\n"
    "mini-batch-words: 1024\n"
    "workspace: 128\n"
    "max-length-factor: 2.0\n"
    "skip-cost: true\n"
    "cpu-threads: 0\n"
    "quiet: true\n"
    "quiet-translation: true\n"
    "gemm-precision: int8shiftAlphaAll\n"
    "alignment: soft\n";

struct StorageBackend {
  FileExistsFn file_exists = nullptr;
  OpenForReadOnlyMemoryMapFn open = nullptr;
  DeleteReadOnlyMemoryRegionFn close = nullptr;
  ReadOnlyMemoryRegionDataFn data = nullptr;
  ReadOnlyMemoryRegionLengthFn length = nullptr;
  std::uintptr_t user_data = 0;
} g_storage;

bool FileExists(const std::string& path) {
  bool is_directory = false;
  return g_storage.file_exists(path.data(), path.size(), &is_directory,
                               g_storage.user_data) &&
         !is_directory;
}

// Copies a package file into memory aligned as the engine needs it; empty if
// the file cannot be read.
AlignedMemory ReadAligned(const std::string& path, size_t alignment) {
  const std::uintptr_t region =
      g_storage.open(path.data(), path.size(), g_storage.user_data);
  if (!region) {
    return AlignedMemory();
  }
  const uint64_t size = g_storage.length(region, g_storage.user_data);
  AlignedMemory memory(size, alignment);
  std::memcpy(memory.begin(), g_storage.data(region, g_storage.user_data), size);
  g_storage.close(region, g_storage.user_data);
  return memory;
}

struct Package {
  std::string language1;
  std::string language2;
  std::string path;
};

// Reads TranslateKitLanguagePackageConfig, a protobuf of
// `repeated TranslateKitLanguagePackage packages = 1` with string fields
// language1 = 1, language2 = 2, package_path = 3.
bool ReadVarint(std::string_view& in, uint64_t& value) {
  value = 0;
  for (int shift = 0; shift < 64 && !in.empty(); shift += 7) {
    const uint8_t byte = static_cast<uint8_t>(in.front());
    in.remove_prefix(1);
    value |= static_cast<uint64_t>(byte & 0x7f) << shift;
    if (!(byte & 0x80)) {
      return true;
    }
  }
  return false;
}

bool ReadField(std::string_view& in, uint64_t& field, std::string_view& bytes) {
  uint64_t key = 0;
  uint64_t size = 0;
  // every field of these messages is length-delimited (wire type 2)
  if (!ReadVarint(in, key) || (key & 7) != 2 || !ReadVarint(in, size) ||
      size > in.size()) {
    return false;
  }
  field = key >> 3;
  bytes = in.substr(0, size);
  in.remove_prefix(size);
  return true;
}

bool ParsePackages(std::string_view in, std::vector<Package>& packages) {
  while (!in.empty()) {
    uint64_t field = 0;
    std::string_view message;
    if (!ReadField(in, field, message)) {
      return false;
    }
    if (field != 1) {
      continue;
    }
    Package package;
    while (!message.empty()) {
      std::string_view value;
      if (!ReadField(message, field, value)) {
        return false;
      }
      if (field == 1) {
        package.language1 = value;
      } else if (field == 2) {
        package.language2 = value;
      } else if (field == 3) {
        package.path = value;
      }
    }
    packages.push_back(std::move(package));
  }
  return true;
}

struct Kit {
  std::vector<Package> packages;
  std::mutex mutex;
  BlockingService service{BlockingService::Config()};
};

struct Translator {
  Kit* kit = nullptr;
  std::shared_ptr<TranslationModel> model;
  // Set when the pair goes through English: `model` translates into English,
  // this one out of it.
  std::shared_ptr<TranslationModel> second_model;
};

constexpr char kPivot[] = "en";

// A text starting with this is HTML: the engine translates the text between
// the tags and keeps the tags (Alerse's page translation sends blocks so;
// components/translate/core/browser/alerse_translate_element.h).
constexpr char kHtmlMark[] = "<!--alerse-html-->";

// The folder of the model for `source` -> `target`, or "" if no package has
// that pair.
std::string DirectionDir(const std::vector<Package>& packages,
                         const std::string& source,
                         const std::string& target) {
  for (const Package& package : packages) {
    if ((package.language1 == source && package.language2 == target) ||
        (package.language1 == target && package.language2 == source)) {
      return package.path + "/" + source + "_" + target;
    }
  }
  return std::string();
}

std::shared_ptr<TranslationModel> LoadModel(const std::string& dir) {
  MemoryBundle bundle;
  AlignedMemory model = ReadAligned(dir + "/model.bin", 256);
  bundle.shortlist = ReadAligned(dir + "/lex.bin", 64);
  if (model.size() == 0 || bundle.shortlist.size() == 0) {
    return nullptr;
  }
  bundle.models.push_back(std::move(model));
  if (FileExists(dir + "/vocab.spm")) {
    auto vocab = std::make_shared<AlignedMemory>(ReadAligned(dir + "/vocab.spm", 64));
    bundle.vocabs = {vocab, vocab};
  } else {
    bundle.vocabs = {
        std::make_shared<AlignedMemory>(ReadAligned(dir + "/srcvocab.spm", 64)),
        std::make_shared<AlignedMemory>(ReadAligned(dir + "/trgvocab.spm", 64))};
  }
  for (const auto& vocab : bundle.vocabs) {
    if (vocab->size() == 0) {
      return nullptr;
    }
  }
  return std::make_shared<TranslationModel>(std::string(kModelConfig),
                                            std::move(bundle));
}

std::string_view View(TranslateKitLanguage language) {
  return std::string_view(language.language_code, language.language_code_size);
}

}  // namespace

extern "C" {

TRANSLATE_KIT_EXPORT bool GetTranslateKitVersion(TranslateKitVersion* version) {
  // Chromium refuses a library older than
  // kTranslationAPILibraryMinimumVersion (2025.1.10.0 in 157)
  constexpr std::string_view kVersion = "2026.11.29.0";
  if (!version || !version->buffer || version->buffer_size < kVersion.size()) {
    return false;
  }
  std::memcpy(version->buffer, kVersion.data(), kVersion.size());
  version->buffer_size = kVersion.size();
  return true;
}

TRANSLATE_KIT_EXPORT void InitializeStorageBackend(
    FileExistsFn file_exists,
    OpenForReadOnlyMemoryMapFn open_for_read_only_memory_map,
    DeleteReadOnlyMemoryRegionFn delete_read_only_memory_region,
    ReadOnlyMemoryRegionDataFn read_only_memory_region_data,
    ReadOnlyMemoryRegionLengthFn read_only_memory_region_length,
    std::uintptr_t user_data) {
  g_storage = {file_exists,
               open_for_read_only_memory_map,
               delete_read_only_memory_region,
               read_only_memory_region_data,
               read_only_memory_region_length,
               user_data};
}

TRANSLATE_KIT_EXPORT uintptr_t CreateTranslateKit() {
  return reinterpret_cast<uintptr_t>(new Kit());
}

TRANSLATE_KIT_EXPORT void DeleteTranslateKit(uintptr_t kit_ptr) {
  delete reinterpret_cast<Kit*>(kit_ptr);
}

TRANSLATE_KIT_EXPORT bool TranslateKitSetLanguagePackages(
    uintptr_t kit_ptr,
    TranslateKitSetLanguagePackagesArgs args) {
  std::vector<Package> packages;
  if (!ParsePackages(std::string_view(args.package_config, args.package_config_size),
                     packages)) {
    return false;
  }
  Kit* kit = reinterpret_cast<Kit*>(kit_ptr);
  std::lock_guard<std::mutex> lock(kit->mutex);
  kit->packages = std::move(packages);
  return true;
}

TRANSLATE_KIT_EXPORT uintptr_t TranslateKitCreateTranslator(
    uintptr_t kit_ptr,
    TranslateKitLanguage source_lang,
    TranslateKitLanguage target_lang) {
  Kit* kit = reinterpret_cast<Kit*>(kit_ptr);
  const std::string source(View(source_lang));
  const std::string target(View(target_lang));
  // Models translate to or from English; any other pair goes through English,
  // as Firefox does.
  std::string first_dir;
  std::string second_dir;
  {
    std::lock_guard<std::mutex> lock(kit->mutex);
    first_dir = DirectionDir(kit->packages, source, target);
    if (first_dir.empty() && source != kPivot && target != kPivot) {
      first_dir = DirectionDir(kit->packages, source, kPivot);
      second_dir = DirectionDir(kit->packages, kPivot, target);
      if (second_dir.empty()) {
        first_dir.clear();
      }
    }
  }
  if (first_dir.empty()) {
    return 0;
  }
  auto translator = std::make_unique<Translator>();
  translator->kit = kit;
  try {
    translator->model = LoadModel(first_dir);
    if (!second_dir.empty()) {
      translator->second_model = LoadModel(second_dir);
    }
  } catch (const std::exception&) {
    return 0;
  }
  if (!translator->model || (!second_dir.empty() && !translator->second_model)) {
    return 0;
  }
  return reinterpret_cast<uintptr_t>(translator.release());
}

TRANSLATE_KIT_EXPORT void DeleteTranslator(uintptr_t translator_ptr) {
  delete reinterpret_cast<Translator*>(translator_ptr);
}

TRANSLATE_KIT_EXPORT bool TranslatorTranslate(uintptr_t translator_ptr,
                                              TranslateKitInputText input,
                                              TranslateCallbackFn callback,
                                              std::uintptr_t user_data) {
  Translator* translator = reinterpret_cast<Translator*>(translator_ptr);
  std::string output;
  try {
    std::string_view text(input.input_text, input.input_text_size);
    ResponseOptions options;
    if (text.substr(0, sizeof(kHtmlMark) - 1) == kHtmlMark) {
      text.remove_prefix(sizeof(kHtmlMark) - 1);
      options.HTML = true;
    }
    std::vector<std::string> sources{std::string(text)};
    std::lock_guard<std::mutex> lock(translator->kit->mutex);
    auto responses =
        translator->second_model
            ? translator->kit->service.pivotMultiple(
                  translator->model, translator->second_model,
                  std::move(sources), {options})
            : translator->kit->service.translateMultiple(
                  translator->model, std::move(sources), {options});
    output = std::move(responses.front().target.text);
  } catch (const std::exception&) {
    return false;
  }
  callback(TranslateKitOutputText{output.data(), output.size()}, user_data);
  return true;
}

// The engine splits sentences itself; Chromium asks only to stream long text,
// which then arrives as one piece.
TRANSLATE_KIT_EXPORT bool TranslateKitSplitSentences(TranslateKitInputText input,
                                                     TranslateKitLanguage,
                                                     SentenceSplitCallbackFn callback,
                                                     std::uintptr_t user_data) {
  callback(TranslateKitOutputText{input.input_text, input.input_text_size}, user_data);
  return true;
}

}  // extern "C"
