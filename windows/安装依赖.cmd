@echo off
rem NOTE: keep this file ASCII-only. cmd.exe mis-parses batch files that contain
rem UTF-8 Chinese text (multibyte bytes can swallow the next ASCII character, so
rem quotes and parentheses break). The launcher script in this folder is ASCII for
rem the same reason.
cd /d "%~dp0.."

echo ============================================================
echo  RCPSP Web - dependency installer
echo  Required : SQLAlchemy  (run history + test center database)
echo  Optional : OR-Tools    (only for the CP-SAT exact solver;
echo            the other 15 algorithms use the standard library)
echo ============================================================

if exist ".venv\Scripts\python.exe" goto install
echo.
echo [1/3] Creating virtual environment .venv ...
where python >nul 2>nul
if errorlevel 1 (
  py -3 -m venv .venv
) else (
  python -m venv .venv
)
if not exist ".venv\Scripts\python.exe" (
  echo FAILED: .venv was not created. Install Python 3.10 or newer first.
  pause
  exit /b 1
)
goto install

:install
echo.
echo [2/3] Upgrading pip - mirror comes from .venv\pip.ini ...
".venv\Scripts\python.exe" -m pip install --upgrade pip
if errorlevel 1 echo pip upgrade failed, continuing with the bundled pip.

echo.
echo [3/3] Installing requirements.txt ...
".venv\Scripts\python.exe" -m pip install -r requirements.txt
if errorlevel 1 (
  echo.
  echo FAILED. Try another mirror manually, for example Aliyun:
  echo   ".venv\Scripts\python.exe" -m pip install -r requirements.txt -i https://mirrors.aliyun.com/pypi/simple/
  pause
  exit /b 1
)

echo.
echo Done. Start the app with the launcher in this folder.
echo Optional: index the PSPLIB dataset into the database with
echo   ".venv\Scripts\python.exe" -m rcpsp.db.migrate
pause
