# Copyright (c) 2026 Chest-Software (REKISX)
# SPDX-License-Identifier: LicenseRef-MITNC-1.0
"""Produce a diagnostic base class for unimplemented public SDK methods.
The C++ compiler, not this script, determines vtable layout and checks overrides.
"""
import re
import sys
from pathlib import Path

header = Path(sys.argv[1])
output = []
for name in ("IMaterialSystem", "IMatRenderContext", "IMaterial", "ITexture"):
    path = header if name in ("IMaterialSystem", "IMatRenderContext") else header.with_name(name.lower() + ".h")
    source = path.read_text(encoding="utf-8", errors="replace")
    source = re.sub(r"//[^\n]*|/\*.*?\*/", "", source, flags=re.S)
    block = re.search(r"abstract_class\s+" + name + r"\b\s*(?::[^{]*)?\{(.*?)^\};", source, re.M | re.S)
    if not block:
        raise SystemExit(f"Missing SDK definition of {name}")
    body = re.sub(r"^\s*#if[^\n]*(?:_X360|DX_TO_GL_ABSTRACTION).*?^\s*#endif", "", block[1], flags=re.M | re.S)
    if "#" in body:
        raise SystemExit(f"Check conditional methods in {name}")
    methods = re.findall(r"\bvirtual\s+([^;{}]+?)\s*=\s*0\s*;", body)
    output.append(f"class Unsupported{name} : public {name} {{\npublic:")
    for decl in methods:
        signature = " ".join(decl.split())
        output.append(f"    {signature} override {{ Unsupported(__FUNCTION__); }}")
    output.append("};")
    print(f"{name}: {len(methods)} pure virtual declarations")
Path(sys.argv[2]).write_text("\n".join(output) + "\n", encoding="utf-8")
