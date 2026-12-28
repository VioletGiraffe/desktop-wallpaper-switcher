# Builds Tests.pro and runs WallpaperSwitcherTests. They neither change the desktop wallpaper nor show any window.
# Exit code: 1 on a build or test failure, 2 when the environment is incomplete (see environment.ps1).

# No positional binding: every parameter is named, so that a Catch2 test spec cannot bind to one by position
[CmdletBinding(PositionalBinding = $false)]
param(
	[ValidateSet('release', 'debug')]
	[string]$Configuration = 'release',

	# -BuildOnly builds without running; -NoBuild runs what is already built
	[switch]$BuildOnly,
	[switch]$NoBuild,

	# Arguments for WallpaperSwitcherTests, e.g. a Catch2 test spec
	[Parameter(ValueFromRemainingArguments)]
	[string[]]$TestArguments
)

try { . (Join-Path $PSScriptRoot 'environment.ps1') } catch { [Console]::Error.WriteLine($_.Exception.Message); exit 2 }

if (-not $NoBuild) { Invoke-ProjectBuild 'Tests' $Configuration }
if ($BuildOnly) { exit 0 }

$executable = Join-Path $repositoryRoot "bin\$Configuration\WallpaperSwitcherTests.exe"
if (-not (Test-Path $executable)) { [Console]::Error.WriteLine("Not built: `"$executable`""); exit 1 }

# --warn NoTests: a test spec that matches nothing would exit with 0 otherwise
& $executable @TestArguments --warn NoTests
if ($LASTEXITCODE -ne 0) { exit 1 }
exit 0
