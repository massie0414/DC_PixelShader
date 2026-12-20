@echo off
setlocal
cd /d "%~dp0"
set "SDK=C:\DreamSDK"
if not exist "%SDK%\usr\bin\bash.exe" (
    echo DreamSDK was not found at %SDK%.
    exit /b 1
)
set "PATH=%SDK%\usr\bin;%SDK%\mingw64\bin;%PATH%"
"%SDK%\usr\bin\bash.exe" --noprofile --norc -c "export PATH=/opt/toolchains/dc/kos/utils/build_wrappers:$PATH && source /opt/toolchains/dc/kos/environ.sh && make -j2 cdi"
exit /b %ERRORLEVEL%
