# Copyright (c) 2026 Chest-Software (REKISX)
# SPDX-License-Identifier: LicenseRef-MITNC-1.0
"""Run a local Source startup probe without replacing the installed DLLs."""
import argparse
import ctypes
from ctypes import wintypes
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile
import time

STOCK = ("materialsystem.dll", "shaderapidx9.dll")
NATIVE = ("materialsystem.dll", "shaderapidx11.dll")
OBSERVED = {
    "engine.dll", "launcher.dll", "filesystem_stdio.dll",
    "materialsystem.dll", "shaderapidx9.dll", "shaderapidx11.dll", "shaderapivk.dll",
    "d3d9.dll", "d3d11.dll", "dxgi.dll", "client.dll", "server.dll",
}


def rewrite_gameinfo(config, original, staging_game=None):
    """Keep local writable paths, find original content read-only second."""
    original = original.as_posix()
    lines = []
    mounted = False
    for line in config.splitlines():
        # This game's VPK aliases intentionally need not be real filenames.
        match = re.fullmatch(r'(\s*)(game[\w+]*)(\s+)(?:"([^"]+)"|(\S+))(\s*(?://.*)?)', line)
        if match:
            path = match[4] or match[5]
            if path.lower().endswith(".vpk"):
                name = Path(path).name
                root = original
                if staging_game and name.startswith("hl2_sound"):
                    if (staging_game / name).is_file() or (staging_game / (Path(name).stem + "_dir.vpk")).is_file():
                        root = staging_game.as_posix()
                line = f'{match[1]}{match[2]}{match[3]}"{root}/{name}"{match[6]}'
        lines.append(line)
        if match and (match[4] or match[5]) == "|gameinfo_path|.":
            lines.append(f'{match[1]}game "{original}"')
            mounted = True
    if not mounted:
        raise ValueError("No writable |gameinfo_path|. search path; refusing to stage the game")
    return "\n".join(lines) + "\n"


def file_sha(path):
    with path.open("rb") as f:
        return hashlib.file_digest(f, "sha256").hexdigest()


def modules(pid):
    """Read loaded modules of our local test process, not just filenames on disk."""
    k = ctypes.windll.kernel32
    p = ctypes.windll.psapi
    k.OpenProcess.argtypes = [wintypes.DWORD, wintypes.BOOL, wintypes.DWORD]
    k.OpenProcess.restype = wintypes.HANDLE
    k.CloseHandle.argtypes = [wintypes.HANDLE]
    k.CloseHandle.restype = wintypes.BOOL
    p.EnumProcessModulesEx.argtypes = [
        wintypes.HANDLE, ctypes.POINTER(wintypes.HMODULE), wintypes.DWORD,
        ctypes.POINTER(wintypes.DWORD), wintypes.DWORD,
    ]
    p.EnumProcessModulesEx.restype = wintypes.BOOL
    p.GetModuleFileNameExW.argtypes = [
        wintypes.HANDLE, wintypes.HMODULE, wintypes.LPWSTR, wintypes.DWORD,
    ]
    p.GetModuleFileNameExW.restype = wintypes.DWORD
    handle = k.OpenProcess(0x0400 | 0x0010, False, pid)  # QUERY_INFORMATION | VM_READ
    if not handle:
        return {}
    try:
        cap = 512
        while cap <= 8192:
            arr = (wintypes.HMODULE * cap)()
            need = wintypes.DWORD()
            if not p.EnumProcessModulesEx(handle, arr, ctypes.sizeof(arr), ctypes.byref(need), 0x03):
                return {}
            if need.value <= ctypes.sizeof(arr):
                break
            cap *= 2
        else:
            return {}
        paths = {}
        for module in arr[: need.value // ctypes.sizeof(wintypes.HMODULE)]:
            buf = ctypes.create_unicode_buffer(32768)
            if p.GetModuleFileNameExW(handle, module, buf, len(buf)):
                name = Path(buf.value).name.lower()
                if name in OBSERVED:
                    paths[name] = buf.value
        return paths
    finally:
        k.CloseHandle(handle)


def windows_for(pid):
    user = ctypes.windll.user32
    cbtype = ctypes.WINFUNCTYPE(wintypes.BOOL, wintypes.HWND, wintypes.LPARAM)
    user.EnumWindows.argtypes = [cbtype, wintypes.LPARAM]
    user.GetDlgItem.argtypes = [wintypes.HWND, ctypes.c_int]
    user.GetDlgItem.restype = wintypes.HWND
    user.GetWindowThreadProcessId.argtypes = [wintypes.HWND, ctypes.POINTER(wintypes.DWORD)]
    user.GetClassNameW.argtypes = [wintypes.HWND, wintypes.LPWSTR, ctypes.c_int]
    user.GetWindowTextW.argtypes = [wintypes.HWND, wintypes.LPWSTR, ctypes.c_int]
    result = []

    def window_text(hwnd, func):
        buf = ctypes.create_unicode_buffer(1024)
        func(hwnd, buf, len(buf))
        return buf.value

    @cbtype
    def visit(hwnd, _):
        owner = wintypes.DWORD()
        user.GetWindowThreadProcessId(hwnd, ctypes.byref(owner))
        if owner.value == pid:
            cls = window_text(hwnd, user.GetClassNameW)
            title = window_text(hwnd, user.GetWindowTextW)
            child = user.GetDlgItem(hwnd, 65535) if cls == "#32770" else None
            if title or cls in ("Valve001", "#32770"):
                result.append({"class": cls, "title": title,
                               "text": window_text(child, user.GetWindowTextW) if child else ""})
        return True

    user.EnumWindows(visit, 0)
    return result


def launch_flags(args):
    flags = [
        "-game", "scp", "-insecure", "-novid", "-nojoy", "-gamepadui", "-windowed",
        "-w", "960", "-h", "540", "-nobreakpad", "-condebug", "-conclearlog",
        "+mat_queue_mode", "0", "+r_rootlod", "0", "+fps_max", "60", "+mat_hdr_level", "0",
        "+mat_colorcorrection", "0", "+sv_lan", "1", "+developer", "1",
    ]
    flags += args.engine_arg
    return flags + ["+map", args.map]


def main():
    root = Path(__file__).resolve().parents[4]
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--runtime", type=Path, default=root / "native-runtime", help="Existing scpfd install")
    ap.add_argument("--build-dir", type=Path, default=root / "native-build/stage2", help="CMake build root")
    ap.add_argument("--config", default="Release", help="CMake configuration containing the DLLs")
    ap.add_argument("--stage-root", type=Path, help="Parent for disposable run directories, outside the game")
    ap.add_argument("--baseline", action="store_true", help="Use the original install's modules instead of DX11")
    ap.add_argument("--prepare-only", action="store_true", help="Stage and verify the paths but do not launch")
    ap.add_argument("--map", default="dm_lockdown", help="Name of an existing local BSP, without extension")
    ap.add_argument("--timeout", type=float, default=40, help="Observation seconds before terminating only this run")
    ap.add_argument("--engine-arg", action="append", default=[], help="Repeat; use --engine-arg=-flag for flags")
    args = ap.parse_args()
    if os.name != "nt":
        ap.error("The engine probe runs on Windows")
    if not re.fullmatch(r"[a-zA-Z0-9_-]+", args.map) or not 1 <= args.timeout <= 300:
        ap.error("Choose a local map name and a timeout from 1 to 300 seconds")
    runtime = args.runtime.resolve()
    engine = runtime / "scpfd_win64.exe"
    srcgame = runtime / "scp"
    if not engine.is_file() or not (srcgame / "maps" / (args.map + ".bsp")).is_file():
        ap.error("The runtime executable or selected local BSP does not exist")
    stage = (args.stage_root or (args.build_dir / "engine-runs")).resolve()
    if stage == runtime or runtime in stage.parents:
        ap.error("The staging root must not be inside the normal game installation")
    user = ctypes.windll.user32
    user.FindWindowW.argtypes = [wintypes.LPCWSTR, wintypes.LPCWSTR]
    user.FindWindowW.restype = wintypes.HWND
    if not args.prepare_only and user.FindWindowW("Valve001", None):
        ap.error("A Source game window is already open; no test process started")

    name = "baseline" if args.baseline else "dx11"
    required = STOCK if args.baseline else NATIVE
    dll_dir = runtime / "bin/x64" if args.baseline else args.build_dir.resolve() / args.config
    for dll in required:
        if not (dll_dir / dll).is_file():
            ap.error(f"Required {name} module missing: {dll_dir / dll}")
    stage.mkdir(parents=True, exist_ok=True)
    test = Path(tempfile.mkdtemp(prefix=name+"-", dir=stage))
    bin64 = test / "bin/x64"
    game = test / "scp"
    bin64.mkdir(parents=True, exist_ok=True)
    game.mkdir(exist_ok=True)
    print(f"STAGE {test}", flush=True)

    for path in ("scpfd_win64.exe", "steam_appid.txt", "scp/steam.inf", "scp/whitelist.cfg"):
        src = runtime / path
        if src.is_file():
            shutil.copy2(src, test / path)
    skip = {item.casefold() for item in NATIVE + STOCK}

    def ignore_backend(path, names):
        return [v for v in names if v.casefold() in skip] if Path(path) == runtime / "bin/x64" else []

    # Lua resolves various modules relative to the physical game directory.
    for path in ("platform", "scp/bin", "scp/cfg", "bin/x64", "scp/lua",
                 "scp/gamemodes", "scp/resource", "scp/sound", "scp/sound_workshop", "scp/maps/graphs"):
        src = runtime / path
        if src.is_dir():
            shutil.copytree(src, test / path, dirs_exist_ok=True, ignore=ignore_backend)
    for dll in required:
        shutil.copy2(dll_dir / dll, bin64 / dll)

    # The engine writes cache files next to their sound pack and loose audio.
    # These are actual copies, never hardlinks to the user's install.
    for pattern in ("hl2_sound*.vpk", "hl2_sound*.vpk.sound.cache"):
        for pack in srcgame.glob(pattern):
            if pack.is_file():
                shutil.copy2(pack, game / pack.name)
    (game / "maps").mkdir(exist_ok=True)
    bsp = args.map + ".bsp"
    shutil.copy2(srcgame / "maps" / bsp, game / "maps" / bsp)
    config = (srcgame / "gameinfo.txt").read_text(encoding="utf-8-sig")
    (game / "gameinfo.txt").write_text(rewrite_gameinfo(config, srcgame, game), encoding="utf-8")
    trace = test / "calls.log"
    trace.touch()
    flags = launch_flags(args)
    report = {
        "mode": name, "map_requested": args.map, "exe": str(test / engine.name), "flags": flags,
        "modules": {}, "windows": [], "exit": None, "termination": None,
        "original_runtime": str(runtime), "stage": str(test),
    }
    if args.prepare_only:
        report["termination"] = "prepared-without-launch"
        (test / "report.json").write_text(json.dumps(report, indent=2), encoding="utf-8")
        print(json.dumps(report, indent=2), flush=True)
        return 0

    exe = test / engine.name
    env = dict(os.environ)
    env.pop("SCP_DX11_CAPTURE", None)
    env.pop("SCP_MATERIAL_TRACE", None)
    if not args.baseline:
        env.update(SCP_MATERIAL_TRACE=str(trace), SCP_DX11_CAPTURE="1")
    ctypes.windll.kernel32.SetErrorMode(0x0001 | 0x0002)
    start = time.monotonic()
    with (test / "probe.log").open("wb") as out:
        p = subprocess.Popen([str(exe), *flags], cwd=test, stdout=out, stderr=out, env=env)
        report["pid"] = p.pid
        try:
            while p.poll() is None and time.monotonic() - start < args.timeout:
                report["modules"].update(modules(p.pid))
                for window in windows_for(p.pid):
                    if window not in report["windows"]:
                        report["windows"].append(window)
                dialog = next((w for w in report["windows"] if w["class"] == "#32770"
                               and (w["title"] or w["text"])), None)
                if dialog:
                    report["termination"] = "engine-dialog"
                    break
                time.sleep(.25)
            if not report["termination"]:
                report["termination"] = "observer-timeout" if p.poll() is None else "process-exit"
        finally:
            if p.poll() is None:
                p.kill()   # Only this disposable child, never a pre-existing game.
            report["exit"] = f"0x{p.wait(5) & 0xFFFFFFFF:08X}"
            report["elapsed_seconds"] = round(time.monotonic() - start, 2)
            report["module_sha256"] = {
                n: file_sha(Path(path)) for n, path in report["modules"].items()
                if n in {*STOCK, *NATIVE} and Path(path).is_file()
            }
            report["trace_tail"] = trace.read_text(errors="replace").splitlines()[-14:]
            console = game / "console.log"
            report["console_log"] = str(console) if console.is_file() else None
            (test / "report.json").write_text(json.dumps(report, indent=2), encoding="utf-8")
            print(json.dumps(report, indent=2), flush=True)
    # A probe timed out by design; caller still decides if a map rendered and input worked.
    return 0 if report["termination"] == "observer-timeout" else 1


if __name__ == "__main__":
    sys.exit(main())
