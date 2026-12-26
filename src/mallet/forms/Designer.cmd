@echo off
@rem Copyright (c) 2026 Chest-Software (REKISX)
@rem SPDX-License-Identifier: LicenseRef-MITNC-1.0
setlocal
set "designer=designer.exe"
if exist "%LOCALAPPDATA%\Mallet\QtTools-6.8.3\PySide6\designer.exe" set "designer=%LOCALAPPDATA%\Mallet\QtTools-6.8.3\PySide6\designer.exe"
if defined QTDIR if exist "%QTDIR%\bin\designer.exe" set "designer=%QTDIR%\bin\designer.exe"
set "form=%~f1"
if not defined form set "form=%~dp0MainWindow.ui"
cd /d "%~dp0"
"%designer%" "%form%"
if errorlevel 1 pause