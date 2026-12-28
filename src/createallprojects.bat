@rem BEGIN Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
@echo off
setlocal
set "vpcResult=1"

pushd "%~dp0" || (
    echo ERROR: Cannot open the SCP source directory "%~dp0". 1>&2
    goto finish
)

set "vpcBin=%~dp0devtools\bin"
for %%F in (vpc.exe tier0.dll vstdlib.dll) do if not exist "%vpcBin%\%%F" (
    echo ERROR: Missing "%vpcBin%\%%F". 1>&2
    echo Restore the matching Source SDK 2013 VPC tool files to src\devtools\bin. 1>&2
    goto cleanup
)

"%vpcBin%\vpc.exe" /2022 /win64 /hl2 /define:SOURCESDK +everything /mksln everything.sln
if "%errorlevel%"=="0" python "%~dp0vphysics_jolt\register_solution.py" "everything.sln"
set "vpcResult=%errorlevel%"
if "%vpcResult%"=="0" echo Solution: "%~dp0everything.sln"

:cleanup
popd

:finish
if /i not "%~1"=="--no-pause" pause
exit /b %vpcResult%
@rem END Chest-Software
