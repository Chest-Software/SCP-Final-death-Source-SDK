# SCP: Final Death x64 physics

The Windows game loads Volt as bin\x64\vphysics.dll. The engine factory
and the SDK 2013 VPhysics interfaces are unchanged.

Run the usual createallprojects or creategameprojects batch file in src.
The generator registers Volt in the resulting solution after VPC finishes.
Both solution configurations select the Release x64 physics DLL. Build the
Release solution when updating SDK libraries. From a VS developer prompt
in src, build just the physics module and its solution dependencies with

    msbuild everything.sln /t:Volt /p:Configuration=Release /p:Platform=win64

With Release x64 SDK libraries already available, the standalone command is

    msbuild vphysics_jolt\Volt.vcxproj /p:Configuration=Release /p:Platform=x64

The project uses C++20, the default Visual Studio C++ toolset and the x64
SSE2 baseline. Volt supplies the Source allocator in vjolt_interface.cpp,
so Jolt/Core/Memory.cpp is excluded. This SDK already defines strlen_t.

Close the game before deploying game\bin\x64\vphysics.dll from the SDK
to bin\x64 in the runtime. Preserve the original for rollback. Include
both LICENSE and Jolt/LICENSE with distributions. Leave maptools unchanged.
Query vjolt_substeps in the console to confirm loading. Raycast vehicles
use a fallback collision tester and breakable constraints are incomplete.

## Vendored sources

- [Volt](https://github.com/misyltoad/VPhysics-Jolt/tree/4c9016b0426ec5272e7b7b5e16ec7977bae22a9d) adapter under vphysics_jolt/
- [Jolt Physics](https://github.com/jrouwe/JoltPhysics/tree/bbdece3620a6dafa84656d5bfa5e90f644dc795d) library under Jolt/

The upstream VPC files are retained for reference. Volt.vcxproj controls this build.
