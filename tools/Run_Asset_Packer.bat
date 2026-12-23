@echo off
cd /d "%~dp0"
python3 asset_packer_gui.py 2>nul || python asset_packer_gui.py
pause
