@echo off
rem Keep this file ASCII-only: cmd.exe mis-parses UTF-8 Chinese inside .cmd files.
chcp 65001 >nul
cd /d "%~dp0.."
if exist ".venv\Scripts\python.exe" (
  ".venv\Scripts\python.exe" -m rcpsp.auth set-password
) else (
  where python >nul 2>nul
  if errorlevel 1 (
    py -3 -m rcpsp.auth set-password
  ) else (
    python -m rcpsp.auth set-password
  )
)
pause
