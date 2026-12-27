"""embed_linux.py FOLDER OUTPUT NAME...: writes OUTPUT.h and OUTPUT.cpp with the shaders
that linux/CMakeLists.txt compiled: NAME.spv for Vulkan and NAME.glsl for OpenGL."""
import sys
from pathlib import Path

folder, output, names = Path(sys.argv[1]), sys.argv[2], sys.argv[3:]
with open(output + ".h", "w", newline="\n") as out:
    out.write("#pragma once\n// Made by embed_linux.py\n#include <cstddef>\n#include <cstdint>\n"
              "struct Code { const uint32_t *spirv; size_t bytes; const char *glsl; };\n"
              f"enum Program {{ {', '.join('P_' + n for n in names)}, Programs }};\nextern const Code Codes[Programs];\n")
with open(output + ".cpp", "w", newline="\n") as out:
    out.write(f'#include "{Path(output).name}.h"\n')
    for n in names:
        code = (folder / f"{n}.spv").read_bytes()
        assert code[:4] == b"\x03\x02\x23\x07", n
        words = ",".join(str(int.from_bytes(code[i:i + 4], "little")) for i in range(0, len(code), 4))
        out.write(f"static const uint32_t spirv_{n}[] = {{{words}}};\n")
        text = (folder / f"{n}.glsl").read_bytes().replace(b"\r", b"").replace(b"_attributes : require", b"_attributes : enable") + b"\0"
        assert text.startswith(b"#version"), n
        out.write(f"static const unsigned char glsl_{n}[] = {{{','.join(map(str, text))}}};\n")
    entries = ",\n  ".join(f"{{spirv_{n}, sizeof(spirv_{n}), reinterpret_cast<const char *>(glsl_{n})}}" for n in names)
    out.write(f"const Code Codes[Programs] = {{\n  {entries}}};\n")
