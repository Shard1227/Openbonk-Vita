@echo off
cd /d "%~dp0"
echo Installing build dependencies (PyInstaller, UnityPy, Pillow)...
python3 -m pip install --upgrade pyinstaller UnityPy Pillow 2>nul || python -m pip install --upgrade pyinstaller UnityPy Pillow
echo Building standalone OpenBonkVitaBuilder.exe...
python3 -m PyInstaller --clean OpenBonkVitaBuilder.spec 2>nul || python -m PyInstaller --clean OpenBonkVitaBuilder.spec
echo.
if exist "dist\OpenBonkVitaBuilder.exe" (
    echo SUCCESS! Your standalone app is ready at:
    echo   %~dp0dist\OpenBonkVitaBuilder.exe
) else (
    echo Build failed. Check the messages above.
)
pause
