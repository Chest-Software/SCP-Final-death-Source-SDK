# SCP: Final Death SDK

Chest-Software develops **SCP: Final Death** on a fork of the Cold Source SDK. This repository contains the single-player and multiplayer game code, the DirectX 11 renderer, the Mallet map editor and the SourceUI interface library.

![SCP: Final Death](scp.gif)

## Development guides
coming soon...

## Building on Windows

You need Source SDK 2013 Multiplayer or a compatible Source multiplayer game, Visual Studio 2022 or 2026 with the **Desktop development with C++** workload, and Python 3.13 or later.

1. Open the `src` directory.
2. Run `createallprojects.bat` for Visual Studio 2022 or `createallprojects2026.bat` for Visual Studio 2026.
3. Open `everything.sln` in Visual Studio and select **Build > Build Solution**.

Linux support is incomplete.

## Roadmap


## 🗺 Roadmap & Future Plans

We are actively working on modernizing the engine core. Our current development focus includes:

### 🟢 Core Architecture
- [x] **x64 Architecture:** Full migration to 64-bit for improved memory addressing and performance.
- [ ] **Jolt Physics Integration:** Replacing the legacy Havok physics engine with **Jolt Physics** for better multithreading and stability.

### 🟡 Graphics & UI
- [x] **Panorama UI:** Implementing the Panorama framework to replace legacy VGUI for modern, web-based UI development.
- [x] **Shader Overhaul:** Significant improvements to the rendering pipeline and shader system.

### 🔵 Scripting & Extensibility
- [x] **Lua Integration:** —  Embedding Lua support for flexible, high-level game logic and modding.
- [x] **Modern Tooling:** Ensuring full compatibility with Visual Studio 2022 and modern C++ standards.


## AI-assisted development

We used OpenAI Codex to write and refactor code snippets, as well as to analyze errors. Chest-Software decides which changes to implement and assumes responsibility for their ongoing maintenance.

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
