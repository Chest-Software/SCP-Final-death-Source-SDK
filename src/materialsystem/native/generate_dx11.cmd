@echo off
@rem Copyright (c) 2026 Chest-Software (REKISX)
@rem SPDX-License-Identifier: LicenseRef-MITNC-1.0
setlocal
if /I "%~nx1"=="interfaces" (
  python interfaces.py ..\..\public\materialsystem\imaterialsystem.h "%~dp1unsupported.inc"
  exit /b
)
set "FXC=%WindowsSdkDir%bin\%WindowsSDKVersion%x64\fxc.exe"
if not exist "%FXC%" set "FXC=fxc.exe"
for %%s in (world_vs ui_vs ui_color_vs) do (
  "%FXC%" /nologo /T vs_5_0 /E %%s /Vn %%s /Fh "%~dp1%%s.inc" ..\native\world.hlsl || exit /b 1
)
for %%s in (world_ps ui_ps) do (
  "%FXC%" /nologo /T ps_5_0 /E %%s /Vn %%s /Fh "%~dp1%%s.inc" ..\native\world.hlsl || exit /b 1
)
