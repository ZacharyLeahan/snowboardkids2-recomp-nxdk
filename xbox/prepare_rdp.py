"""Stage the pinned scalar RDP for a single-core, 64 MiB original Xbox."""
import argparse
from pathlib import Path
import shutil
import subprocess

from prepare import OUT

parser = argparse.ArgumentParser()
parser.add_argument("--sdk", choices=("nxdk", "xodk"), default="nxdk")
args = parser.parse_args()

PIN = "e45e68bcccfd43acf0d4676243712c58b1d4dbe2"
repo = OUT / "parallel-n64"
if not repo.exists():
    subprocess.run(["git", "clone", "--filter=blob:none", "--no-checkout",
                    "https://github.com/libretro/parallel-n64.git", repo], check=True)
subprocess.run(["git", "-C", repo, "sparse-checkout", "set", "mupen64plus-video-angrylion",
                "mupen64plus-rsp-hle"], check=True)
subprocess.run(["git", "-C", repo, "checkout", "--detach", PIN], check=True)
if args.sdk == "nxdk":
    pbgl = OUT / "pbgl"
    if not pbgl.exists():
        subprocess.run(["git", "clone", "--no-checkout", "https://github.com/fgsfdsfgs/pbgl.git", pbgl], check=True)
    subprocess.run(["git", "-C", pbgl, "checkout", "--detach", "017ab17c4530bf3e2ad446a50de9b18ea6011548"], check=True)
dest = OUT / "rdp"
shutil.copytree(repo / "mupen64plus-video-angrylion", dest, dirs_exist_ok=True)
for file, old, new in [
    ("n64video.c", '#include "n64video/vi.c"', '#include "xbox_vi.h"'),
    ("rdp_emit_turbo3d.c", "#include <encodings/crc32.h>", "#include <zlib.h>\n#define encoding_crc32 crc32"),
    ("parallel_al.h", "64u", "1u"),
    ("n64video/rdp.c", "#define AL_SCALE_MAX 4", "#define AL_SCALE_MAX 1"),
    # Zero means every scanline belongs to this worker, avoiding modulo per row.
    ("n64video/rdp.c", "state[wid].stride = num_workers;", "state[wid].stride = 0;"),
    ("rdp_emit_f3dex2.c", '#include "rdp_emit_f3dex2.h"', '#include "rdp_emit_f3dex2.h"\n#include "gpu_vertices.h"'),
    ("rdp_emit_f3dex2.c", "gsp_triangle_fifo(gsp, fifo,", "xbox_triangle_fifo(gsp, fifo,"),
    ("rdp_emit_f3dex2.c", "/* Resolve an N64 segmented", """/* Drain prior state before handing projected geometry to the NV2A. */
static void xbox_triangle_fifo(GSPState *s, RdpFifo *f, int a, int b, int c, int texture, int depth)
{
    if (gpu_direct_enabled() && f->flush) {
        if (f->used) f->flush(f);
        gpu_direct_batch = gpu_direct_target();
    }
    gsp_triangle_fifo(s, f, a, b, c, texture, depth);
    gpu_direct_batch = 0;
}

/* Resolve an N64 segmented"""),
    ("rdp_emit_bridge.c", '#include "rdp_emit_bridge.h"', '#include "rdp_emit_bridge.h"\n#include "gpu_vertices.h"'),
    ("rdp_emit_bridge.c", "    n = try_rsp_tri_write", """    if (gpu_direct_batch && v0->scr_valid && v1->scr_valid && v2->scr_valid) {
        gpu_direct_triangle(v0, v1, v2, tile, textured, z_buffered, shaded);
        return 0;
    }
    n = try_rsp_tri_write"""),
    ("rdp_emit_frontend.c", "#include \"rdp_emit_frontend.h\"", "#include \"rdp_emit_frontend.h\"\n#include \"gpu_vertices.h\""),
    ("rdp_emit_frontend.c", "            if (nc > 0)\n                total += nc;", """            if (nc > 0) {
                gpu_save_triangle(cmd + total, bv);
                total += nc;
            }"""),
    ("rdp_emit_frontend.c", "        vt->flat2d = 0;\n    }\n    if (s->viewport.f3d_tri_rev",
     "        vt->flat2d = 0;\n#ifdef XODK\n        gpu_track_vertex(base, vt->scr_x, vt->scr_y, vt->scr_z, vt->cw);\n#endif\n    }\n    if (s->viewport.f3d_tri_rev"),
    ("n64video/rdp.c", '#include "rdp/rasterizer.c"', '#include "gpu_rdp.h"\n#include "rdp/rasterizer.c"'),
    ("n64video/rdp/rasterizer.c", "    dzdy = ewdata[43];", """    dzdy = ewdata[43];
    if (gpu_triangle(wid, ewdata, (float[]){r,g,b,a,s,t,w,z},
                     (float[]){drdx,dgdx,dbdx,dadx,dsdx,dtdx,dwdx,dzdx},
                     (float[]){drde,dgde,dbde,dade,dsde,dtde,dwde,dzde}))
        return;"""),
    *[("n64video/rdp/rasterizer.c", signature + "\n{", signature + "\n{\n    if (gpu_rect(wid, args, " + str(op) + ")) return;")
      for name, op in [("rdp_fill_rect", 0x36), ("rdp_tex_rect", 0x24), ("rdp_tex_rect_flip", 0x25)]
      for signature in [f"void {name}(uint32_t wid, const uint32_t* args)"]],
    ("n64video.c", "                rdp_cmd(0, cmd_buf);", """                if (rdp_cmd_id == 0x30 || rdp_cmd_id == 0x33 || rdp_cmd_id == 0x34)
                    gpu_tmem_changed();
                rdp_cmd(0, cmd_buf);"""),
    ("n64video.c", "#include <memory.h>", "#include <string.h>"),
]:
    path = dest / file
    src = path.read_text()
    assert old in src, file
    path.write_text(src.replace(old, new))
