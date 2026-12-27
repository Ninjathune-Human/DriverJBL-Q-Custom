@echo off
rem build.cmd - compile les tests puis DriverJBL-Q-Custom.exe (MSVC). Code retour non nul a la premiere erreur.
setlocal
cd /d "%~dp0"

set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
rem Sur un poste ou VS est deja initialise (CI), cl est peut-etre deja dans le PATH.
if not exist "%VSWHERE%" (
    where cl >nul 2>nul && goto :compile
    echo vswhere.exe introuvable : Visual Studio n'est pas installe.
    exit /b 1
)
set "VSDIR="
for /f "usebackq delims=" %%i in (`"%VSWHERE%" -latest -property installationPath`) do set "VSDIR=%%i"
if not defined VSDIR (
    echo Aucune installation de Visual Studio trouvee.
    exit /b 1
)
call "%VSDIR%\VC\Auxiliary\Build\vcvars64.bat" >nul
if errorlevel 1 exit /b 1

:compile
rem Version compilee : la CI passe v1.1.<numero de run>, sinon v0.0.0.
if not defined APP_VERSION set "APP_VERSION=v0.0.0"
cl /nologo /W4 /WX /I. tests\test_proto.c /Fe:tests\test_proto.exe /Fo:tests\
if errorlevel 1 exit /b 1
tests\test_proto.exe
if errorlevel 1 exit /b 1

rc /nologo /fo DriverJBL-Q-Custom.res DriverJBL-Q-Custom.rc
if errorlevel 1 exit /b 1

cl /nologo /O1 /MT /W4 /WX /I. /DAPP_VERSION=\"%APP_VERSION%\" DriverJBL-Q-Custom.c dongle.c update.c DriverJBL-Q-Custom.res /Fe:DriverJBL-Q-Custom.exe /Fo:.\ /link /MANIFEST:NO /SUBSYSTEM:WINDOWS user32.lib shell32.lib advapi32.lib hid.lib setupapi.lib winhttp.lib uxtheme.lib gdi32.lib
if errorlevel 1 exit /b 1

for %%f in (DriverJBL-Q-Custom.exe) do echo DriverJBL-Q-Custom.exe %APP_VERSION% : %%~zf octets

if not defined CI pause
exit /b 0
