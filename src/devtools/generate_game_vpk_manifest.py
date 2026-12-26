# Copyright (c) 2026 Chest-Software (REKISX)
# SPDX-License-Identifier: LicenseRef-MITNC-1.0
"""Create the allowlisted file list for an ordinary SCP: Final Death asset VPK.

This never packages loose binaries or material-system experiments. Run Valve's
VPK tool from the same mod directory, with this response file as its input.
"""
from argparse import ArgumentParser
import os
from pathlib import Path
import sys

RUNTIME_DIRS = frozenset(
    "cfg gamemodes gamepadui lua maps materials media models resource "
    "scripts shaders sound tilegen".split()
)
RUNTIME_EXTS = frozenset(
    ".bsp .cfg .rc .res .txt .vdf .lua .vmt .vtf .vcs .mdl .vtx .vvd .phy "
    ".ani .dat .lst .cur .ico .icns .bmp .tga .png .jpg .jpeg .wav .mp3 .ogg "
    ".webm .ttf .otf .roomtemplate .gam".split()
)
BLOCKED_DIRS = frozenset(
    "bin src shaderapidx11 materialsystem native native-build native-runtime "
    "dx11-launcher native-smoke dx11-work __pycache__".split()
)
LOCAL_CONFIG = frozenset(("cfg/config.cfg", "cfg/autoexec.cfg", "cfg/video.txt"))


def reparse_directory(path: Path) -> bool:
    # Do not let an external asset junction pull in another checkout.
    return path.is_symlink() or getattr(path, "is_junction", lambda: False)()


def fixed_text_script(path: Path, rel: str) -> bool:
    # Source also calls its text settings file .scr; Windows executables use
    # the same extension. No arbitrary .scr is allowed.
    if rel != "scripts/settings.scr":
        return False
    with path.open("rb") as stream:
        return stream.read(80).lstrip().startswith(b"//")


def list_assets(root: Path) -> list[str]:
    if not root.is_dir() or not (root / "gameinfo.txt").is_file():
        raise ValueError(f"{root} is not a mod directory with gameinfo.txt")
    assets: dict[str, str] = {}
    for directory, subdirs, names in os.walk(root, topdown=True, followlinks=False):
        folder = Path(directory)
        subdirs[:] = [
            name for name in subdirs
            if (folder != root or name.casefold() in RUNTIME_DIRS)
            and name.casefold() not in BLOCKED_DIRS
            and not name.startswith(".")
            and not reparse_directory(folder / name)
        ]
        if folder == root:
            continue  # gameinfo.txt, Steam metadata, and tool inputs stay loose.
        for name in names:
            path = folder / name
            if path.is_symlink() or not path.is_file() or name.startswith("."):
                continue
            rel = path.relative_to(root).as_posix()
            lower = rel.casefold()
            if lower in LOCAL_CONFIG:
                continue
            ext = path.suffix.casefold()
            if ext not in RUNTIME_EXTS and not (
                (ext == ".vmf" and lower.startswith("tilegen/roomtemplates/"))
                or fixed_text_script(path, lower)
            ):
                continue
            if any(not 32 <= ord(ch) < 127 or ch == '"' for ch in rel):
                raise ValueError(f"VPK response path is not a safe legacy ASCII path: {rel!r}")
            if lower in assets:
                raise ValueError(f"Duplicate case-insensitive archive name: {rel}")
            assets[lower] = rel
    if not assets:
        raise ValueError(f"no runtime assets found under {root}")
    return sorted(assets.values(), key=str.casefold)


def main() -> None:
    options = ArgumentParser(description=__doc__)
    repo = Path(__file__).resolve().parents[2]
    options.add_argument("--game", type=Path, default=repo / "game" / "mod_hl2")
    options.add_argument("--out", type=Path, help="write a new response file outside the game directory")
    args = options.parse_args()
    root = args.game.resolve()
    try:
        assets = list_assets(root)
        # One path per line. This Source tool reads the @file as a list, not
        # as shell arguments, so no shell here and no expansion of directories.
        manifest = "\n".join(assets) + "\n"
        if args.out:
            out = args.out.resolve()
            if out.is_relative_to(root):
                raise ValueError("the response file must stay outside the content root")
            with out.open("x", encoding="ascii", newline="") as stream:
                stream.write(manifest)
        else:
            sys.stdout.write(manifest)
    except (OSError, ValueError) as error:
        options.exit(1, f"VPK manifest: {error}\n")
    print(f"VPK manifest: {len(assets)} runtime assets; no loose binaries", file=sys.stderr)


if __name__ == "__main__":
    main()

