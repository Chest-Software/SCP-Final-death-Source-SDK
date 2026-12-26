# Copyright (c) 2026 Chest-Software (REKISX)
# SPDX-License-Identifier: LicenseRef-MITNC-1.0
"""Generate sealed room layouts from Alien Swarm .roomtemplate metadata and VMFs.

Usage: python tilegen.py --templates <theme> --output <map.vmf> --rooms 12 --seed 42
Add --compile --game <mod> --bin <tools> to run the SDK 2013 map compilers.
"""
import argparse
from dataclasses import dataclass
import math
from pathlib import Path
import random
import re
import subprocess
import sys

# Alien Swarm ExitDirection_t: north, east, south, west. Tile size is 256 units.
DIRECTIONS = ((0, 1), (1, 0), (0, -1), (-1, 0))


def read_keyvalues(path):
    text = path.read_text(encoding='utf-8-sig')
    tokens = re.findall(r'//[^\n]*|"(?:\\.|[^"\\])*"|[{}]|[^\s{}"]+', text)
    values = [t[1:-1] if t.startswith(chr(34)) else t for t in tokens if not t.startswith('//')]
    position = 0

    def block(nested=False):
        nonlocal position
        result = []
        while position < len(values):
            key = values[position]
            position += 1
            if key == '}':
                if not nested:
                    raise ValueError(f'{path}: unexpected closing brace')
                return result
            if key == '{' or position == len(values):
                raise ValueError(f'{path}: expected key/value pair')
            value = values[position]
            position += 1
            if value == '{':
                value = block(True)
            elif value == '}':
                raise ValueError(f'{path}: missing value for {key}')
            result.append((key.lower(), value))
        if nested:
            raise ValueError(f'{path}: unclosed block')
        return result

    return block()


@dataclass(frozen=True)
class Template:
    path: Path
    width: int
    height: int
    exits: tuple
    weight: int
    start: bool


@dataclass(frozen=True)
class Variant:
    template: Template
    angle: int
    cells: frozenset
    exits: tuple
    offset: tuple


def rotate(x, y, turns):
    for _ in range(turns):
        x, y = -y, x
    return x, y


def load_variants(directory):
    variants = []
    for path in sorted(directory.rglob('*.roomtemplate')):
        data = read_keyvalues(path)
        if len(data) == 1 and isinstance(data[0][1], list):
            data = data[0][1]
        fields = {k: v for k, v in data if isinstance(v, str)}
        width, height = int(fields.get('tilesx', 1)), int(fields.get('tilesy', 1))
        if not (1 <= width <= 64 and 1 <= height <= 64):
            raise ValueError(f'{path}: room dimensions must be 1..64 tiles')
        exits = []
        for key, value in data:
            if key != 'exit':
                continue
            fields_exit = dict(value)
            x, y = int(fields_exit['xpos']), int(fields_exit['ypos'])
            direction = int(fields_exit['exitdirection'])
            if direction not in range(4) or not (0 <= x < width and 0 <= y < height):
                raise ValueError(f'{path}: invalid exit')
            dx, dy = DIRECTIONS[direction]
            if 0 <= x + dx < width and 0 <= y + dy < height:
                raise ValueError(f'{path}: exit must face outside the room')
            if int(fields_exit.get('zchange', 0)):
                raise ValueError(f'{path}: this generator supports single-floor rooms')
            exits.append((x, y, direction, fields_exit.get('exittag', '').lower()))
        if len({e[:3] for e in exits}) != len(exits) or not exits:
            raise ValueError(f'{path}: exits must be unique and nonempty')
        vmf = path.with_suffix('.vmf')
        if not vmf.is_file():
            raise ValueError(f'{path}: matching VMF is missing')
        template = Template(vmf, width, height, tuple(exits),
                            max(0, int(fields.get('spawnweight', 1))),
                            fields.get('start', '0') == '1')
        # Room VMFs use their lower-left tile corner as origin, as in TileGen.
        for turns in range(4):
            corners = [rotate(x, y, turns) for x, y in
                       ((0, 0), (width, 0), (0, height), (width, height))]
            min_x = min(x for x, _ in corners)
            min_y = min(y for _, y in corners)
            cells = set()
            for x in range(width):
                for y in range(height):
                    rx, ry = rotate(x + 0.5, y + 0.5, turns)
                    cells.add((int(math.floor(rx - min_x)), int(math.floor(ry - min_y))))
            transformed = []
            for x, y, direction, tag in exits:
                rx, ry = rotate(x + 0.5, y + 0.5, turns)
                transformed.append((int(math.floor(rx - min_x)), int(math.floor(ry - min_y)),
                                    (direction - turns) % 4, tag))
            variants.append(Variant(template, turns * 90, frozenset(cells),
                                    tuple(transformed), (-min_x, -min_y)))
    if not variants:
        raise ValueError('No .roomtemplate files found')
    return variants


def placed_geometry(variant, x, y):
    return ({(cx + x, cy + y) for cx, cy in variant.cells},
            {(ex + x, ey + y, direction): tag for ex, ey, direction, tag in variant.exits})


def generate(variants, count, seed):
    rng = random.Random(seed)
    starts = [v for v in variants if v.template.start]
    if not starts:
        raise ValueError('Provide a start room with "Start" "1"')
    attempts = 0

    def search(rooms, occupied, doors):
        nonlocal attempts
        attempts += 1
        if attempts > 100000:
            raise ValueError('Layout search exhausted. Check room exits or use another seed/count.')
        opened = []
        for (x, y, direction), tag in doors.items():
            dx, dy = DIRECTIONS[direction]
            if (x + dx, y + dy) not in occupied:
                opened.append((x, y, direction, tag))
        if len(rooms) == count:
            return rooms if not opened else None
        if not opened:
            return None
        x, y, direction, tag = rng.choice(opened)
        dx, dy = DIRECTIONS[direction]
        candidates = []
        for v in variants:
            if v.template.start or v.template.weight == 0:
                continue
            for ex, ey, facing, exit_tag in v.exits:
                if facing == (direction + 2) % 4 and tag == exit_tag:
                    # Weighted random permutation, retaining alternatives for backtracking.
                    candidates.append((-math.log(max(rng.random(), 1e-12)) / v.template.weight,
                                       v, x + dx - ex, y + dy - ey))
        candidates.sort(key=lambda c: c[0])
        for _, v, px, py in candidates:
            cells, new_doors = placed_geometry(v, px, py)
            if cells & occupied:
                continue
            combined = doors | new_doors
            valid = True
            for (ex, ey, facing), exit_tag in combined.items():
                sx, sy = DIRECTIONS[facing]
                neighbour = (ex + sx, ey + sy)
                if neighbour in occupied | cells:
                    if combined.get((*neighbour, (facing + 2) % 4)) != exit_tag:
                        valid = False
                        break
            if valid:
                result = search(rooms + [(v, px, py)], occupied | cells, combined)
                if result:
                    return result
        return None

    rng.shuffle(starts)
    for start in starts:
        cells, doors = placed_geometry(start, 0, 0)
        result = search([(start, 0, 0)], cells, doors)
        if result:
            return result
    raise ValueError(f'Cannot close a connected layout with exactly {count} rooms')


def write_vmf(rooms, output):
    import os
    chunks = ['versioninfo\n{\n"editorversion" "400"\n"mapversion" "1"\n"formatversion" "100"\n}',
              'world\n{\n"id" "1"\n"classname" "worldspawn"\n"skyname" "sky_day01_01"\n}']
    for index, (v, x, y) in enumerate(rooms, 2):
        filename = os.path.relpath(v.template.path, output.parent).replace('\\', '/')
        if '"' in filename:
            raise ValueError('Template paths cannot contain quotes')
        ox, oy = (x + v.offset[0]) * 256, (y + v.offset[1]) * 256
        chunks.append(f'entity\n{{\n"id" "{index}"\n"classname" "func_instance"\n'
                      f'"targetname" "room_{index}"\n"file" "{filename}"\n'
                      f'"origin" "{ox} {oy} 0"\n"angles" "0 {v.angle} 0"\n"fixup_style" "0"\n}}')
    output.parent.mkdir(parents=True, exist_ok=True)
    temporary = output.with_suffix('.vmf.tmp')
    temporary.write_text('\n'.join(chunks) + '\n', encoding='utf-8')
    temporary.replace(output)


def compile_map(output, game, tools):
    import shutil
    import struct
    if not game.is_dir() or not (game / 'gameinfo.txt').is_file():
        raise ValueError('--game must point to a mod containing gameinfo.txt')
    executables = [tools / (name + '.exe') for name in ('vbsp', 'vvis', 'vrad')]
    if not all(exe.is_file() for exe in executables):
        raise ValueError('--bin must contain vbsp.exe, vvis.exe and vrad.exe')
    for executable in executables:
        subprocess.run([str(executable), '-game', str(game), str(output)],
                       cwd=tools, check=True)
    bsp = output.with_suffix('.bsp')
    with bsp.open('rb') as stream:
        magic, version = struct.unpack('<4si', stream.read(8))
    if (magic, version) != (b'VBSP', 20):
        raise ValueError(f'Expected Source 2013 BSP v20, got {magic!r} v{version}')
    destination = game / 'maps' / bsp.name
    destination.parent.mkdir(exist_ok=True)
    if bsp.resolve() != destination.resolve():
        shutil.copy2(bsp, destination)
    print(f'Playable map: {destination}')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--templates', type=Path, required=True)
    parser.add_argument('--output', type=Path, required=True)
    parser.add_argument('--rooms', type=int, default=12)
    parser.add_argument('--seed', type=int, default=42)
    parser.add_argument('--compile', action='store_true')
    parser.add_argument('--game', type=Path)
    parser.add_argument('--bin', type=Path)
    args = parser.parse_args()
    if not 2 <= args.rooms <= 128:
        parser.error('--rooms must be 2..128')
    if args.output.suffix.lower() != '.vmf':
        parser.error('--output must end with .vmf')
    if args.compile and (args.game is None or args.bin is None):
        parser.error('--compile needs --game and --bin')
    try:
        variants = load_variants(args.templates.resolve())
        rooms = generate(variants, args.rooms, args.seed)
        write_vmf(rooms, args.output.resolve())
        print(f'Generated {len(rooms)} connected rooms, seed {args.seed}: {args.output}')
        if args.compile:
            compile_map(args.output.resolve(), args.game.resolve(), args.bin.resolve())
    except (ValueError, KeyError, OSError, subprocess.CalledProcessError) as error:
        parser.exit(1, f'TileGen: {error}\n')


if __name__ == '__main__':
    main()
