"""Stage the pinned scalar RDP for a single-core, 64 MiB original Xbox."""
from pathlib import Path
import shutil
import subprocess

from prepare import OUT

PIN = "e45e68bcccfd43acf0d4676243712c58b1d4dbe2"
repo = OUT / "parallel-n64"
if not repo.exists():
    subprocess.run(["git", "clone", "--filter=blob:none", "--no-checkout",
                    "https://github.com/libretro/parallel-n64.git", repo], check=True)
subprocess.run(["git", "-C", repo, "sparse-checkout", "set", "mupen64plus-video-angrylion",
                "mupen64plus-rsp-hle"], check=True)
subprocess.run(["git", "-C", repo, "checkout", "--detach", PIN], check=True)
dest = OUT / "rdp"
shutil.copytree(repo / "mupen64plus-video-angrylion", dest, dirs_exist_ok=True)
for file, old, new in [
    ("n64video.c", '#include "n64video/vi.c"', '#include "xbox_vi.h"'),
    ("rdp_emit_turbo3d.c", "#include <encodings/crc32.h>", "#include <zlib.h>\n#define encoding_crc32 crc32"),
    ("parallel_al.h", "64u", "1u"),
    ("n64video/rdp.c", "#define AL_SCALE_MAX 4", "#define AL_SCALE_MAX 1"),
    # Zero means every scanline belongs to this worker, avoiding modulo per row.
    ("n64video/rdp.c", "state[wid].stride = num_workers;", "state[wid].stride = 0;"),
    ("n64video.c", "#include <memory.h>", "#include <string.h>"),
]:
    path = dest / file
    src = path.read_text()
    assert old in src, file
    path.write_text(src.replace(old, new))
