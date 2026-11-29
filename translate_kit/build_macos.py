#!/usr/bin/env python3
"""Usage: python3 build_macos.py WORK_DIR OUT_DYLIB

Builds alerse_translate_kit.dylib for macOS arm64 into OUT_DYLIB: fetches
Bergamot (mozilla/translations at BERGAMOT_COMMIT) and PCRE2 into WORK_DIR, then
runs CMake and Ninja. Needs git, the Xcode command line tools, CMake, Ninja
(Homebrew) and network access.
"""

import hashlib
import shutil
import sys
import tarfile
import urllib.request
from pathlib import Path

from build_windows import HERE, PCRE2_SHA256, PCRE2_URL, fetch_bergamot, run

# Chromium 157's oldest macOS
DEPLOYMENT_TARGET = '12.0'

# Bergamot's vendored code that today's Apple clang rejects. The SentencePiece
# trainer is linked but never runs; zutil.h took macOS for classic Mac OS until
# zlib 1.2.12 dropped the TARGET_OS_MAC test.
SOURCE_FIXES = [
    ('marian-fork/src/3rd_party/sentencepiece/src/trainer_interface.cc',
     'constexpr unicode_script::ScriptType kAnyType =',
     'const unicode_script::ScriptType kAnyType ='),
    ('marian-fork/src/3rd_party/zlib/zutil.h',
     '#if defined(MACOS) || defined(TARGET_OS_MAC)',
     '#if defined(MACOS)'),
]


def fix_sources(inference):
    for name, old, new in SOURCE_FIXES:
        path = inference / name
        text = path.read_text(encoding='utf-8')
        if old in text:
            path.write_text(text.replace(old, new), encoding='utf-8')
        elif new not in text:
            sys.exit(f'{name}: the line to fix is gone; check SOURCE_FIXES')


def build_pcre2(work):
    prefix = work / 'pcre2inst'
    if (prefix / 'lib' / 'libpcre2-8.a').exists():
        return prefix
    data = urllib.request.urlopen(PCRE2_URL).read()
    if hashlib.sha256(data).hexdigest() != PCRE2_SHA256:
        sys.exit('pcre2-10.39.tar.gz: unexpected SHA-256')
    tarball = work / 'pcre2.tar.gz'
    tarball.write_bytes(data)
    with tarfile.open(tarball) as tar:
        tar.extractall(work, filter='data')
    run(['cmake', '-S', work / 'pcre2-10.39', '-B', work / 'pcre2b', '-G', 'Ninja',
         '-DCMAKE_POLICY_VERSION_MINIMUM=3.5', '-DBUILD_SHARED_LIBS=OFF',
         '-DCMAKE_BUILD_TYPE=Release', '-DPCRE2_SUPPORT_JIT=ON',
         '-DPCRE2_BUILD_PCRE2GREP=OFF', '-DPCRE2_BUILD_TESTS=OFF',
         '-DCMAKE_POSITION_INDEPENDENT_CODE=ON',
         f'-DCMAKE_OSX_DEPLOYMENT_TARGET={DEPLOYMENT_TARGET}',
         f'-DCMAKE_INSTALL_PREFIX={prefix}'])
    run(['ninja', '-C', work / 'pcre2b', 'install'])
    return prefix


def main():
    work = Path(sys.argv[1]).resolve()
    out_dylib = Path(sys.argv[2]).resolve()
    work.mkdir(parents=True, exist_ok=True)
    inference = fetch_bergamot(work)
    fix_sources(inference)
    pcre2 = build_pcre2(work)
    build = work / 'kitout'
    run(['cmake', '-S', HERE, '-B', build, '-G', 'Ninja', '-DCMAKE_BUILD_TYPE=Release',
         '-DCMAKE_POLICY_VERSION_MINIMUM=3.5', f'-DBERGAMOT_DIR={inference}',
         '-DBUILD_ARCH=armv8-a', f'-DCMAKE_OSX_DEPLOYMENT_TARGET={DEPLOYMENT_TARGET}',
         '-DSSPLIT_USE_INTERNAL_PCRE2=OFF',
         f'-DPCRE2_LIBRARIES={pcre2 / "lib" / "libpcre2-8.a"}',
         f'-DPCRE2_INCLUDE_DIRS={pcre2 / "include"}'])
    run(['ninja', '-C', build, 'alerse_translate_kit'])
    out_dylib.parent.mkdir(parents=True, exist_ok=True)
    shutil.copyfile(build / 'alerse_translate_kit.dylib', out_dylib)
    print('built', out_dylib)


if __name__ == '__main__':
    main()
