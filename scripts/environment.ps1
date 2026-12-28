# Dot-sourced by build.ps1, run_tests.ps1 and create_installer.ps1. Puts the Qt kit's bin directory on PATH and the x64 MSVC environment in place,
# and sets:
#   $repositoryRoot - this checkout
# Throws when the kit or Visual Studio is not found.
#
# The Qt kit comes from QT_ROOT_DIR, the directory holding bin\qmake.exe, or from a git-ignored local-env.ps1 beside this script that sets it.

$repositoryRoot = Split-Path $PSScriptRoot -Parent

$localEnvironment = Join-Path $PSScriptRoot 'local-env.ps1'
if (-not $env:QT_ROOT_DIR -and (Test-Path $localEnvironment)) { . $localEnvironment }
if (-not $env:QT_ROOT_DIR) { throw 'QT_ROOT_DIR is not set: set it to the x64 Qt 6 kit directory, or set it in scripts\local-env.ps1.' }
if (-not (Test-Path (Join-Path $env:QT_ROOT_DIR 'bin\qmake.exe'))) { throw "No qmake.exe under `"$env:QT_ROOT_DIR\bin`"." }
$env:PATH = (Join-Path $env:QT_ROOT_DIR 'bin') + ';' + $env:PATH

# Set by vcvars64.bat and the developer prompts. qmake generates projects for the architecture of the cl on PATH.
if ($env:VSCMD_ARG_TGT_ARCH -ne 'x64')
{
	$installerDirectory = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer'
	$vswhere = Join-Path $installerDirectory 'vswhere.exe'
	if (-not (Test-Path $vswhere)) { throw 'vswhere.exe was not found. Install Visual Studio with the C++ toolset.' }

	$visualStudio = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath |
		Select-Object -First 1
	if (-not $visualStudio) { throw 'No Visual Studio with the C++ toolset was found.' }

	# vcvars64.bat itself calls a bare vswhere.exe, which it expects on PATH
	$env:PATH += ';' + $installerDirectory
	# A child process's environment is not inherited back, so vcvars64.bat's is read out of cmd and imported
	$vcvars = Join-Path $visualStudio 'VC\Auxiliary\Build\vcvars64.bat'
	cmd /c "`"$vcvars`" >nul && set" | ForEach-Object {
		if ($_ -match '^([^=]+)=(.*)$') { Set-Item -Path "env:$($Matches[1])" -Value $Matches[2] }
	}
	if ($LASTEXITCODE -ne 0) { throw "`"$vcvars`" failed with exit code $LASTEXITCODE." }
}

# Builds a top-level .pro file, named without the extension. Exits with code 1 on a failure.
function Invoke-ProjectBuild([string]$project, [string]$configuration, [switch]$Rebuild)
{
	# A .qmake.stash pins the toolchain probed when it was written
	Get-ChildItem $repositoryRoot -Recurse -Force -File -Filter '.qmake.stash' | Remove-Item -Force

	Push-Location $repositoryRoot
	try
	{
		qmake -tp vc -r "$project.pro"
		if ($LASTEXITCODE -ne 0) { exit 1 }

		$target = if ($Rebuild) { 'Rebuild' } else { 'Build' }
		msbuild "$project.sln" "/t:$target" /nologo /m /v:minimal /clp:Summary "/p:Configuration=$configuration"
		if ($LASTEXITCODE -ne 0) { exit 1 }
	}
	finally { Pop-Location }
}
