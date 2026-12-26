# SCP: Final Death build streams

## Usual game and tools (VPC)

Use the existing x64 VPC generators under src: creategameprojects.bat for
+game and createallprojects.bat for +everything. Normal client, server,
GamepadUI, Lua and tool projects are unchanged. The standalone x64 ShaderAPI is in +game and +everything, and +dx11 selects it by itself.
Its normal VPC project does not build or depend on the experimental native MaterialSystem.
The ordinary ShaderAPI output remains a loose DLL, not a VPK asset.

Launch createallprojects.bat to create src/everything.sln. Use
createallprojects.bat --no-pause for unattended generation. The VPC tool is
local to the source checkout: place vpc.exe, tier0.dll and vstdlib.dll from
the same Source SDK 2013 toolset in src/devtools/bin. This ignored directory
is not part of the checkout or the game package. Do not copy game DLLs
or use the experimental renderer workspace to run the normal generator.

## Experimental renderer (explicit opt-in only)

The two sources remain in src/materialsystem/native and
src/materialsystem/shaderapidx11. Build them together via the separate CMake
entry point in src/materialsystem/native, in an out-of-tree build directory.
See [native renderer instructions](../materialsystem/native/README.md).
Only this CMake configuration enables the native MaterialSystem shader passes.
The historical MaterialSystem VPC recipe is not registered. Use the paired
CMake outputs only in a dedicated test runtime. No normal VPC build or VPK
requires the native MaterialSystem. This is not a playable release.

## Asset-only VPK

The game/mod_hl2 tree is the source of ordinary game resources. Generate a
new response file outside that tree:

```powershell
python src/devtools/generate_game_vpk_manifest.py --out C:\path\to\scp_assets.rsp
Push-Location game/mod_hl2
try { & "C:\path\to\vpk.exe" a "C:\path\to\scp_assets.vpk" "@C:\path\to\scp_assets.rsp" }
finally { Pop-Location }
```

Use a new archive path: Valve's "a" operation can add to an existing VPK.
List it with "vpk l <archive>" before distributing. The allowlist only
includes runtime assets; it cannot collect DLLs, EXEs, renderer sources,
other VPKs, generated project files or an external directory junction. Keep
gameinfo.txt, license/Steam metadata and required loose binaries (including
the normal Lua native module) in their standard loose locations, not in this
archive. The script does not add a package mount, alter installed files or make
a VPK a new requirement for loose-file development.
