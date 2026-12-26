@echo off
@rem Copyright (c) 2026 Chest-Software (REKISX)
@rem SPDX-License-Identifier: LicenseRef-MITNC-1.0
setlocal
pushd "%~dp0.." || exit /b 1
if not defined MALLET_VPK set "MALLET_VPK=%CD%\..\..\scpfd\bin\vpk.exe"
if not exist mallet\obj mkdir mallet\obj
if exist mallet\obj\mallet.vpk del /q mallet\obj\mallet.vpk
"%MALLET_VPK%" a mallet\obj\mallet.vpk mallet\bridge.lua
if errorlevel 1 exit /b 1
copy /y mallet\obj\mallet.vpk ..\game\bin\mallet.vpk >nul
set "rc=%errorlevel%"
popd
exit /b %rc%
