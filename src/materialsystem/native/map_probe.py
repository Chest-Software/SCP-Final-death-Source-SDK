# Copyright (c) 2026 Chest-Software (REKISX)
# SPDX-License-Identifier: LicenseRef-MITNC-1.0
"""Pass world triangles and names to the probe. Source loads all materials."""
from collections import Counter, defaultdict
from pathlib import Path
import struct
import re
import subprocess
import sys


def face_materials(data, directional=False):
    if struct.unpack_from("<4sI", data) != (b"VBSP", 20):
        raise ValueError("This test requires an uncompressed Source BSP v20")

    def lump(index):
        offset, size, _, compression = struct.unpack_from("<4I", data, 8 + 16 * index)
        if compression or offset + size > len(data):
            raise ValueError(f"Invalid or compressed lump {index}")
        return data[offset:offset+size]

    # dface -> texinfo -> dtexdata -> string table
    strings = lump(43)
    names = [strings[i:strings.index(0, i)].decode("ascii").lower()
             for i, in struct.iter_unpack("<I", lump(44))]
    texdata = list(struct.iter_unpack("<12xIii8x", lump(2)))
    texinfo = list(struct.iter_unpack("<16fII", lump(6)))
    lighting = lump(8)
    points = list(struct.iter_unpack("<3f", lump(3)))
    edges = list(struct.iter_unpack("<HH", lump(12)))
    refs = [i for i, in struct.iter_unpack("<i", lump(13))]
    start, count = struct.unpack_from("<ii", lump(14), 40)
    batches = defaultdict(list)
    totals = Counter()
    for face, (first, size, index, offset, u0, v0, du, dv) in enumerate(
            struct.iter_unpack("<4xiHH8xi4x4i12x", lump(7))):
        *axes, flags, texture = texinfo[index]
        name_id, w, h = texdata[texture]
        name = names[name_id]
        totals[name] += 1
        # World brush geometry only. Skip sky, translucent and nodraw surfaces.
        if not start <= face < start + count or flags & (2 | 4 | 16 | 128) or min(w, h) <= 0:
            continue
        if size < 3:
            continue
        # LDR RGBExp32, first style and the non-directional plane.
        lw, lh = (du + 1, dv + 1) if offset >= 0 else (0, 0)
        if min(lw, lh) < 0 or offset + lw*lh*4 > len(lighting):
            raise ValueError(f"Bad lightmap at face {face}")
        planes = 4 if directional and lw and lh and flags & 0x0800 else 1
        surface = bytearray(struct.pack("<IIII", 3*(size-2), lw, lh, planes))
        if lw and lh:
            end = offset+lw*lh*4*planes
            if end > len(lighting): raise ValueError(f"Truncated directional bake at face {face}")
            surface += lighting[offset:end]
        polygon = []
        for ref in refs[first:first + size]:
            x, y, z = points[edges[abs(ref)][int(ref < 0)]]
            s, t = [(x*a + y*b + z*c + d) / scale
                    for (a,b,c,d), scale in ((axes[:4], w), (axes[4:8], h))]
            lu, lv = [x*a + y*b + z*c + d - origin + 0.5
                      for (a,b,c,d), origin in ((axes[8:12], u0), (axes[12:], v0))]
            polygon.append(struct.pack("<7f", x, y, z, s, t, lu, lv))
        for i in range(2, len(polygon)):
            surface += polygon[0] + polygon[i-1] + polygon[i]
        batches[name].append(surface)
    return totals, batches


if __name__ == "__main__":
    exe, runtime, mod = map(Path, sys.argv[1:4])
    level = sys.argv[4] if len(sys.argv)>4 else "dm_lockdown"
    if level not in ("dm_lockdown","scp_site19_a1"): raise ValueError(level)
    bsp = mod.resolve() / ("maps/"+level+".bsp")
    data = bsp.read_bytes()
    cam=(-3596.,4656.,200.,0.)
    if level=="scp_site19_a1":
        offset,size=struct.unpack_from("<II",data,8)
        ents=data[offset:offset+size].decode("latin1")
        spawn=next((s for s in re.findall(r"\{([^{}]*)\}",ents)
                    if re.search(r'"classname"\s+"info_player_start"',s)),None)
        if not spawn: raise ValueError("No map spawn camera")
        fields=dict(re.findall(r'"([^"]+)"\s*"([^"]*)"',spawn))
        x,y,z=map(float,fields["origin"].split()); yaw=float(fields.get("angles","0 0 0").split()[1])
        cam=(x,y,z+64,yaw)
    outputs=[]
    for directional in ((False,True) if level=="scp_site19_a1" else (False,)):
        names,batches=face_materials(data,directional)
        stream=bytearray(struct.pack("<4f",*cam))
        for name,n in names.items():
            batch=batches[name]
            if level=="scp_site19_a1" and not batch: continue
            stream += f"{n} {len(batch)} {name}\n".encode("ascii") + b"".join(batch)
        out=Path(("site19_"+("directional" if directional else "base") if level=="scp_site19_a1" else "lockdown")+".ppm").resolve()
        print(f"{level}: camera {cam}, {len(names)} named materials, directional={directional}",flush=True)
        result=subprocess.run([exe,runtime.resolve(),mod.resolve(),bsp,out],input=stream)
        if result.returncode: sys.exit(f"Map probe exited with 0x{result.returncode & 0xffffffff:08x}")
        outputs.append(out)
    if len(outputs)==2:
        a,b=[f.read_bytes().split(b"\n",3)[3] for f in outputs]
        if len(a)!=len(b) or len(a)!=960*540*3: raise ValueError("Wrong render size")
        changed=sum(max(abs(a[i+j]-b[i+j]) for j in range(3))>3 for i in range(0,len(a),3))
        print(f"Site19 directional-vs-base GPU readback: {changed} pixels differ by >3/255")
        if changed < 200: raise SystemExit("No meaningful directional contribution at actual spawn")
