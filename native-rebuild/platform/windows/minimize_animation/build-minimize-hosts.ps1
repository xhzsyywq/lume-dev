param(
    [Parameter(Mandatory=$true)][string]$OutputDirectory,
    [ValidateSet('32','64','Both')][string]$Architecture = 'Both',
    [switch]$IncludeVerification
)
$ErrorActionPreference = 'Stop'
$output = [IO.Path]::GetFullPath($OutputDirectory)
$source = $PSScriptRoot
if ($output.Contains('"') -or $source.Contains('"')) { throw 'Build paths cannot contain double quotes.' }
New-Item -ItemType Directory -Force -Path $output | Out-Null
$vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
$install = if (Test-Path -LiteralPath $vswhere) {
    & $vswhere -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
}
if (-not $install -and (Test-Path -LiteralPath 'C:\BuildTools\VC\Auxiliary\Build\vcvarsall.bat')) {
    $install = 'C:\BuildTools'
}
$vcvars = Join-Path $install 'VC\Auxiliary\Build\vcvarsall.bat'
if (-not (Test-Path -LiteralPath $vcvars)) { throw 'Existing MSVC x86/x64 build tools are required; this script does not install them.' }
# vcvarsall.bat locates the toolset through reg.exe. On a machine where that is not
# available (locked-down shell, sandbox, stripped registry access) the caller can
# pre-arrange the compiler environment and set LUME_MINIMIZE_DIRECT=1 to skip it;
# the same cmake command then runs against the environment as-is.
$direct = $env:LUME_MINIMIZE_DIRECT -eq '1'
$bitsList = if ($Architecture -eq 'Both') { @('32','64') } else { @($Architecture) }
foreach ($bits in $bitsList) {
    $build = Join-Path $output "minimize-host-build-$bits"
    $buildLog = Join-Path $output "minimize-host-build-$bits.log"
    $machine = if ($bits -eq '32') { 'x86' } else { 'x64' }
    $testing = if ($IncludeVerification) { 'ON' } else { 'OFF' }
    $targets = if ($IncludeVerification) { 'LumeMinimizeHost lume-minimize-animation-runtime-test' } else { 'LumeMinimizeHost' }
    $prefix = if ($direct) {
        # Point the compiler at the requested architecture instead of asking vcvars.
        $toolset = Get-ChildItem -LiteralPath (Join-Path $install 'VC\Tools\MSVC') -Directory |
            Sort-Object Name | Select-Object -Last 1
        $archPath = if ($bits -eq '32') { 'Hostx64\x86' } else { 'Hostx64\x64' }
        $arch = if ($bits -eq '32') { 'x86' } else { 'x64' }
        $env:PATH = (Join-Path $toolset.FullName "bin\$archPath") + ';' + $env:PATH
        if ($env:LUME_WINSDK_ROOT -and $env:LUME_WINSDK_VER) {
            $include = Join-Path $env:LUME_WINSDK_ROOT "Include\$($env:LUME_WINSDK_VER)"
            $library = Join-Path $env:LUME_WINSDK_ROOT "Lib\$($env:LUME_WINSDK_VER)"
            $env:INCLUDE = "$($toolset.FullName)\include;$include\ucrt;$include\shared;$include\um;$include\winrt"
            $env:LIB = "$($toolset.FullName)\lib\$arch;$library\ucrt\$arch;$library\um\$arch"
            $env:PATH = (Join-Path $env:LUME_WINSDK_ROOT "bin\$($env:LUME_WINSDK_VER)\$arch") + ';' + $env:PATH
        }
        'set "VSLANG=1033" && '
    } else {
        'call "{0}" {1} >nul && set "VSLANG=1033" && ' -f $vcvars,$machine
    }
    $command = $prefix + ('cmake -S "{0}" -B "{1}" -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_CXX_COMPILER=cl -DBUILD_TESTING={2} && cmake --build "{1}" --target {3} --parallel 2' -f $source,$build,$testing,$targets)
    & $env:COMSPEC /d /s /c $command *> $buildLog
    if ($LASTEXITCODE -ne 0) {
        Get-Content -LiteralPath $buildLog -Tail 50
        throw "Minimize animation $bits-bit build failed. Full log: $buildLog"
    }
    foreach ($file in @("LumeMinimizeHost$bits.exe","LumeMinimizeHook$bits.dll")) {
        $built = Join-Path $build $file
        if (-not (Test-Path -LiteralPath $built -PathType Leaf)) { throw "Missing build output: $built" }
        Copy-Item -LiteralPath $built -Destination (Join-Path $output $file) -Force
    }
    if ($IncludeVerification) {
        Copy-Item -LiteralPath (Join-Path $build 'lume-minimize-animation-runtime-test.exe') `
            -Destination (Join-Path $output "minimize-runtime-test$bits.exe") -Force
    }
    Write-Host "Built minimize animation $bits-bit Host/Hook. Log: $buildLog"
}
Copy-Item -LiteralPath (Join-Path $source 'NOTICE.md') -Destination (Join-Path $output 'LumeMinimize.NOTICE.md') -Force
Copy-Item -LiteralPath (Join-Path $source 'SOURCES.md') -Destination (Join-Path $output 'LumeMinimize.SOURCES.md') -Force
