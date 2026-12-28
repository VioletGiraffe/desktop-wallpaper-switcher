@echo off
:: Starts build.ps1, which holds the logic. A .ps1 cannot be run directly under the default execution policy.
:: Usage: build.bat [-Configuration debug] [-Rebuild]
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0build.ps1" %*
