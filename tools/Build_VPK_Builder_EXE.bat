@echo off
cd /d "%~dp0"
echo Installing PyInstaller (if not already installed)...
python -m pip install --upgrade pyinstaller
echo Building standalone OpenBonkVPKBuilder.exe...
python -m PyInstaller --clean OpenBonkVPKBuilder.spec
echo.
if exist "dist\OpenBonkVPKBuilder.exe" (
    echo SUCCESS! Your standalone VPK Builder app is ready at:
    echo   %~dp0dist\OpenBonkVPKBuilder.exe
) else (
    echo Build failed. Check the messages above.
)
pause
