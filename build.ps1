[CmdletBinding()]
param(
    [ValidateSet('arm64','x64','both')][string]$Target='both',
    [string]$CompilerBin,
    [switch]$FetchToolchain,
    [switch]$Test,
    [switch]$Live
)
$ErrorActionPreference='Stop'
$root=$PSScriptRoot
$cpu=[System.Runtime.InteropServices.RuntimeInformation]::OSArchitecture.ToString()
$hostArch=if ($cpu -eq 'Arm64') {'aarch64'} else {'x86_64'}
$cache=Join-Path $env:TEMP 'cosynapse-build'
$package="llvm-mingw-20261215-ucrt-$hostArch"
if (!$CompilerBin) { $CompilerBin=Join-Path $cache "$package\bin" }
if (!(Test-Path -LiteralPath (Join-Path $CompilerBin 'clang++.exe'))) {
    if (!$FetchToolchain) { throw 'Set -CompilerBin to the LLVM-MinGW bin directory or use -FetchToolchain.' }
    $expected=@{
        aarch64='229e7ee3a76c1a8a1814691508bbd1671976262f7b63b9c260aeac3bad047bc6'
        x86_64='3a8a99a53ba23f48e8f9c41214e3170a97aeb1b0b7d9dd2eb4e2c514669a2797'
    }
    New-Item -ItemType Directory -Force $cache | Out-Null
    $zip=Join-Path $cache "$package.zip"
    Invoke-WebRequest "https://github.com/mstorsjo/llvm-mingw/releases/download/20261215/$package.zip" -OutFile $zip
    if ((Get-FileHash -LiteralPath $zip).Hash -ne $expected[$hostArch]) { throw 'Toolchain hash mismatch.' }
    tar.exe -xf $zip -C $cache
    if ($LASTEXITCODE) { throw 'Toolchain extraction failed.' }
}
$oldPath=$env:PATH
$env:PATH="$CompilerBin;$oldPath"
$work=Join-Path $root 'build'
New-Item -ItemType Directory -Force $work | Out-Null
Push-Location $root
try {
    & "$root\assets\icon.ps1" -Destination "$work\pro-type-lite.ico"
    $architectures=if ($Target -eq 'both') { @('arm64','x64') } else { @($Target) }
    foreach ($arch in $architectures) {
        $prefix=if ($arch -eq 'arm64') { 'aarch64' } else { 'x86_64' }
        $compiler=Join-Path $CompilerBin "$prefix-w64-mingw32-clang++.exe"
        $rc=Join-Path $CompilerBin "$prefix-w64-mingw32-windres.exe"
        $out=Join-Path $root "dist\$arch"
        New-Item -ItemType Directory -Force $out | Out-Null
        $res="$work\app-$arch.o"
        & $rc -I src -I build -I assets src/app.rc -O coff -o $res
        if ($LASTEXITCODE) { throw "Resource compilation failed on $arch." }
        $flags=@('-std=c++20','-DWIN32_LEAN_AND_MEAN','-DNOMINMAX','-DUNICODE','-D_UNICODE',
            '-D_WIN32_WINNT=0x0A00','-Isrc','-static','-Wall','-Wextra','-Werror','-lhid','-lcfgmgr32',
            '-lshell32','-lole32','-luuid','-luser32','-lgdi32','-ldwmapi','-ld2d1','-ldwrite','-ladvapi32')
        & $compiler src/main.cpp $res @flags -municode -mwindows -Os -s -o "$out\ProTypeLite.exe"
        if ($LASTEXITCODE) { throw "Compilation failed on $arch." }
        Copy-Item -LiteralPath 'assets\Inter\LICENSE.txt' -Destination "$out\Inter-LICENSE.txt"
        Copy-Item -LiteralPath 'assets\TitilliumWeb\OFL.txt' -Destination "$out\TitilliumWeb-OFL.txt"
        Write-Host "Built $out\ProTypeLite.exe"
        if ($Test -or $Live) {
            if ($prefix -eq 'aarch64' -and $cpu -ne 'Arm64') { continue }
            foreach ($testName in @('core','view')) {
                $exe="$work\$testName-$arch.exe"
                & $compiler "tests/$testName.cpp" $res @flags -o $exe
                if ($LASTEXITCODE) { throw "Could not compile $testName." }
                Push-Location $work
                try {
                    if ($Live) { & $exe --live } else { & $exe }
                    if ($LASTEXITCODE) { throw "$testName failed on $arch." }
                } finally { Pop-Location }
            }
        }
    }
} finally {
    $env:PATH=$oldPath
    Pop-Location
}
