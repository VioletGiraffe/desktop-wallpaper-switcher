# Builds the app, collects it with its Qt and Visual C++ runtime in binaries\, and packs that into WallpaperShuffler.exe here.
# Requires Inno Setup 6. Exit code: 1 on a failure, 2 when the environment is incomplete (see scripts\environment.ps1).

[CmdletBinding(PositionalBinding = $false)]
param(
	# Packs the app that is already built
	[switch]$NoBuild
)

try { . (Join-Path $PSScriptRoot '..\scripts\environment.ps1') } catch { [Console]::Error.WriteLine($_.Exception.Message); exit 2 }

$iscc = Join-Path ${env:ProgramFiles(x86)} 'Inno Setup 6\ISCC.exe'
if (-not (Test-Path $iscc)) { [Console]::Error.WriteLine("Inno Setup 6 was not found: `"$iscc`"."); exit 2 }

if (-not $NoBuild)
{
	& (Join-Path $PSScriptRoot '..\scripts\build.ps1') -Configuration release
	if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
}

$executable = Join-Path $PSScriptRoot '..\bin\release\WallpaperShuffler.exe'
if (-not (Test-Path $executable)) { [Console]::Error.WriteLine("Not built: `"$executable`""); exit 1 }

$binaries = Join-Path $PSScriptRoot 'binaries'
if (Test-Path $binaries) { Remove-Item $binaries -Recurse -Force }
New-Item -ItemType Directory $binaries | Out-Null
Copy-Item $executable $binaries

windeployqt --release --no-translations --no-system-d3d-compiler --no-system-dxc-compiler --no-opengl-sw --skip-plugin-types networkinformation,tls,styles (Join-Path $binaries 'WallpaperShuffler.exe')
if ($LASTEXITCODE -ne 0) { exit 1 }

& $iscc (Join-Path $PSScriptRoot 'setup.iss')
if ($LASTEXITCODE -ne 0) { exit 1 }
exit 0
