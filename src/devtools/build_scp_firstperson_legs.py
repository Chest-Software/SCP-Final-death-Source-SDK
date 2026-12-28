# Copyright (c) 2026 Chest-Software (REKISX)
# SPDX-License-Identifier: LicenseRef-MITNC-1.0

"""Build first-person leg or arm meshes from the installed Source player models."""
import argparse
import re
import struct
from pathlib import Path

sdk = Path(__file__).resolve().parents[2]
game = sdk.parent / 'scpfd/scp'
if not game.is_dir():
    game = sdk.parent / 'scpfd/scpfd/scp'
output = sdk / 'game/mod_hl2'

def ints(data, offset, count):
    return struct.unpack_from(f'<{count}i', data, offset)

def cstring(data, offset):
    return data[offset:data.index(b'\0', offset)].decode('ascii')

def vpk_index(path):
    data = path.read_bytes()
    magic, version, tree_size = ints(data, 0, 3)
    assert magic == 0x55aa1234 and version in (1, 2)
    cursor = 12 if version == 1 else 28
    tree_end = cursor + tree_size
    def string():
        nonlocal cursor
        value = cstring(data, cursor)
        cursor += len(value) + 1
        return value
    while extension := string():
        while folder := string():
            while name := string():
                _, preload, archive, offset, size, end = struct.unpack_from('<IHHIIH', data, cursor)
                assert end == 0xffff
                cursor += 18
                full_name = f'{folder}/{name}.{extension}'.lower()
                if full_name.startswith('models/'):
                    yield full_name, (path, data[cursor:cursor+preload], archive,
                                      offset + (tree_end if archive == 0x7fff else 0), size)
                cursor += preload

archives = {}
for filename in ('hl2_misc_dir.vpk', 'hl2_pak_dir.vpk'):
    archives.update(vpk_index(game / filename))

def asset(name):
    loose = game / name
    if loose.is_file():
        return loose.read_bytes()
    if name not in archives:
        return None
    path, preload, archive, offset, size = archives[name]
    if archive != 0x7fff:
        path = path.with_name(f'{path.stem[:-4]}_{archive:03}.vpk')
    with path.open('rb') as stream:
        stream.seek(offset)
        result = preload + stream.read(size)
    assert len(result) == len(preload) + size
    return result

def leg_vertices(mdl, vvd):
    count, bones_offset = ints(mdl, 156, 2)
    bones = [bones_offset + 216*i for i in range(count)]
    names = [cstring(mdl, bone + ints(mdl, bone, 1)[0]).lower() for bone in bones]
    parents = [ints(mdl, bone + 4, 1)[0] for bone in bones]
    thigh_names = ('valvebiped.bip01_l_thigh', 'valvebiped.bip01_r_thigh')
    pelvis_name = 'valvebiped.bip01_pelvis'
    if any(name not in names for name in (*thigh_names, pelvis_name)):
        return None
    legs = {names.index(name) for name in thigh_names}
    pelvis = names.index(pelvis_name)
    # Pose-to-bone translation along the bone's local axes gives the
    # inverse bind pose. Invert the rotation to recover the pelvis height.
    bind = struct.unpack_from('<12f', mdl, bones[pelvis] + 96)
    waist = -sum(bind[row*4+2] * bind[row*4+3] for row in range(3))
    for i, parent in enumerate(parents):
        if parent in legs:
            legs.add(i)
    return vertex_mask(vvd, legs | {pelvis}, waist - 12)

def arm_vertices(mdl, vvd):
    count, start = ints(mdl, 156, 2)
    bones = [start + 216*i for i in range(count)]
    names = [cstring(mdl, b + ints(mdl, b, 1)[0]).lower() for b in bones]
    required = [f'valvebiped.bip01_{side}_{part}' for side in ('l', 'r')
                for part in ('upperarm', 'forearm', 'hand')]
    if not all(name in names for name in required):
        return None
    # Keep the sleeves across the elbow, cutting before the shoulder seam.
    # Exclude attachment bones that can carry weapons or other props.
    arms = {i for i, name in enumerate(names) if name in required or
            name.startswith(('valvebiped.bip01_l_finger', 'valvebiped.bip01_r_finger'))}
    arms.update(i for i, name in enumerate(names) if name.startswith('valvebiped.bip01_')
                and name.endswith(('_ulna', '_wrist')))
    mask = vertex_mask(vvd, arms, float('inf'), 0.95)
    for side in ('l', 'r'):
        for parts in (('hand',), ('forearm', 'wrist', 'ulna')):
            group = {i for i in arms if names[i] in
                     {f'valvebiped.bip01_{side}_{part}' for part in parts}}
            region = vertex_mask(vvd, group, float('inf'), 0.25)
            assert any(a and b for a, b in zip(mask, region)), (side, parts)
    return mask

def vertex_mask(vvd, selected, max_height, threshold=0.5):
    count = ints(vvd, 16, 1)[0]
    fixups, table, vertices = ints(vvd, 48, 3)
    order = range(count)
    if fixups:
        order = []
        for i in range(fixups):
            _, start, size = ints(vvd, table + i*12, 3)
            order.extend(range(start, start+size))
        assert len(order) == count

    result = []
    for vertex in order:
        pos = vertices + vertex*48
        weights = struct.unpack_from('<3f', vvd, pos)
        indices = vvd[pos+12:pos+15]
        number = vvd[pos+15]
        height = struct.unpack_from('<f', vvd, pos+24)[0]
        weight = sum(weights[i] for i in range(number) if indices[i] in selected)
        result.append(weight >= threshold and height <= max_height)
    return result

def trim_meshes(mdl, original, visible):
    vtx = bytearray(original)
    body_count, body_start = ints(vtx, 28, 2)
    mdl_count, mdl_start = ints(mdl, 232, 2)
    assert body_count == mdl_count and ints(vtx, 0, 1)[0] == 7
    kept = removed = 0
    for i in range(body_count):
        body = body_start + i*8
        mdl_body = mdl_start + i*16
        models, model_offset = ints(vtx, body, 2)
        mdl_models, _, mdl_offset = ints(mdl, mdl_body+4, 3)
        assert models == mdl_models
        for j in range(models):
            model = body + model_offset + j*8
            mdl_model = mdl_body + mdl_offset + j*148
            lods, lod_offset = ints(vtx, model, 2)
            mdl_meshes, mdl_mesh_offset, _, mdl_vertex, _ = ints(mdl, mdl_model+72, 5)
            assert mdl_vertex % 48 == 0
            for k in range(lods):
                lod = model + lod_offset + k*12
                meshes, mesh_offset = ints(vtx, lod, 2)
                assert meshes == mdl_meshes
                for m in range(meshes):
                    mesh = lod + mesh_offset + m*9
                    mdl_mesh = mdl_model + mdl_mesh_offset + m*116
                    vertex_count, first_vertex = ints(mdl, mdl_mesh+8, 2)
                    first_vertex += mdl_vertex // 48
                    groups, group_offset = ints(vtx, mesh, 2)
                    for n in range(groups):
                        group = mesh + group_offset + n*25
                        nv, vo, ni, io, ns, so = ints(vtx, group, 6)
                        mask = []
                        for index in range(nv):
                            vertex = struct.unpack_from('<H', vtx, group+vo+index*9+4)[0]
                            assert vertex < vertex_count
                            mask.append(visible[first_vertex+vertex])
                        for s in range(ns):
                            strip = group + so + s*27
                            size, offset = ints(vtx, strip, 2)
                            assert vtx[strip+18] == 1 and size % 3 == 0 and offset+size <= ni
                            for idx in range(offset, offset+size, 3):
                                location = group+io+idx*2
                                triangle = struct.unpack_from('<3H', vtx, location)
                                if all(mask[index] for index in triangle):
                                    kept += 1
                                else:
                                    struct.pack_into('<3H', vtx, location, *([triangle[0]]*3))
                                    removed += 1
    assert kept and removed
    return vtx, kept

def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('--arms', action='store_true', help='Generate weapon arms instead of legs')
    arms = parser.parse_args().arms
    folder = 'scp_arms' if arms else 'scp_legs'
    server = (sdk/'src/game/server/hl2mp/hl2mp_player.cpp').read_text(encoding='latin1')
    whitelist = server.split('const char *g_ppszRandomCitizenModels[]', 1)[1].split('#define MAX_COMBINE_MODELS', 1)[0]
    models = set(re.findall(r'"(models/[^"]+\.mdl)"', whitelist))
    catalog = (game/'scripts/scp_playermodels.txt').read_text(encoding='utf-8-sig')
    models.update(re.findall(r'"model"\s+"(models/[^"]+\.mdl)"', catalog))
    models.update(('models/player.mdl', 'models/scp/infected/class_d_art.mdl'))
    if arms:
        models.add('models/nostras/isd/female_isd.mdl')
    count = 0
    for model in sorted(models):
        stem = model[:-4]
        mdl, vvd, dx90 = (asset(stem+ext) for ext in ('.mdl', '.vvd', '.dx90.vtx'))
        if not all((mdl, vvd, dx90)):
            continue
        assert mdl[:4] == b'IDST' and vvd[:4] == b'IDSV'
        assert ints(mdl, 8, 1) == ints(vvd, 8, 1) == ints(dx90, 16, 1)
        visible = arm_vertices(mdl, vvd) if arms else leg_vertices(mdl, vvd)
        if visible is None:
            continue
        try:
            dx90_trim, kept = trim_meshes(mdl, dx90, visible)
            variants = {'.dx90.vtx': dx90_trim}
            for ext in ('.dx80.vtx', '.sw.vtx'):
                original = asset(stem+ext)
                if original:
                    variants[ext], _ = trim_meshes(mdl, original, visible)
        except (AssertionError, IndexError, struct.error) as error:
            print(f'Skipped unsupported mesh layout: {model} ({error})')
            continue
        for root in (output, game):
            target = root/'models'/folder/stem.removeprefix('models/')
            target.parent.mkdir(parents=True, exist_ok=True)
            for extension, data in {'.mdl': mdl, '.vvd': vvd, **variants}.items():
                target.with_suffix(extension).write_bytes(data)
        count += 1
        print(model, kept, folder, 'triangles')
    assert count
    print(f'{count} first-person models generated')

if __name__ == '__main__':
    main()


