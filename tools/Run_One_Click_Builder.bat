@echo off
cd /d "%~dp0"
echo Checking Python dependencies (UnityPy, Pillow)...
python3 -m pip install --quiet UnityPy Pillow 2>nul || python -m pip install --quiet UnityPy Pillow
python3 one_click_vita_builder.py 2>nul || python one_click_vita_builder.py
pause
