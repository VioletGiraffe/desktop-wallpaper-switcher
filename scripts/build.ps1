# Builds the x64 app with the latest installed MSVC. The executable lands in bin\<configuration>.
# Exit code: 1 on a build failure, 2 when the environment is incomplete (see environment.ps1).

[CmdletBinding(PositionalBinding = $false)]
param(
	[ValidateSet('release', 'debug')]
	[string]$Configuration = 'release',

	[switch]$Rebuild
)

try { . (Join-Path $PSScriptRoot 'environment.ps1') } catch { [Console]::Error.WriteLine($_.Exception.Message); exit 2 }

# A .qmake.stash pins the toolchain probed when it was written
Get-ChildItem $repositoryRoot -Recurse -Force -File -Filter '.qmake.stash' | Remove-Item -Force

Push-Location $repositoryRoot
try
{
	qmake -tp vc -r WallpaperSwitcher.pro
	if ($LASTEXITCODE -ne 0) { exit 1 }

	$target = if ($Rebuild) { 'Rebuild' } else { 'Build' }
	msbuild WallpaperSwitcher.sln "/t:$target" /nologo /m /v:minimal /clp:Summary "/p:Configuration=$Configuration"
	if ($LASTEXITCODE -ne 0) { exit 1 }
}
finally { Pop-Location }
exit 0
