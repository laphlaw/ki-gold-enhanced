@echo off
"%~dp0python\python.exe" -X utf8 -B -u "%~dp0cli.py" %*
exit /b %errorlevel%
