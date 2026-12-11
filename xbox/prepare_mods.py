"""Link the bundled N64Recomp mods into the Xbox executable."""
import io
import json
import re
import struct
import subprocess
import tempfile
import tomllib
import zipfile
from pathlib import Path


MODS = ("snowboardkids2_quickstart", "snowboardkids2_nepo_kids", "snowboardkids2_mod_template",
        "snowboardkids2_randomizer", "snowboardkids2_time_trial", "snowboardkids2_spectator")
GAME_RAM = 8 << 20


def prepare_mods(root, gen, compiler):
    symbols = root / "snowboardkids2-recomp-syms/dump.toml"
    with symbols.open("rb") as file:
        targets = {(s["rom"], f["vram"]): f["name"] for s in tomllib.load(file)["section"]
                   for f in s["functions"]}
    header = ["#pragma once", '#include "recomp.h"', "void xbox_load_mods(uint8_t* rdram);",
              "recomp_func_t* xbox_mod_function(uint32_t address);",
              "void xbox_randomizer_save(uint8_t* rdram, recomp_context* ctx);"]
    code = ['#include "funcs.h"', '#include "xbox_mods.h"', "#include <stdio.h>", "#include <string.h>"]
    header.append("#define XBOX_SPECTATOR_MOD 1")
    header.extend(["void xbox_spectator_look(uint8_t*, recomp_context*);",
                   "void xbox_spectator_sprint(uint8_t*, recomp_context*);",
                   "void xbox_spectator_triggers(uint8_t*, recomp_context*);"])
    initializers = []
    payloads = []
    wrappers = {}
    dispatch = []
    declarations = (gen / "funcs.h").read_text()
    used = 0
    for name in MODS:
        package = root / "mods" / (name + ".nrm")
        if name == "snowboardkids2_spectator":
            with zipfile.ZipFile(root / "mods/spectator" / (name + ".zip")) as bundle:
                package = io.BytesIO(bundle.read(name + ".nrm"))
        with zipfile.ZipFile(package) as archive:
            manifest = json.loads(archive.read("mod.json"))
            syms = archive.read("mod_syms.bin")
            image = archive.read("mod_binary.bin")
        if syms[:8] != b"N64RSYMS" or struct.unpack_from("<I", syms, 8)[0] != 1:
            raise ValueError(f"{name}: unsupported symbol format")
        sections, deps, imports, events, replacements, exports, callbacks, provided, hooks, strings = (
            struct.unpack_from("<10I", syms, 12))
        if sections != 1 or any((events, exports, callbacks, provided)):
            raise ValueError(f"{name}: requires additional runtime services")
        pool = syms[52:52 + strings]
        section = 52 + strings
        flags, offset, _, size, bss, funcs, relocs = struct.unpack_from("<7I", syms, section)
        if flags or offset or size != len(image):
            raise ValueError(f"{name}: expected one relocatable section")
        pos = section + 28
        functions = list(struct.iter_unpack("<2I", syms[pos:pos + funcs * 8]))
        pos += funcs * 8
        for _, kind, _, _ in struct.iter_unpack("<4I", syms[pos:pos + relocs * 16]):
            if kind not in (4, 5, 6):  # Only jump and HI/LO code relocations.
                raise ValueError(f"{name}: unsupported data relocation {kind}")
        pos += relocs * 16
        dependencies = []
        for _, start, length in struct.iter_unpack("<3I", syms[pos:pos + deps * 12]):
            dependencies.append(pool[start:start + length])
        pos += deps * 12
        for start, length, dep in struct.iter_unpack("<3I", syms[pos:pos + imports * 12]):
            symbol = pool[start:start + length]
            host = dependencies[dep]
            services = {b"*": (b"recomp_get_target_aspect_ratio", b"recomp_change_save_file", b"recomp_get_camera_inputs"),
                        b".": (b"spectator_sprint_held", b"spectator_triggers")}
            if symbol not in services.get(host, ()):
                raise ValueError(f"{name}: unsupported import {symbol!r}")
        pos += imports * 12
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
                if f"void {ref}_recomp(" not in declarations:
                    raise ValueError(f"{name}: missing Xbox function {ref}")
                body = re.sub(r"\b" + ref + r"(?=\()", ref + "_recomp", body)
        body = body.replace("recomp_get_target_aspect_ratio(rdram, ctx);", "ctx->f0.fl = ctx->f12.fl;")
        body = body.replace("recomp_change_save_file(rdram, ctx);", "xbox_randomizer_save(rdram, ctx);")
        for imported, local in [("recomp_get_camera_inputs", "xbox_spectator_look"),
                                ("spectator_sprint_held", "xbox_spectator_sprint"),
                                ("spectator_triggers", "xbox_spectator_triggers")]:
            body = body.replace(imported + "(rdram, ctx);", local + "(rdram, ctx);")
        base = 0x80000000 + GAME_RAM + used
        for index, (offset, _) in enumerate(functions):
            dispatch.append(f"    case 0x{base + offset:08x}u: return {name}_enabled ? {name}_{index} : NULL;")
        body = re.sub(r"RELOC_(HI16|LO16)\(0, (0X[0-9A-F]+)\)",
                      lambda m: f"{m[1]}(0x{base:08x}u + {m[2]}u)", body)
        code.append(body)
        used = (used + size + bss + 15) & ~15
        key = name + "@" + manifest["version"]
        code.append(f'static const char {name}_key[] = "SK2MOD:{key}";')
        code.append(f"static const unsigned char {name}_image[] = {{" + ",".join(map(str, image)) + "};")
        code.append(f"bool {name}_enabled;")
        header.append(f"extern bool {name}_enabled;")
        payloads.append(f"    for (unsigned i = 0; i < sizeof({name}_image); ++i) "
                        f"rdram[({base & 0x1fffffff}u + i) ^ 3] = {name}_image[i];")
        initializers.append(f"        if (strcmp(line, {name}_key + 7) == 0) {name}_enabled = true;")
        if len(syms) - pos != (replacements + hooks) * 16:
            raise ValueError(f"{name}: invalid hook table size")
        for i, (index, section, address, at_return) in enumerate(struct.iter_unpack("<4I", syms[pos:])):
            target = targets[section, address]
            if index >= funcs:
                raise ValueError(f"{name}: invalid hook at {target}")
            function = f"{name}_{index}"
            header.append(f"void {function}(uint8_t*, recomp_context*);")
            original = f"{target}_original(rdram, ctx);"
            previous = wrappers.get(target, original)
            if i < replacements:
                lines = [f"if ({name}_enabled) {{ {function}(rdram, ctx); return; }}", previous]
            else:
                # Hooks edit guest memory but the caller's register values survive the callback.
                hook = (f"if ({name}_enabled) {{\n"
                        "        recomp_context saved = *ctx;\n"
                        "        saved.f_odd = saved.mips3_float_mode ? &saved.f1.u32l : &saved.f0.u32h;\n"
                        f"        {function}(rdram, &saved);\n    }}")
                lines = [previous, hook] if at_return else [hook, previous]
            wrappers[target] = "\n    ".join(lines)
    header.append(f"#define XBOX_MOD_RAM_SIZE {used}")
    code.extend(["recomp_func_t* xbox_mod_function(uint32_t address) {", "    switch (address) {",
                 *dispatch, "    default: return NULL;", "    }", "}"])
    code.append("void xbox_load_mods(uint8_t* rdram) {")
    code.extend(payloads)
    code.append(r'''    FILE* file = fopen("D:\\mods.txt", "rb");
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
