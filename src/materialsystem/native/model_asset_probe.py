# Copyright (c) 2026 Chest-Software (REKISX)
# SPDX-License-Identifier: LicenseRef-MITNC-1.0
"""Exercise the actual Site19 vehicle's bind-pose data via the public SDK asset formats.
This optional test reads a local licensed game, never modifies it or uploads its assets.
It does not run StudioRender, animate the model, or demonstrate player-controlled gameplay.
"""
from pathlib import Path
import math
import os
import struct
import subprocess
import sys
import tempfile

def take(data, offset, fmt):
    fmt = "<" + fmt
    if offset < 0 or offset + struct.calcsize(fmt) > len(data):
        raise ValueError("outside asset")
    return struct.unpack_from(fmt, data, offset)

def entries(n, limit):
    if not 0 <= n <= limit: raise ValueError(f"unreasonable asset count: {n}")
    return range(n)

def vehicle_inputs(folder, body_value=2):
    root = folder / "models"
    mdl, vvd, vtx = [(root / ("airboat." + ext)).read_bytes() for ext in ("mdl", "vvd", "dx90.vtx")]
    magic, version, tag = take(mdl, 0, "4sii")
    vm, vv, vt, n_lods = take(vvd, 0, "4siii")
    xv, = take(vtx, 0, "i")
    xt, xl, _, xb, xoff = take(vtx, 16, "5i")
    # Explicitly recognize this version; don't guess offsets for other MDL versions.
    if (magic, version, vm, vv, xv) != (b"IDST", 47, b"IDSV", 4, 7) or tag != vt or tag != xt or xl != n_lods:
        raise ValueError("incompatible material/geometry asset set")
    nv, = take(vvd, 16, "i")
    nf, fo, vo, _ = take(vvd, 48, "4i")
    logical = []
    for i in entries(nf,100000):
        lod, src, count = take(vvd, fo + 12*i, "3i")
        if not 0 <= lod < n_lods or src < 0 or count < 0 or src + count > nv: raise ValueError("invalid vertex fixup")
        logical.extend(range(src, src + count))
    if not nf: logical.extend(entries(nv,1000000))
    if len(logical) != nv: raise ValueError("incomplete LOD 0")
    nb, bo = take(mdl, 232, "2i")
    if nb != xb: raise ValueError("body part count")
    nt, to = take(mdl, 204, "2i")
    sm, nfam, skoff = take(mdl, 220, "3i")
    groups=[]
    for part in entries(nb,256):
        body = bo+part*16
        _, nm, base, mo = take(mdl,body,"4i")
        xbody=xoff+part*8
        xn, xmo = take(vtx,xbody,"2i")
        if nm!=xn or not nm: raise ValueError("body group models")
        if base <= 0: raise ValueError("invalid body-group base")
        # The live unmodified Site19 vehicle supplies body=2 (solid propeller).
        selected=(body_value//base)%nm
        model=body+mo+148*selected; xm=xbody+xmo+8*selected
        meshes, mso, mv, mvbyte=take(mdl,model+72,"4i")
        nl, lo=take(vtx,xm,"2i")
        lod=xm+lo
        nmesh, xms=take(vtx,lod,"2i")
        if meshes!=nmesh or nl!=n_lods or mvbyte%48: raise ValueError("LOD header")
        for i in entries(meshes,1024):
            mesh=model+mso+i*116
            ref,_,nverts, start=take(mdl,mesh,"4i")
            if not (0 <= ref < sm and nfam >= 1 and 0 <= start <= start+nverts <= mv): raise ValueError("mesh header")
            mat,=take(mdl,skoff+ref*2,"h")
            if not 0 <= mat < nt: raise ValueError("material index")
            tr=to+64*mat
            nameoff,=take(mdl,tr,"i")
            startname=tr+nameoff
            if not 0 <= startname < len(mdl): raise ValueError("material name")
            name=mdl[startname:mdl.index(0,startname,min(len(mdl),startname+128))].decode("ascii").lower()
            if name not in ("airboat001","airboat_blur02"): raise ValueError("unexpected material")
            xmesh=lod+xms+9*i
            ng, go=take(vtx,xmesh,"2i")
            for j in entries(ng,4096):
                g=xmesh+go+25*j
                vc,vbo,ic,ibo,ns,so=take(vtx,g,"6i")
                if not 0 < vc <= 65535: raise ValueError("vertex count")
                verts=[]
                for k in range(vc):
                    old,=take(vtx,g+vbo+9*k+4,"H")
                    if old>=nverts: raise ValueError("bad group vertex")
                    idx=mvbyte//48+start+old
                    if not 0<=idx<len(logical): raise ValueError("bad logical vertex")
                    values=take(vvd,vo+48*logical[idx]+16,"8f")
                    if not all(map(math.isfinite,values)): raise ValueError("nonfinite vertex")
                    verts.append(values)
                idxs=take(vtx,g+ibo,str(len(entries(ic,3000000)))+"H")
                tris=[]
                for k in entries(ns,65535):
                    ni, first, _, _, _, flags, _, _=take(vtx,g+so+27*k,"4ihBii")
                    if not 0<=first<=first+ni<=ic: raise ValueError("strip")
                    it=idxs[first:first+ni]
                    if any(idx>=vc for idx in it): raise ValueError("bad group index")
                    if flags==1 and ni%3==0: tris.extend(it)
                    elif flags==2:
                        for ti in range(2,len(it)):
                            a,b,c=it[ti-2:ti+1]
                            if a==b or b==c or c==a: continue
                            tris.extend((a,b,c) if ti%2==0 else (b,a,c))
                    else: raise ValueError("unknown primitive")
                if tris: groups.append(("models/airboat/"+name,verts,tris))
    if not groups: raise ValueError("no geometry")
    return groups,n_lods,nv

def main():
    probe, runtime, content, ppm = map(lambda p:Path(p).resolve(),sys.argv[1:])
    tool=runtime/"vpk.exe"
    with tempfile.TemporaryDirectory() as temp:
        temp=Path(temp); (temp/"models").mkdir()
        files=["models/airboat."+ext for ext in ("mdl","vvd","dx90.vtx")]
        subprocess.run([tool,"x",content/"hl2_misc_dir.vpk",*files],cwd=temp,check=True)
        groups,lods,logical=vehicle_inputs(temp)
    # Isometric orthographic camera in the original bind pose. Preserve the actual UVs and normals.
    def project(row):
        x,y,z=row[:3]; return (.8660254*x-.5*y,-.25*x-.4330127*y+.8660254*z,.4330127*x+.75*y+.5*z)
    xyz=[project(v) for _,vs,_ in groups for v in vs]
    lo=list(map(min,zip(*xyz)));hi=list(map(max,zip(*xyz)))
    if min(b-a for a,b in zip(lo,hi))<=0: raise ValueError("flat model")
    mid=[(a+b)*.5 for a,b in zip(lo,hi)]
    scale=1.8/max(hi[0]-lo[0],(hi[1]-lo[1])*4/3)
    stream=bytearray(struct.pack("<I",len(groups)))
    for mat,vs,indices in groups:
        key=mat.encode("ascii")
        stream.extend(struct.pack("<3I",len(vs),len(indices),len(key)));stream.extend(key)
        for v in vs:
            x,y,z=project(v)
            stream.extend(struct.pack("<8f",(x-mid[0])*scale,(y-mid[1])*scale*4/3,.85-.7*(z-lo[2])/(hi[2]-lo[2]),*v[3:]))
        stream.extend(struct.pack("<"+str(len(indices))+"H",*indices))
    tris=sum(len(ii)//3 for _,_,ii in groups)
    print(f"Site19 asset: {lods} LODs, {logical} source vertices, live body=2 LOD 0 {tris} triangles in {len(groups)} group(s)",flush=True)
    env=dict(os.environ);env["PATH"]=str(runtime)+os.pathsep+env.get("PATH","")
    subprocess.run([probe,runtime,content,"--vehicle-lod0",ppm],input=stream,env=env,check=True,timeout=70)

if __name__=="__main__": main()
