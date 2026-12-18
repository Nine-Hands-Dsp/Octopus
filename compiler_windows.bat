@echo off
rem Compilation d'Octopus (VST3) sous Windows - NINE HANDS | DSP
rem Il faut Visual Studio 2022 (ou plus récent) avec "Développement Desktop en C++" (CMake est inclus).
setlocal
chcp 65001 >nul
cd /d "%~dp0"

set "CMAKE=cmake"
where cmake >nul 2>nul
if errorlevel 1 (
  set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
  if exist "%VSWHERE%" (
    for /f "usebackq delims=" %%i in (`"%VSWHERE%" -latest -products * -find Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe`) do set "CMAKE=%%i"
  )
)
"%CMAKE%" --version >nul 2>nul
if errorlevel 1 (
  echo.
  echo CMake est introuvable. Installe Visual Studio 2022 Community avec la charge de travail
  echo "Developpement Desktop en C++" ^(CMake est inclus^), puis relance ce fichier.
  pause
  exit /b 1
)

set "JUCEDIR=%~dp0JUCE"
set "JUCEDIR=%JUCEDIR:\=/%"

echo.
echo === Configuration (la premiere fois, cela prend une minute) ===
"%CMAKE%" -S . -B build -A x64 -DFETCHCONTENT_SOURCE_DIR_JUCE="%JUCEDIR%" -DFETCHCONTENT_FULLY_DISCONNECTED=ON
if errorlevel 1 goto :fail

echo.
echo === Compilation (5 a 15 minutes la premiere fois) ===
"%CMAKE%" --build build --config Release --parallel
if errorlevel 1 goto :fail

set "OUT=%~dp0build\Octopus_artefacts\Release\VST3\Octopus.vst3"
echo.
echo Compilation terminee : "%OUT%"
echo.
echo === Installation dans C:\Program Files\Common Files\VST3 ===
xcopy /E /I /Y /Q "%OUT%" "%CommonProgramFiles%\VST3\Octopus.vst3" >nul 2>nul
if errorlevel 1 (
  echo Copie impossible sans les droits administrateur.
  echo Relance ce fichier avec clic droit ^> "Executer en tant qu'administrateur",
  echo ou copie toi-meme le dossier Octopus.vst3 ci-dessus dans C:\Program Files\Common Files\VST3
) else (
  echo Octopus.vst3 installe. Ferme REAPER avant de compiler, puis rouvre-le.
)
pause
exit /b 0

:fail
echo.
echo La compilation a echoue : envoie-moi une capture des dernieres lignes ci-dessus.
pause
exit /b 1
