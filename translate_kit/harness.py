#!/usr/bin/env python3
"""Usage: python3 harness.py LIBRARY PACK_DIR LANG1 LANG2 SOURCE TARGET TEXT

Drives alerse_translate_kit the way Chromium's translation service does, outside
the browser: one language pack (PACK_DIR holds LANG1_LANG2-style direction
folders), one translator from SOURCE to TARGET, one TEXT. Prints OUT: <text>.
"""
import ctypes as C
import os
import sys

lib_path, pack, lang1, lang2, src, tgt, text = sys.argv[1:8]
WINDOWS = os.name == 'nt'
# Chromium's virtual path of the first package: "X:\0" on Windows, "/0" elsewhere
ROOT = 'X:\\0' if WINDOWS else '/0'

lib = C.CDLL(lib_path)
U = C.c_size_t
FileExists = C.CFUNCTYPE(C.c_bool, C.c_char_p, C.c_size_t, C.POINTER(C.c_bool), U)
Open = C.CFUNCTYPE(U, C.c_char_p, C.c_size_t, U)
Delete = C.CFUNCTYPE(None, U, U)
Data = C.CFUNCTYPE(C.c_void_p, U, U)
Length = C.CFUNCTYPE(C.c_uint64, U, U)
buffers = {}


def real(p, n):
    path = p[:n].decode()
    assert path.startswith(ROOT), path
    return os.path.join(pack, path[len(ROOT):].replace('\\', '/').lstrip('/'))


@FileExists
def file_exists(p, n, is_dir, user):
    r = real(p, n)
    is_dir[0] = os.path.isdir(r)
    return os.path.exists(r)


@Open
def open_file(p, n, user):
    r = real(p, n)
    if not os.path.isfile(r):
        print('missing', r)
        return 0
    with open(r, 'rb') as f:
        data = f.read()
    b = C.create_string_buffer(data, len(data))
    buffers[C.addressof(b)] = b
    return C.addressof(b)


@Delete
def delete(k, user):
    buffers.pop(k, None)


@Data
def data(k, user):
    return k


@Length
def length(k, user):
    return len(buffers[k])


class Str(C.Structure):
    _fields_ = [('p', C.c_char_p), ('n', C.c_size_t)]


class Out(C.Structure):
    _fields_ = [('p', C.c_void_p), ('n', C.c_size_t)]


lib.InitializeStorageBackend(file_exists, open_file, delete, data, length, U(0))
lib.CreateTranslateKit.restype = U
lib.TranslateKitSetLanguagePackages.restype = C.c_bool
lib.TranslateKitCreateTranslator.restype = U
lib.TranslatorTranslate.restype = C.c_bool
kit = lib.CreateTranslateKit()


def field(number, value):
    return bytes([number << 3 | 2, len(value)]) + value


config = field(1, field(1, lang1.encode()) + field(2, lang2.encode()) +
               field(3, ROOT.encode()))
print('packages', lib.TranslateKitSetLanguagePackages(U(kit), Str(config, len(config))))
translator = lib.TranslateKitCreateTranslator(
    U(kit), Str(src.encode(), len(src)), Str(tgt.encode(), len(tgt)))
print('translator', translator)
# Win64 passes a 16-byte struct by reference; arm64 and x64 SysV in registers
if WINDOWS:
    Callback = C.CFUNCTYPE(None, C.POINTER(Out), U)
    def output(o):
        return C.string_at(o[0].p, o[0].n)
else:
    Callback = C.CFUNCTYPE(None, Out, U)
    def output(o):
        return C.string_at(o.p, o.n)


@Callback
def done(o, user):
    print('OUT:', output(o).decode())


encoded = text.encode()
if translator:
    print('translate', lib.TranslatorTranslate(
        U(translator), Str(encoded, len(encoded)), done, U(0)))
