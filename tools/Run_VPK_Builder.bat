@echo off
title OpenBonk-Vita Easy VPK Builder
python "%~dp0vpk_builder_gui.py"
if errorlevel 1 (
    echo.
    echo Make sure Python 3 is installed and added to PATH.
    pause
)
