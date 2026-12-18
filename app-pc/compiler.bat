@echo off
cd /d "%~dp0"
set "CSC=%WINDIR%\Microsoft.NET\Framework64\v4.0.30319\csc.exe"
if not exist "%CSC%" set "CSC=%WINDIR%\Microsoft.NET\Framework\v4.0.30319\csc.exe"
"%CSC%" /nologo /codepage:65001 /target:winexe /optimize+ /win32icon:app.ico /out:RLBridge.exe /r:System.Web.Extensions.dll RLBridge.cs
if errorlevel 1 (echo Echec de la compilation.) else (echo RLBridge.exe est pret.)
pause
