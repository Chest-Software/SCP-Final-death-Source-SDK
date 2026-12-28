@rem BEGIN Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
@echo off
pushd "%~dp0"
devtools\bin\vpc.exe /2022 /win64 /hl2 /define:SOURCESDK +game /mksln Game.sln
if "%errorlevel%"=="0" python "%~dp0vphysics_jolt\register_solution.py" "Game.sln"
set "vpcResult=%errorlevel%"
popd
@rem END Chest-Software
pause
@rem BEGIN Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
exit /b %vpcResult%
@rem END Chest-Software
