# Builds the x64 app with the latest installed MSVC. The executable lands in bin\<configuration>.
# Exit code: 1 on a build failure, 2 when the environment is incomplete (see environment.ps1).

[CmdletBinding(PositionalBinding = $false)]
param(
	[ValidateSet('release', 'debug')]
	[string]$Configuration = 'release',

	[switch]$Rebuild
)

try { . (Join-Path $PSScriptRoot 'environment.ps1') } catch { [Console]::Error.WriteLine($_.Exception.Message); exit 2 }

Invoke-ProjectBuild 'WallpaperShuffler' $Configuration -Rebuild:$Rebuild
exit 0
