@echo off
setlocal
cd /d "%~dp0.."
if not "%~1"=="" call "%~1" >nul
if errorlevel 1 exit /b 1
if not exist build_host mkdir build_host
cd build_host
set "SRC=..\components\ltvox_mini\src\core"
set "FLAGS=/nologo /utf-8 /MT /O2 /D_CRT_SECURE_NO_WARNINGS /I%SRC% /DS64_WIDTH=24 /DLT_CN6 /DLT_CN7 /DLT_PHRASE_MODEL /DLT_CN51 /DLT_CONTEXT_FOLLOWUP"
if /I not "%~2"=="OFF" set "FLAGS=%FLAGS% /DLTVOX_MINI_RESIDUAL03=1"
cl %FLAGS% /std:c++17 /c %SRC%\normalize.cpp
if errorlevel 1 exit /b 1
cl %FLAGS% /std:c11 /c %SRC%\frontend.c %SRC%\s64_flash.c %SRC%\ltg2p.c
if errorlevel 1 exit /b 1
set "INPUTS=%SRC%\tts.c %SRC%\neural.c %SRC%\vocoder.c ..\tests\host.c normalize.obj frontend.obj s64_flash.obj ltg2p.obj"
cl %FLAGS% /std:c11 /LD %INPUTS% /link /OUT:quick.dll
if errorlevel 1 exit /b 1
