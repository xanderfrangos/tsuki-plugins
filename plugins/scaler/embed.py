"""embed.py OUTPUT.h: packs the plugin's compiled shaders into a C header.

The fork's shaders are used as they were compiled there. Only the small ones of
this plugin are compiled here, with Windows' own compiler."""
import ctypes as c, sys
from pathlib import Path

here = Path(__file__).parent
compiler = c.WinDLL("d3dcompiler_47")

class Macro(c.Structure):
    _fields_ = [("name", c.c_char_p), ("value", c.c_char_p)]

def blob(pointer):
    table = c.cast(pointer, c.POINTER(c.POINTER(c.c_void_p))).contents
    data = c.WINFUNCTYPE(c.c_void_p, c.c_void_p)(table[3])(pointer)
    size = c.WINFUNCTYPE(c.c_size_t, c.c_void_p)(table[4])(pointer)
    return c.string_at(data, size)

def build(name, profile, *defines):
    macros = (Macro * (len(defines) + 1))(*[(d.encode(), b"1") for d in defines], (None, None))
    code, errors = c.c_void_p(), c.c_void_p()
    result = compiler.D3DCompileFromFile(c.c_wchar_p(str(here / name)), macros, c.c_void_p(1), b"main", profile.encode(),
                                         1 << 15, 0, c.byref(code), c.byref(errors))
    if result < 0:
        sys.exit(f"{name}: {blob(errors).decode() if errors else hex(result & 0xffffffff)}")
    return blob(code)

shaders = {
    "vertex": build("vertex.hlsl", "vs_5_0"),
    "convert": build("convert.hlsl", "ps_5_0"),
    "convert_dither": build("convert.hlsl", "ps_5_0", "DITHER_OUTPUT"),
    "convert_deband": build("convert.hlsl", "ps_5_0", "DEBAND_INPUT"),
    "convert_deband_dither": build("convert.hlsl", "ps_5_0", "DEBAND_INPUT", "DITHER_OUTPUT"),
}
for f in sorted((here / "fork/shaders").glob("*.fxc")):
    shaders[f.stem.removeprefix("d3d11_").removesuffix("_pixel")] = f.read_bytes()

with open(sys.argv[1], "w", newline="\n") as out:
    out.write("#pragma once\n// Made by embed.py\nstruct Shader { const unsigned char *code; unsigned size; };\n")
    for name, code in shaders.items():
        assert code[:4] == b"DXBC", name
        out.write(f"static const unsigned char code_{name}[] = {{{','.join(map(str, code))}}};\n")
        out.write(f"static const Shader shader_{name} = {{code_{name}, sizeof(code_{name})}};\n")
