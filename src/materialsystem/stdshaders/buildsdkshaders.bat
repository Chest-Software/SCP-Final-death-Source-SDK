@echo off
setlocal
@rem BEGIN Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
pushd "%~dp0"
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0buildpbrshaders.ps1"
set "build_result=%ERRORLEVEL%"
popd
exit /b %build_result%
@rem END Chest-Software
