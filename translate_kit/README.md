# translate_kit

`alerse_translate_kit` is the library Chromium's on-device translation service
loads in place of Google's `libtranslatekit`. It runs Mozilla's Bergamot engine on
Firefox Translations models. Why: [ADR-0003](../docs/adr/0003-on-device-translation.md).

## Build on Windows

`python build_windows.py <WORK_DIR> <OUT_DLL>` does all of the steps below; the
Windows build (alerse-win `build.py`) runs it and puts the library next to
`chrome.dll`. By hand, you need Visual Studio Build Tools 18 (its CMake), Ninja and
Python.

1. Get Bergamot at the tested commit, with only the submodules it needs:

   ```sh
   git clone --filter=blob:none --sparse https://github.com/mozilla/translations.git moz
   git -C moz checkout 69c16b73f5e907466799d79e14b8df2241479c41
   git -C moz sparse-checkout set inference
   git -C moz submodule update --init --depth 1 -- inference/3rd_party/ssplit-cpp \
     inference/marian-fork/src/3rd_party/sentencepiece inference/marian-fork/src/3rd_party/intgemm \
     inference/marian-fork/src/3rd_party/ruy inference/marian-fork/src/3rd_party/simd_utils
   ```

2. Build PCRE2 10.39, the sentence splitter's dependency, as a static library
   with `-DPCRE2_STATIC_RUNTIME=ON`, and install it to `<PCRE2_DIR>`.

3. From a `vcvars64.bat` shell, with `CL=/DPCRE2_STATIC` set:

   ```bat
   cmake -S translate_kit -B out -G Ninja -DCMAKE_BUILD_TYPE=Release ^
     -DCMAKE_POLICY_VERSION_MINIMUM=3.5 -DBERGAMOT_DIR=moz/inference -DBUILD_ARCH=x86-64-v2 ^
     -DSSPLIT_USE_INTERNAL_PCRE2=OFF -DPCRE2_LIBRARIES=<PCRE2_DIR>/lib/pcre2-8-static.lib ^
     -DPCRE2_INCLUDE_DIRS=<PCRE2_DIR>/include
   ninja -C out alerse_translate_kit
   ```

   Success is `out/alerse_translate_kit.dll`.

## Build on macOS (arm64)

`python3 build_macos.py <WORK_DIR> <OUT_DYLIB>` fetches the same Bergamot commit
and PCRE2, fixes two lines of Bergamot's vendored code that today's Apple clang
rejects, and builds `alerse_translate_kit.dylib` for macOS 12 and later. It needs
the Xcode command line tools and Homebrew's `cmake` and `ninja`. On macOS the
library uses Marian's full sources on Apple Accelerate and ruy, not the minimal
ones Windows uses. The macOS build (alerse-mac `build.py`) runs it and puts the
library into `third_party/alerse_translate_kit/`, from which `chrome/BUILD.gn`
bundles it into the framework's `Libraries` folder.

## Check a library outside the browser

`harness.py` loads the library the way Chromium's translation service does and
translates one text with one pack:

```sh
python3 harness.py out/alerse_translate_kit.dylib packs/en_ru en ru en ru "Good morning"
```

Success is a line `OUT: Доброе утро`.

## Language packs

Alerse downloads a pack the first time a translation needs it, from the
[alerse-translate-models](https://github.com/VizzleTF/alerse-translate-models)
release that `alerse_translate_packs.h` names, and keeps it in
`<user data>\AlerseTranslate\<pair>`. A pack is a folder per Chromium language pair (`en_ru`, `el_en`) with one
subfolder per direction, named `<source>_<target>`. Each direction holds
`model.bin`, `lex.bin` and `vocab.spm` (or `srcvocab.spm` and `trgvocab.spm`):
Mozilla's `model.*.intgemm.alphas.bin`, `lex.50.50.*.s2t.bin` and `vocab.*.spm`,
unpacked from zstd. Mozilla lists them in the Remote Settings collection
`translations-models-v2`.

## Try it with your own packs

A build with the library next to `chrome.dll` needs no flags. To try another
library or local packs:

```bat
chrome.exe --translate-kit-binary-path=C:\path\alerse_translate_kit.dll ^
  --translate-kit-packages=en,ru,C:\packs\en_ru,el,en,C:\packs\el_en
```

Then use Translate in the address bar or the context menu, or call
`Translator.create()` from a page.
