param([string]$Compiler = "g++")

$ErrorActionPreference = "Stop"
$compilerPath = (Get-Command $Compiler -CommandType Application).Source
$savedPath = $env:Path
Push-Location $PSScriptRoot
try {
    $env:Path = "$(Split-Path $compilerPath);$savedPath"
    New-Item -ItemType Directory -Force build | Out-Null
    $flags = @("-std=c++20", "-O3", "-ffp-contract=off", "-Wall", "-Wextra", "-pedantic")
    & $compilerPath @flags -mavx2 -c simd.cpp -o build/avx2.o
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
    & $compilerPath @flags -mavx512f -mavx2 -c simd.cpp -o build/avx512.o
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
    & $compilerPath @flags -static main.cpp build/avx2.o build/avx512.o -o build/terrain.exe
    exit $LASTEXITCODE
} finally {
    $env:Path = $savedPath
    Pop-Location
}
