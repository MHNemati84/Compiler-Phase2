# Build and test B-Minor on Windows without Make.
# Run from any directory: powershell -ExecutionPolicy Bypass -File scripts/build-and-test.ps1
$ErrorActionPreference = 'Stop'
$projectRoot = Split-Path -Parent $PSScriptRoot

Push-Location $projectRoot
try {
    $compiler = Get-Command g++ -ErrorAction SilentlyContinue
    if (-not $compiler) {
        throw "g++ was not found. Install MSYS2 UCRT64 GCC and add its bin directory to PATH."
    }

    $python = Get-Command python -ErrorAction SilentlyContinue
    if (-not $python) {
        throw "Python was not found in PATH. Install Python 3 and retry."
    }

    $sources = @(Get-ChildItem -Path (Join-Path $projectRoot 'src') -Filter '*.cpp' -File |
        Sort-Object Name | ForEach-Object { $_.FullName })
    if ($sources.Count -eq 0) {
        throw "No C++ source files were found in src/."
    }

    $buildDir = Join-Path $projectRoot 'build'
    New-Item -ItemType Directory -Path $buildDir -Force | Out-Null
    $binary = Join-Path $buildDir 'bminor.exe'

    Write-Host '[1/2] Building bminor.exe (C++17)...'
    & $compiler.Source '-std=c++17' '-Wall' '-Wextra' '-pedantic' '-Iinclude' @sources '-o' $binary
    if ($LASTEXITCODE -ne 0) {
        throw "Compilation failed (exit code $LASTEXITCODE). Tests were not run."
    }

    Write-Host '[2/2] Running Python CLI tests...'
    & $python.Source '-m' 'unittest' 'discover' '-s' 'tests' '-v'
    if ($LASTEXITCODE -ne 0) {
        throw "Tests failed (exit code $LASTEXITCODE)."
    }

    Write-Host 'Build and tests succeeded.'
}
finally {
    Pop-Location
}
