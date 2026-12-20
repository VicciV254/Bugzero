$ErrorActionPreference = 'Stop'

$flexCommand = Get-Command flex -ErrorAction SilentlyContinue
if (-not $flexCommand) { $flexCommand = Get-Command win_flex -ErrorAction SilentlyContinue }
if (-not $flexCommand) {
    throw 'Flex was not found. Install Flex (or win_flex) and add it to PATH.'
}

$compilerCommand = Get-Command gcc -ErrorAction SilentlyContinue
if (-not $compilerCommand) { $compilerCommand = Get-Command clang -ErrorAction SilentlyContinue }
if (-not $compilerCommand) { $compilerCommand = Get-Command cc -ErrorAction SilentlyContinue }
if (-not $compilerCommand) {
    throw 'A C11 compiler (gcc, clang, or cc) was not found. Install one and add it to PATH.'
}

Push-Location $PSScriptRoot
try {
    & $flexCommand.Source -o scanner.c lexer.l
    if ($LASTEXITCODE -ne 0) { throw "Flex failed with exit code $LASTEXITCODE" }

    & $compilerCommand.Source -std=c11 -Wall -Wextra -Wpedantic compiler.c ast.c eval.c value.c ir.c icg.c opt.c codegen.c scanner.c -o bugzero.exe
    if ($LASTEXITCODE -ne 0) { throw "C compilation failed with exit code $LASTEXITCODE" }
    Write-Host 'Built bugzero.exe and regenerated scanner.c.'
}
finally {
    Pop-Location
}
