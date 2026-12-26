@echo off
setlocal EnableExtensions DisableDelayedExpansion
title Go MTVI
set "HERE=%~dp0"
set "N=0"
set "RUN="
if not exist "%HERE%files\MTVI.asi" (
  echo Hay giai nen het file zip ra truoc roi chay lai.
  echo Please extract the whole zip first, then run this again.
  goto stop
)
for %%P in (larp.exe larp-znver5.exe larp-launcher.exe hustler.exe tequila.exe tequila-launcher.exe LarpSandwich.exe vodka.exe vodka-launcher.exe game_scarlett_master.exe) do call :isrun "%%P"
if defined RUN goto running
if not "%~1"=="" call :try "%~1"
if not "%~1"=="" call :try "%~1\mods"
call :try "%HERE%..\mods"
call :try "%HERE%..\..\mods"
call :try "%HERE%.."
if not "%N%"=="0" goto pick
echo Dang tim game trong may, cho chut... / Looking for the game, please wait...
call :two "%LOCALAPPDATA%"
for %%u in (Desktop Downloads Documents) do call :three "%USERPROFILE%\%%u"
for %%D in (C D E F G H I J K L M N O P Q R S T U V W X Y Z) do call :drive "%%D:"
:pick
if "%N%"=="0" goto manual
echo.
for /l %%i in (1,1,%N%) do call echo   %%i. %%M%%i%%
echo.
if "%N%"=="1" ( set "K=1" & goto chosen )
set "K="
set /p "K=Go so cua ban muon chon roi Enter / Type a number and press Enter: "
if not defined K goto stop
set "OK="
for /l %%i in (1,1,%N%) do if "%K%"=="%%i" set "OK=1"
if not defined OK ( echo So khong dung. / No such number. & goto pick )
:chosen
call set "M=%%M%K%%%"
goto work
:manual
echo.
echo Khong thay game co ViceHook. MTVI can ViceHook, hay cai no truoc. Kerosene co hay khong deu duoc.
echo No game with ViceHook found. MTVI needs ViceHook, install it first. Kerosene is optional.
echo ViceHook: https://github.com/0x000NULL/vicehook/releases
echo.
echo Neu da cai roi: keo thu muc mods cua game tha vao file bat nay.
echo If you have it: drag the game's mods folder onto this bat file.
goto stop
:running
echo Tat game va launcher truoc roi chay lai. / Close the game and its launcher, then run this again.
goto stop
:work
set "A1=%M%\Kerosene\addons\martin.mt6"
set "A2=%M%\MTVI"
set "A=%A2%"
if exist "%M%\Kerosene.asi" set "A=%A1%"
if exist "%A2%\skins\" set "A=%A2%"
if exist "%A1%\skins\" set "A=%A1%"
if exist "%A2%\mt6.ini" set "A=%A2%"
if exist "%A1%\mt6.ini" set "A=%A1%"
set "B=%A%\backup"
echo Dang chon / Selected: %M%
echo.
echo   1. Go MTVI, giu lai cai dat / Remove MTVI, keep the settings
echo   2. Quay ve ban MTVI truoc / Go back to the previous MTVI
echo.
set "C="
set /p "C=Go 1 hoac 2 roi Enter / Type 1 or 2 and press Enter: "
if "%C%"=="1" goto remove
if "%C%"=="2" goto back
echo Khong lam gi ca. / Nothing was changed.
goto stop
:remove
if exist "%M%\MTVI.asi" del /q "%M%\MTVI.asi"
if exist "%A%\ban_dang_cai.txt" del /q "%A%\ban_dang_cai.txt"
if exist "%M%\MTVI.asi" ( echo LOI: khong xoa duoc. / ERROR: could not remove it. & goto stop )
echo XONG, da go MTVI. / DONE, MTVI is removed.
goto stop
:back
if not exist "%B%\MTVI_truoc.bak" ( echo Khong co ban truoc nao duoc luu. / No previous version was saved. & goto stop )
copy /y "%B%\MTVI_truoc.bak" "%M%\MTVI.asi" >nul
if errorlevel 1 ( echo LOI: khong chep duoc. / ERROR: could not copy. & goto stop )
if exist "%B%\mt6_truoc.ini" copy /y "%B%\mt6_truoc.ini" "%A%\mt6.ini" >nul
if exist "%A%\ban_dang_cai.txt" del /q "%A%\ban_dang_cai.txt"
echo XONG, da quay ve ban truoc. / DONE, the previous version is back.
goto stop

:stop
echo.
pause
exit /b
:drive
pushd "%~1\" 2>nul
if errorlevel 1 exit /b
if /i "%~1"=="%SystemDrive%" (
  for /d %%a in (*) do if /i not "%~1\%%a"=="%SystemRoot%" call :two "%~1\%%a"
) else (
  for /d %%a in (*) do call :three "%~1\%%a"
)
popd
exit /b
:three
call :two "%~1"
pushd "%~1\" 2>nul
if errorlevel 1 exit /b
for /d %%b in (*) do call :two "%~1\%%b"
popd
exit /b
:two
call :try "%~1\mods"
pushd "%~1\" 2>nul
if errorlevel 1 exit /b
for /d %%c in (*) do if exist "%~1\%%c\mods" call :try "%~1\%%c\mods"
popd
exit /b
:try
if not exist "%~f1\" exit /b
if not exist "%~f1\ViceHook.dll" if not exist "%~f1\..\ViceHook.dll" if not exist "%~f1\Kerosene.asi" if not exist "%~f1\MTVI.asi" exit /b
set "DUP="
for /l %%i in (1,1,%N%) do call :same "%~f1" %%i
if defined DUP exit /b
set /a N+=1
set "M%N%=%~f1"
exit /b
:same
call set "Q=%%M%2%%"
if /i "%Q%"=="%~1" set "DUP=1"
exit /b
:isrun
tasklist /fi "imagename eq %~1" 2>nul | findstr /i /c:"%~1" >nul
if not errorlevel 1 set "RUN=1"
exit /b
