# Builds spiffyTuner for 64-bit Windows, and a zip of it that needs nothing
# installed.
#
#   powershell -ExecutionPolicy Bypass -File packaging\windows\make-zip.ps1 [output folder]
#
# The output folder is build-windows unless given. Needs Git, CMake 3.21 and
# Visual Studio 2022 17.14 with its C++ tools.
param([string]$Out = '')
$ErrorActionPreference = 'Stop'

$root = (Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path
$work = Join-Path $root 'build-windows'
if (-not $Out) { $Out = $work }
New-Item -ItemType Directory -Force $work, $Out | Out-Null
$Out = (Resolve-Path $Out).Path

cmake -S $root -B $work -A x64
if ($LASTEXITCODE) { throw 'CMake could not set up the build' }
cmake --build $work --config Release --parallel
if ($LASTEXITCODE) { throw 'The build failed' }

# Nothing outside Windows itself may be needed. The C++ runtime is often in
# System32 as well, but only where some other program has put it.
$built = Join-Path $work 'app\Release'
$program = Join-Path $built 'spiffyTuner.exe'
$vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
$dumpbin = & $vswhere -latest -products * -find 'VC\Tools\MSVC\*\bin\Hostx64\x64\dumpbin.exe' | Select-Object -Last 1
if (-not $dumpbin) { throw 'dumpbin, of the C++ tools, was not found' }
$needs = & $dumpbin /nologo /dependents $program |
   ForEach-Object { if ($_ -match '^\s+(\S+\.dll)\s*$') { $Matches[1] } }
if (-not $needs) { throw 'Could not read which libraries the program needs' }
$foreign = $needs | Where-Object {
   $_ -match '^(vcruntime|msvcp|msvcr|concrt|vcomp|mfc|ucrtbased)' -or
   ($_ -notmatch '^api-ms-win-' -and -not (Test-Path (Join-Path $env:SystemRoot "System32\$_")))
}
if ($foreign) { throw "The program needs these, which other PCs may not have: $($foreign -join ', ')" }

$version = [regex]::Match((Get-Content -Raw (Join-Path $root 'CMakeLists.txt')),
   'project\(spiffyTuner VERSION ([0-9.]+)').Groups[1].Value
if (-not $version) { throw 'No version in CMakeLists.txt' }

$stage = Join-Path $work 'package'
$folder = Join-Path $stage 'spiffyTuner'
if (Test-Path $stage) { Remove-Item -Recurse -Force $stage }
$licences = Join-Path $folder 'Licences'
New-Item -ItemType Directory $licences | Out-Null
Copy-Item $program $folder
Copy-Item -Recurse (Join-Path $built 'resources') $folder

# The licences of what is linked in
$deps = Join-Path $work '_deps'
$elements = Join-Path $deps 'cycfi_elements-src'
$texts = [ordered]@{
   'spiffyTuner'                   = Join-Path $root 'LICENSE'
   'Cycfi Q, Elements and Artist'  = Join-Path $deps 'q-src\LICENSE'
   'RtAudio'                       = Join-Path $deps 'rtaudio-src\LICENSE'
   'Quill'                         = Join-Path $deps 'quill-src\LICENSE'
   'Asio'                          = Join-Path $deps 'asio-src\asio\LICENSE_1_0.txt'
   'libunibreak'                   = Join-Path $elements 'lib\artist\lib\external\libunibreak\LICENCE'
   'Open Sans'                     = Join-Path $elements 'resources\fonts\Licenses\OpneSans-OFL.txt'
   'Roboto'                        = Join-Path $elements 'resources\fonts\Licenses\RobotoMono-LICENSE.txt'
   'Icon font'                     = Join-Path $elements 'resources\fontello\LICENSE.txt'
}
foreach ($name in $texts.Keys) { Copy-Item $texts[$name] (Join-Path $licences "$name.txt") }

@"
spiffyTuner $version

Unpack the whole folder anywhere and run spiffyTuner.exe. Keep the resources
folder beside it. There is nothing to install.

If Windows says it protected your PC, choose More info, then Run anyway: the
program is not signed.

It starts on the input chosen in Windows' sound settings; the Input menu has
the others. If it hears nothing, allow desktop apps to use the microphone in
Settings, under Privacy, by which Windows means any input.

https://github.com/BaNavyBlue/spiffyTuner
"@ | Set-Content -Encoding ascii (Join-Path $folder 'Read me.txt')

$zip = Join-Path $Out "spiffyTuner-$version-windows.zip"
if (Test-Path $zip) { Remove-Item $zip }
Compress-Archive -Path $folder -DestinationPath $zip
Write-Output "It needs only: $($needs -join ', ')"
Get-FileHash -Algorithm SHA256 $zip | Format-List Path, Hash
