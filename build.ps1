param([string]$Compiler = "g++")

$ErrorActionPreference = "Stop"
Push-Location $PSScriptRoot
try {
    New-Item -ItemType Directory -Force build | Out-Null
    $flags = @("-std=c++20", "-O3", "-ffp-contract=off", "-Wall", "-Wextra", "-pedantic")
    & $Compiler @flags -mavx2 -c simd.cpp -o build/avx2.o
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
    & $Compiler @flags -mavx512f -mavx2 -c simd.cpp -o build/avx512.o
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
    & $Compiler @flags -static main.cpp build/avx2.o build/avx512.o -o build/terrain.exe
    exit $LASTEXITCODE
} finally {
    Pop-Location
}
