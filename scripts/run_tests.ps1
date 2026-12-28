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

	# Runs all tests in one process instead of two at the same time.
	# Not named -Serial: PowerShell would take Catch2's -s for its abbreviation.
	[switch]$NoSplit,

	# Arguments for WallpaperSwitcherTests, e.g. a Catch2 test spec. The tests then run in one process.
	[Parameter(ValueFromRemainingArguments)]
	[string[]]$TestArguments
)

try { . (Join-Path $PSScriptRoot 'environment.ps1') } catch { [Console]::Error.WriteLine($_.Exception.Message); exit 2 }

if (-not $NoBuild) { Invoke-ProjectBuild 'Tests' $Configuration }
if ($BuildOnly) { exit 0 }

$executable = Join-Path $repositoryRoot "bin\$Configuration\WallpaperSwitcherTests.exe"
if (-not (Test-Path $executable)) { [Console]::Error.WriteLine("Not built: `"$executable`""); exit 1 }

# --warn NoTests: a test spec or name that matches nothing would exit with 0 otherwise
if ($NoSplit -or $TestArguments)
{
	& $executable @TestArguments --warn NoTests
	if ($LASTEXITCODE -ne 0) { exit 1 }
	exit 0
}

$testNames = @(& $executable --list-test-names-only)
# Catch2 returns the number of tests it has listed
if ($LASTEXITCODE -ne $testNames.Count) { [Console]::Error.WriteLine("Listing the tests failed with exit code $LASTEXITCODE."); exit 1 }

# Every other test goes to the second process: neighbouring tests often take similarly long
$runs = foreach ($half in 0, 1)
{
	$files = Join-Path $repositoryRoot "build\$Configuration\tests_half$($half + 1)"
	$(for ($i = $half; $i -lt $testNames.Count; $i += 2) { $testNames[$i] }) | Set-Content "$files.txt" -Encoding Ascii

	$process = Start-Process $executable "--input-file `"$files.txt`" --warn NoTests" -NoNewWindow -PassThru `
		-RedirectStandardOutput "$files.out.log" -RedirectStandardError "$files.err.log"
	$null = $process.Handle # ExitCode stays empty unless the handle is read before the process ends
	[pscustomobject]@{ Process = $process; Files = $files }
}

$exitCode = 0
foreach ($run in $runs)
{
	$run.Process.WaitForExit()
	# The "Filters" line repeats the names of all tests in this half
	Get-Content "$($run.Files).out.log", "$($run.Files).err.log" | Where-Object { $_ -notlike 'Filters: *' }
	if ($run.Process.ExitCode -ne 0) { $exitCode = 1 }
}
exit $exitCode
