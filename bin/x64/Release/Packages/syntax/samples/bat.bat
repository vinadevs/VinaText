@echo off
REM Batch sample
set NAME=World
if "%NAME%"=="World" (
  echo Hello %NAME%
) else (
  goto :end
)
:end
