@echo off
setlocal
cd /d "%~dp0"
dotnet build -c Release -nologo -v q || exit /b 1
if not exist ..\build\bin mkdir ..\build\bin
copy /y bin\Release\CapyLauncher.exe ..\build\bin\CapyLauncher.exe >nul
echo Built ..\build\bin\CapyLauncher.exe
