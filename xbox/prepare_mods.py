"""Link the bundled, dependency-free N64Recomp mods into the Xbox executable."""
import json
import re
import struct
import subprocess
import tempfile
import tomllib
import zipfile
from pathlib import Path


MODS = ("snowboardkids2_quickstart", "snowboardkids2_nepo_kids", "snowboardkids2_mod_template")
GAME_RAM = 8 << 20


def prepare_mods(root, gen, compiler):
    symbols = root / "snowboardkids2-recomp-syms/dump.toml"
    with symbols.open("rb") as file:
        targets = {(s["rom"], f["vram"]): f["name"] for s in tomllib.load(file)["section"]
                   for f in s["functions"]}
    header = ["#pragma once", '#include "recomp.h"', "void xbox_load_mods(uint8_t* rdram);"]
    code = ['#include "funcs.h"', '#include "xbox_mods.h"', "#include <stdio.h>", "#include <string.h>"]
    initializers = []
    wrappers = {}
    declarations = (gen / "funcs.h").read_text()
    used = 0
    for name in MODS:
        with zipfile.ZipFile(root / "mods" / (name + ".nrm")) as archive:
            manifest = json.loads(archive.read("mod.json"))
            syms = archive.read("mod_syms.bin")
            image = archive.read("mod_binary.bin")
        if syms[:8] != b"N64RSYMS" or struct.unpack_from("<I", syms, 8)[0] != 1:
            raise ValueError(f"{name}: unsupported symbol format")
        sections, deps, imports, events, replacements, exports, callbacks, provided, hooks, strings = (
            struct.unpack_from("<10I", syms, 12))
        if sections != 1 or any((deps, imports, events, exports, callbacks, provided, strings)):
            raise ValueError(f"{name}: requires additional runtime services")
        flags, offset, _, size, bss, funcs, relocs = struct.unpack_from("<7I", syms, 52)
        if flags or offset or size != len(image):
            raise ValueError(f"{name}: expected one relocatable section")
        pos = 80 + funcs * 8
        for _, kind, _, _ in struct.iter_unpack("<4I", syms[pos:pos + relocs * 16]):
            if kind not in (4, 5, 6):  # Only jump and HI/LO code relocations.
                raise ValueError(f"{name}: unsupported data relocation {kind}")
        pos += relocs * 16
        with tempfile.TemporaryDirectory(dir=gen) as tmp:
            tmp = Path(tmp)
            (tmp / "symbols").write_bytes(syms)
            (tmp / "binary").write_bytes(image)
            subprocess.run([compiler, tmp / "symbols", tmp / "binary", symbols, tmp / "mod.c"], check=True)
            generated = (tmp / "mod.c").read_text()
        # Use the game's recomp ABI and direct reference functions instead of desktop DLL imports.
        body = generated.split("// Function prototypes.", 1)[1]
        body = re.sub(r"\bmod_func_(\d+)", name + r"_\1", body)
        for ref in re.findall(r"^#define (\w+) reference_symbol_funcs", generated, re.M):
            if f"void {ref}(" not in declarations:
                raise ValueError(f"{name}: missing Xbox function {ref}")
        base = 0x80000000 + GAME_RAM + used
        body = re.sub(r"RELOC_(HI16|LO16)\(0, (0X[0-9A-F]+)\)",
                      lambda m: f"{m[1]}(0x{base:08x}u + {m[2]}u)", body)
        code.append(body)
        used = (used + size + bss + 15) & ~15
        key = name + "@" + manifest["version"]
        code.append(f'static const char {name}_key[] = "SK2MOD:{key}";')
        code.append(f"static const unsigned char {name}_image[] = {{" + ",".join(map(str, image)) + "};")
        code.append(f"bool {name}_enabled;")
        header.append(f"extern bool {name}_enabled;")
        initializers.append(f"""        if (strcmp(line, {name}_key + 7) == 0) {{
            {name}_enabled = true;
            for (unsigned i = 0; i < sizeof({name}_image); ++i)
                rdram[({base & 0x1fffffff}u + i) ^ 3] = {name}_image[i];
        }}""")
        if len(syms) - pos != (replacements + hooks) * 16:
            raise ValueError(f"{name}: invalid hook table size")
        for i, (index, section, address, at_return) in enumerate(struct.iter_unpack("<4I", syms[pos:])):
            target = targets[section, address]
            if target in wrappers or index >= funcs:
                raise ValueError(f"{name}: overlapping or invalid hook at {target}")
            function = f"{name}_{index}"
            header.append(f"void {function}(uint8_t*, recomp_context*);")
            original = f"{target}_original(rdram, ctx);"
            if i < replacements:
                lines = [f"if ({name}_enabled) {function}(rdram, ctx);", f"else {original}"]
            else:
                # Hooks edit guest memory but the caller's register values survive the callback.
                hook = (f"if ({name}_enabled) {{\n"
                        "        recomp_context saved = *ctx;\n"
                        "        saved.f_odd = saved.mips3_float_mode ? &saved.f1.u32l : &saved.f0.u32h;\n"
                        f"        {function}(rdram, &saved);\n    }}")
                lines = [original, hook] if at_return else [hook, original]
            wrappers[target] = "\n    ".join(lines)
    header.append(f"#define XBOX_MOD_RAM_SIZE {used}")
    code.append(r'''void xbox_load_mods(uint8_t* rdram) {
    FILE* file = fopen("D:\\mods.txt", "rb");
    if (!file) return;
    char line[128];
    while (fgets(line, sizeof(line), file)) {
        line[strcspn(line, "\r\n")] = 0;''')
    code.extend(initializers)
    code.append("    }\n    fclose(file);\n}")
    for path in gen.glob("funcs_*.c"):
        source = path.read_text()
        additions = []
        for target in list(wrappers):
            signature = f"RECOMP_FUNC void {target}(uint8_t* rdram, recomp_context* ctx)"
            if signature + " {" in source:
                source = source.replace(signature + " {", signature.replace(target+"(", target+"_original(") + " {", 1)
                additions.append(signature + " {\n    " + wrappers.pop(target) + "\n}")
        if additions:
            path.write_text('#include "xbox_mods.h"\n' + source + "\n" + "\n".join(additions))
    if wrappers:
        raise ValueError(f"Missing game functions: {list(wrappers)}")
    (gen / "xbox_mods.h").write_text("\n".join(header) + "\n")
    (gen / "xbox_mods.c").write_text("\n".join(code) + "\n")
