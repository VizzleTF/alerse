#!/usr/bin/env python3
"""Usage: python build_windows.py WORK_DIR OUT_DLL

Builds alerse_translate_kit.dll for Windows x64 into OUT_DLL: fetches Bergamot
(mozilla/translations at BERGAMOT_COMMIT) and PCRE2 into WORK_DIR, then runs CMake
and Ninja inside the Visual Studio environment that vswhere finds. Needs git,
Visual Studio with the C++ tools (its CMake and Ninja) and network access.
"""

import hashlib
import os
import shutil
import subprocess
import sys
import tarfile
import urllib.request
from pathlib import Path

HERE = Path(__file__).resolve().parent
BERGAMOT_COMMIT = '69c16b73f5e907466799d79e14b8df2241479c41'
SUBMODULES = [
    'inference/3rd_party/ssplit-cpp',
    'inference/marian-fork/src/3rd_party/sentencepiece',
    'inference/marian-fork/src/3rd_party/intgemm',
    'inference/marian-fork/src/3rd_party/ruy',
    'inference/marian-fork/src/3rd_party/simd_utils',
]
PCRE2_URL = 'https://github.com/PhilipHazel/pcre2/releases/download/pcre2-10.39/pcre2-10.39.tar.gz'
PCRE2_SHA256 = '0781bd2536ef5279b1943471fdcdbd9961a2845e1d2c9ad849b9bd98ba1a9bd4'


def run(cmd, cwd=None):
    print('+', cmd if isinstance(cmd, str) else ' '.join(map(str, cmd)), flush=True)
    subprocess.run(cmd, cwd=cwd, check=True, shell=isinstance(cmd, str))


def vcvars():
    vswhere = Path(os.environ.get('ProgramFiles(x86)', r'C:\Program Files (x86)')) / \
        'Microsoft Visual Studio' / 'Installer' / 'vswhere.exe'
    install = subprocess.run(
        [str(vswhere), '-latest', '-products', '*', '-requires',
         'Microsoft.VisualStudio.Component.VC.Tools.x86.x64', '-property', 'installationPath'],
        check=True, capture_output=True, text=True).stdout.strip()
    return Path(install) / 'VC' / 'Auxiliary' / 'Build' / 'vcvars64.bat'


def in_vs(command):
    # cmd.exe keeps the vcvars environment for the commands after it
    return f'call "{vcvars()}" >nul && set CL=/DPCRE2_STATIC && {command}'


def fetch_bergamot(work):
    moz = work / 'moz'
    if not (moz / '.git').exists():
        run(['git', 'clone', '--filter=blob:none', '--no-checkout',
             'https://github.com/mozilla/translations.git', str(moz)])
        run(['git', 'sparse-checkout', 'set', 'inference'], cwd=moz)
    run(['git', 'checkout', '-q', BERGAMOT_COMMIT], cwd=moz)
    run(['git', 'submodule', 'update', '--init', '--depth', '1', '--', *SUBMODULES], cwd=moz)
    return moz / 'inference'


def build_pcre2(work):
    prefix = work / 'pcre2inst'
    if (prefix / 'lib' / 'pcre2-8-static.lib').exists():
        return prefix
    data = urllib.request.urlopen(PCRE2_URL).read()
    if hashlib.sha256(data).hexdigest() != PCRE2_SHA256:
        sys.exit('pcre2-10.39.tar.gz: unexpected SHA-256')
    tarball = work / 'pcre2.tar.gz'
    tarball.write_bytes(data)
    with tarfile.open(tarball) as tar:
        tar.extractall(work, filter='data')
    run(in_vs(f'cmake -S "{work / "pcre2-10.39"}" -B "{work / "pcre2b"}" -G Ninja '
              f'-DCMAKE_POLICY_VERSION_MINIMUM=3.5 -DBUILD_SHARED_LIBS=OFF -DCMAKE_BUILD_TYPE=Release '
              f'-DPCRE2_SUPPORT_JIT=ON -DPCRE2_STATIC_RUNTIME=ON -DPCRE2_BUILD_PCRE2GREP=OFF '
              f'-DPCRE2_BUILD_TESTS=OFF -DCMAKE_INSTALL_PREFIX="{prefix.as_posix()}" '
              f'&& ninja -C "{work / "pcre2b"}" install'))
    return prefix


def main():
    work = Path(sys.argv[1]).resolve()
    out_dll = Path(sys.argv[2]).resolve()
    work.mkdir(parents=True, exist_ok=True)
    inference = fetch_bergamot(work)
    pcre2 = build_pcre2(work)
    build = work / 'kitout'
    run(in_vs(f'cmake -S "{HERE}" -B "{build}" -G Ninja -DCMAKE_BUILD_TYPE=Release '
              f'-DCMAKE_POLICY_VERSION_MINIMUM=3.5 -DBERGAMOT_DIR="{inference.as_posix()}" '
              f'-DBUILD_ARCH=x86-64-v2 -DSSPLIT_USE_INTERNAL_PCRE2=OFF '
              f'-DPCRE2_LIBRARIES="{(pcre2 / "lib" / "pcre2-8-static.lib").as_posix()}" '
              f'-DPCRE2_INCLUDE_DIRS="{(pcre2 / "include").as_posix()}" '
              f'&& ninja -C "{build}" alerse_translate_kit'))
    out_dll.parent.mkdir(parents=True, exist_ok=True)
    shutil.copyfile(build / 'alerse_translate_kit.dll', out_dll)
    print('built', out_dll)


if __name__ == '__main__':
    main()
