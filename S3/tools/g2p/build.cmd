@echo off
setlocal
for /f "tokens=* usebackq" %%p in (`"%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VSC=%%p"
if not defined VSC exit /b 1
call "%VSC%\VC\Auxiliary\Build\vcvars64.bat" >nul || exit /b 1
cl /nologo /O2 /W4 /utf-8 %*

