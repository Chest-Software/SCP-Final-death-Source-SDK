# SCP: Final Death SDK

Chest-Software develops **SCP: Final Death** on a fork of the Cold Source SDK. This repository contains the single-player and multiplayer game code, the DirectX 11 renderer, the Mallet map editor and the SourceUI interface library.

![SCP: Final Death](scp.gif)

## Development guides

- [Build layout](src/devtools/SCP_BUILD_LAYOUT.md) — how the game, tools and experimental MaterialSystem are built.
- [SourceUI and Lua](src/public/sourceui/Guide.ru.md) (Russian) — create menus, replace HUD elements and publish map interfaces.
- [Mallet](src/mallet/README.md) (Russian) — configure the editor and run a map.
- [Scripted NPCs](src/game/server/hl2/tests/SCP-NPC.md) (Russian) — define NPC behavior in Lua and test it on a map.

## Building on Windows

You need Source SDK 2013 Multiplayer or a compatible Source multiplayer game, Visual Studio 2022 or 2026 with the **Desktop development with C++** workload, and Python 3.13 or later.

1. Open the `src` directory.
2. Run `createallprojects.bat` for Visual Studio 2022 or `createallprojects2026.bat` for Visual Studio 2026.
3. Open `everything.sln` in Visual Studio and select **Build > Build Solution**.

Linux support is incomplete.

## Roadmap

The SDK currently targets Windows x64 and supports Lua scripting. Ongoing work includes shader improvements and [Panorama support](src/public/sourceui/Panorama.ru.md) (Russian). The original VGUI menu remains the default. Jolt Physics integration is planned.

## AI-assisted development

We used OpenAI Codex to write and refactor parts of the code, investigate bugs, run tests and draft documentation. For example, we used it to trace input events in SourceUI and test menu navigation in the game. Chest-Software decides which changes to ship and takes responsibility for maintaining them.

## License and distribution

Valve's [Source 1 SDK License](LICENSE) applies to the SDK and its modifications.
Distribution of the SDK or its modifications must be free of charge and include
`LICENSE` and `thirdpartylegalnotices.txt`.

The separate [MIT + NO CLAUDE License (MITNC-1.0)](LICENSE-MITNC)
covers Chest-Software's original contributions, including its own changes in
mixed files. The `<--- Chest-Software` and `---> Chest-Software` comments
identify contributions within existing source files. Keep both license files
when distributing the combined project. Third-party code retains its own terms.

The Cold Source import includes code from [Source SDK 2013 Community Edition](https://github.com/Nbc66/source-sdk-2013-ce/tree/luasource).
Its Lua integration credits HL2SB / Team Sandbox and AnthonyPython.
Other upstream projects include [HL2-GamepadUI](https://github.com/Nbc66/HL2-GamepadUI),
[source-pbr](https://github.com/thexa4/source-pbr) and [DXUP](src/thirdparty/dxup/README.md).
See also the [DX11 post-processing notices](src/materialsystem/shaderapidx11/POST_LICENSES.txt).

When distributing your mod:
*   Ensure compliance with the [Steam Distribution Guidelines](https://steamgames.com).
*   Mods distributed on Steam **must** be built against the Steam Runtime.

Based on the work of the Cold Source organization.
