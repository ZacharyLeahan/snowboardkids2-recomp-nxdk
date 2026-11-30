from pathlib import Path
import argparse
import hashlib
import re
import shutil
import subprocess

ROOT = Path(__file__).resolve().parents[1]
OUT = ROOT / "build-xbox"
SOURCE = ROOT / "lib/N64ModernRuntime/N64Recomp/include/recomp.h"


def prepare(rom, recompiler, mod_compiler=None):
    if hashlib.sha1(rom.read_bytes()).hexdigest() != "5ce896fd64276948bc2b8cccd8cd51c25a9f32aa":
        raise ValueError("Snowboard Kids 2 USA big-endian ROM required")
    OUT.mkdir(exist_ok=True)
    bin_dir = OUT / "bin"
    bin_dir.mkdir(exist_ok=True)
    staged = bin_dir / "snowboardkids2.z64"
    if rom.resolve() != staged.resolve():
        shutil.copyfile(rom, staged)
    gen = OUT / "generated"
    gen.mkdir(exist_ok=True)
    config = (ROOT / "us.toml").read_text()
    config = config.replace('"snowboardkids2.z64"', f'"{rom.resolve().as_posix()}"')
    config = config.replace('"snowboardkids2-recomp-syms/', '"../snowboardkids2-recomp-syms/')
    config = config.replace('"RecompiledFuncs"', '"generated"')
    # On Xbox the mixer runs directly on the game audio thread.
    config = config.replace("ignored = [", 'ignored = [\n    "submitAudioTask",')
    cfg = OUT / "xbox.toml"
    cfg.write_text(config)
    subprocess.run([recompiler.resolve(), cfg], check=True, cwd=ROOT)
    # Preserve first-match semantics for aliases at the same guest address.
    tables = gen / "recomp_overlays.inl"
    lines = tables.read_text().splitlines(keepends=True)
    for start, line in enumerate(lines):
        if line.startswith("static FuncEntry "):
            end = lines.index("};\n", start + 1)
            lines[start+1:end] = sorted(lines[start+1:end], key=lambda row:
                int(re.search(r"\.offset = (0x[\da-fA-F]+)", row)[1], 16))
    tables.write_text("".join(lines))
    header = SOURCE.read_text()
    start = header.index("#elif defined(_MSC_VER)", header.index("// Implementation of 64-bit"))
    end = header.index("#endif", start)
    header = header[:start] + '#else\n#include "multiply.h"\n' + header[end:]
    # COFF weak externals cannot implement ELF-style function interposition.
    header = header.replace("extern inline __attribute__((weak,noinline))", "__attribute__((noinline))")
    (gen / "recomp.h").write_text(header)
    declared = set(re.findall(r"^void (\w+)\(", (gen / "funcs.h").read_text(), re.M))
    defined = set()
    called = set()
    for f in gen.glob("funcs_*.c"):
        called.update(re.findall(r"\b(\w+_recomp)\(rdram, ctx\)", f.read_text()))
        defined.update(re.findall(r"^RECOMP_FUNC void (\w+)\(", f.read_text(), re.M))
    with (gen / "funcs.h").open("a") as prototypes:
        prototypes.write("void submitAudioTask(uint8_t*, recomp_context*);\n")
        for name in sorted(called - declared):
            prototypes.write(f"void {name}(uint8_t*, recomp_context*);\n")
    declared.update(called)
    implemented = set(re.findall(r"^HLE\((\w+)\)", (ROOT / "xbox/runtime.c").read_text(), re.M))
    missing = sorted(declared - defined - {f"{name}_recomp" for name in implemented})
    (gen / "missing.c").write_text('#include "funcs.h"\nextern void unavailable(const char*);\n' +
        ''.join(f'void {name}(uint8_t* ram, recomp_context* ctx) {{ unavailable("{name}"); }}\n' for name in missing))

    if mod_compiler:
        from prepare_mods import prepare_mods
        prepare_mods(ROOT, gen, mod_compiler.resolve())
    else:
        for filename in ("xbox_mods.c", "xbox_mods.h"):
            (gen / filename).unlink(missing_ok=True)


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("rom", type=Path)
    parser.add_argument("recompiler", type=Path)
    parser.add_argument("--mod-recompiler", type=Path, help="OfflineModRecomp executable for bundled mod support")
    args = parser.parse_args()
    prepare(args.rom, args.recompiler, args.mod_recompiler)
