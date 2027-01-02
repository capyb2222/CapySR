@echo off
setlocal
cd /d "%~dp0"
dotnet build -c Release -p:Platform=AnyCPU -nologo -v q || exit /b 1
if not exist ..\build\bin mkdir ..\build\bin
copy /y bin\Release\CapyLauncher.exe ..\build\bin\CapyLauncher.exe >nul || exit /b 1
echo Built ..\build\bin\CapyLauncher.exe
