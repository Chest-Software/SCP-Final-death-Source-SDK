# Copyright (c) 2026 Chest-Software (REKISX)
# SPDX-License-Identifier: LicenseRef-MITNC-1.0
"""Prepare an independent SCPFD runtime with the native DX11 DLL pair.

Run once per preview directory. Reuse art and map assets through GAME search
paths, keeping executable code, configs, sound caches and save data separate.
"""
import argparse
import json
import os
from pathlib import Path
import shutil
import sys
import tempfile

from engine_probe import NATIVE, STOCK, file_sha, rewrite_gameinfo


def prepare(runtime, pair, destination):
    runtime, pair, destination = (p.resolve() for p in (runtime, pair, destination))
    if destination.exists() or runtime in destination.parents:
        raise ValueError(f"Use a new preview folder outside the game: {destination}")
    if (runtime / "bin/x64").resolve() == pair:
        raise ValueError("Select the paired CMake outputs, not the installed renderer")
    game = runtime / "scp"
    for path in [runtime / "scpfd_win64.exe", game / "gameinfo.txt",
                 game / "bin/x64/client.dll", game / "bin/x64/server.dll",
                 *(pair / name for name in NATIVE)]:
        if not path.is_file():
            raise FileNotFoundError(path)

    # Don't publish a half-populated game folder on an interrupted copy.
    destination.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix="scp-preview-", dir=destination.parent) as tmp:
        stage = Path(tmp) / "runtime"
        mod = stage / "scp"
        for folder in ("bin/x64", "scp/bin/x64", "scp/maps", "scp/screenshots"):
            (stage / folder).mkdir(parents=True, exist_ok=True)
        for name in ("scpfd_win64.exe", "steam_appid.txt", "scp/steam.inf", "scp/whitelist.cfg"):
            if (runtime / name).is_file():
                shutil.copy2(runtime / name, stage / name)
        skip = {*STOCK, *NATIVE, "shaderapidx9_legacy.dll"}
        for folder in ("bin/x64", "scp/bin/x64"):
            for dll in (runtime / folder).glob("*.dll"):
                if dll.name.casefold() not in skip:
                    shutil.copy2(dll, stage / folder / dll.name)
        for folder in ("platform", "scp/cfg", "scp/gamemodes", "scp/gamepadui", "scp/lua",
                       "scp/luts", "scp/maps/graphs", "scp/resource", "scp/sound", "scp/sound_workshop"):
            if (runtime / folder).is_dir():
                shutil.copytree(runtime / folder, stage / folder, dirs_exist_ok=True)
        # Only the read-only pack payload is shared. The engine writes cache
        # files next to it, so copy those into the new search root.
        for pack in game.glob("hl2_sound*.vpk*"):
            if not pack.is_file():
                continue
            if pack.suffix.lower() == ".vpk":
                try:
                    os.link(pack, mod / pack.name)
                    continue
                except OSError:
                    pass
            shutil.copy2(pack, mod / pack.name)

        info = (game / "gameinfo.txt").read_text(encoding="utf-8-sig")
        info = rewrite_gameinfo(info, game, mod)
        info = info.replace(mod.as_posix() + "/", (destination / "scp").as_posix() + "/")
        (mod / "gameinfo.txt").write_text(info, encoding="utf-8")
        hashes = {}
        for name in NATIVE:
            target = stage / "bin/x64" / name
            shutil.copy2(pair / name, target)
            hashes[name] = file_sha(target)
            if hashes[name] != file_sha(pair / name):
                raise OSError(f"Preview DLL verification failed: {name}")
        for level in ("background_scp049", "scp_site19_a1", "dm_lockdown"):
            bsp = game / "maps" / (level + ".bsp")
            if bsp.is_file():
                shutil.copy2(bsp, mod / "maps" / bsp.name)
        (stage / "native-preview.json").write_text(json.dumps({
            "content": str(runtime), "sha256": hashes}, indent=2) + "\n", encoding="utf-8")
        stage.rename(destination)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--runtime", type=Path, required=True)
    parser.add_argument("--bin-dir", type=Path, required=True)
    parser.add_argument("--destination", type=Path, required=True)
    args = parser.parse_args()
    if sys.platform != "win32":
        parser.error("Windows x64 only")
    prepare(args.runtime, args.bin_dir, args.destination)
    print("Native game ready:", args.destination.resolve() / "scpfd_win64.exe")


if __name__ == "__main__":
    main()
