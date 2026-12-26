@echo off
setlocal EnableExtensions DisableDelayedExpansion
title Cai MTVI 1.0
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
echo Cai vao / Installing into: %M%
if not exist "%M%\ViceHook.dll" if not exist "%M%\..\ViceHook.dll" echo Luu y: khong thay ViceHook.dll trong thu muc nay. / Note: no ViceHook.dll in this folder.
if exist "%M%\WheelBridge.asi" echo Luu y: ban dang co Wheel Bridge. Chi nen bat mot trong hai. / Note: Wheel Bridge is installed too. Use only one of them.
if not exist "%B%\" mkdir "%B%"
if not exist "%B%\" ( echo LOI: khong ghi duoc vao thu muc game. / ERROR: cannot write to the game folder. & goto stop )
set "OLD="
if exist "%M%\MT6.asi" set "OLD=%M%\MT6.asi"
if exist "%M%\MTVI.asi" set "OLD=%M%\MTVI.asi"
if not defined OLD goto copy
set "VER="
if exist "%A%\ban_dang_cai.txt" set /p VER=<"%A%\ban_dang_cai.txt"
if "%VER%"=="1.0" goto copy
copy /y "%OLD%" "%B%\MTVI_truoc.bak" >nul
if errorlevel 1 ( echo LOI: khong sao luu duoc nen khong cai. / ERROR: backup failed, nothing was changed. & goto stop )
if exist "%A%\mt6.ini" copy /y "%A%\mt6.ini" "%B%\mt6_truoc.ini" >nul
:copy
copy /y "%HERE%files\MTVI.asi" "%M%\MTVI.asi" >nul
if errorlevel 1 ( echo LOI: khong chep duoc MTVI.asi. / ERROR: could not copy MTVI.asi. & goto stop )
if exist "%M%\MT6.asi" del /q "%M%\MT6.asi"
>"%A%\ban_dang_cai.txt" echo 1.0
xcopy "%HERE%files\skins" "%A%\skins\" /e /i /y /q >nul
if errorlevel 1 ( echo LOI: khong chep duoc mat dong ho. / ERROR: could not copy the gauge skins. & goto stop )
echo.
echo XONG. Vao game bam End de mo (VODKA: Page Down) bang MTVI. / DONE. In game, press End to open (VODKA: Page Down) the MTVI panel.
echo Cai dat cu cua ban, neu co, duoc giu nguyen. / Your old settings, if any, are kept.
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
