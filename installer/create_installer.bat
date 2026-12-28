@echo off
:: Starts create_installer.ps1, which holds the logic. A .ps1 cannot be run directly under the default execution policy.
:: Usage: create_installer.bat [-NoBuild]
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0create_installer.ps1" %*
