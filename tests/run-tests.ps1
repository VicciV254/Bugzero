$ErrorActionPreference = 'Stop'
# PowerShell 7.3+ can promote native stderr to a terminating error. The
# negative cases intentionally write diagnostics to stderr, so capture them
# as text and assert on the native exit code below instead.
$PSNativeCommandUseErrorActionPreference = $false
Push-Location (Join-Path $PSScriptRoot '..')
try {
    if (-not (Test-Path -LiteralPath '.\bugzero.exe')) { & '.\build.ps1' }
    $compiler = (Resolve-Path '.\bugzero.exe').Path

    function Assert-ProgramOutput([string]$File, [string]$Expected) {
        $actualLines = @(& $compiler $File 2>&1 | ForEach-Object { "$($_)".TrimEnd("`r") })
        $actual = $actualLines -join "`n"
        $expectedOutput = $Expected -replace "`r`n", "`n"
        if ($LASTEXITCODE -ne 0 -or $actual -ne $expectedOutput) {
            throw "FAIL $File. Expected <$Expected>, got <$actual> (exit $LASTEXITCODE)."
        }
        Write-Host "PASS $File"
    }

    function Assert-ProgramError([string]$File, [string]$ExpectedText) {
        $previousErrorActionPreference = $ErrorActionPreference
        try {
            $ErrorActionPreference = 'Continue'
            $actual = (& $compiler $File 2>&1 | Out-String)
            $exitCode = $LASTEXITCODE
        }
        finally {
            $ErrorActionPreference = $previousErrorActionPreference
        }
        if ($exitCode -eq 0 -or $actual -notlike "*$ExpectedText*") {
            throw "FAIL $File. Expected an error containing <$ExpectedText>, got <$actual> (exit $exitCode)."
        }
        Write-Host "PASS $File (error detected)"
    }

    Assert-ProgramOutput '.\examples\counter.bg' '55'
    Assert-ProgramOutput '.\examples\branch.bg' '1'
    Assert-ProgramOutput '.\examples\arithmetic.bg' "13`n0"
    Assert-ProgramOutput '.\examples\comments.bg' '9'
    Assert-ProgramError '.\examples\divide_by_zero.bg' 'division by zero'
    Assert-ProgramError '.\examples\invalid_token.bg' 'unexpected character'
    Assert-ProgramError '.\examples\syntax_error.bg' 'syntax error'
    Assert-ProgramError '.\examples\undeclared.bg' 'not declared'
    Assert-ProgramError '.\examples\duplicate.bg' 'already declared'
    Assert-ProgramError '.\examples\integer_overflow.bg' 'overflow'
    Assert-ProgramError '.\examples\uninitialized.bg' 'read before its declaration runs'
    Assert-ProgramError '.\examples\integer_out_of_range.bg' 'outside the signed 64-bit range'
    Assert-ProgramError '.\examples\unterminated_comment.bg' 'unterminated block comment'

    $tokens = (& $compiler --tokens '.\examples\tokens.bg' | Out-String)
    if ($LASTEXITCODE -ne 0 -or $tokens -notmatch 'LET' -or $tokens -notmatch 'IDENTIFIER\s+answer' -or $tokens -notmatch 'EOF') {
        throw "FAIL token stream: $tokens"
    }
    Write-Host 'PASS token stream'

    $folded = (& $compiler '.\tests\golden\programs\arithmetic_fold.bg' | Out-String)
    $foldedExit = $LASTEXITCODE
    $unfolded = (& $compiler '.\tests\golden\programs\arithmetic_unfolded.bg' | Out-String)
    $unfoldedExit = $LASTEXITCODE
    if ($foldedExit -ne 0 -or $unfoldedExit -ne 0 -or $folded -cne $unfolded) {
        throw "FAIL folded/unfolded: folded <$folded> (exit $foldedExit), unfolded <$unfolded> (exit $unfoldedExit)"
    }
    Write-Host 'PASS folded output matches unfolded output'

    $irUnopt = (& $compiler --dump-ir '.\tests\golden\programs\arithmetic_fold.bg' | Out-String)
    if ($LASTEXITCODE -ne 0 -or $irUnopt -notmatch 't1 = 4 \+ 2' -or $irUnopt -notmatch 'result \(slot 0\) = t1' -or $irUnopt -notmatch 'print result \(slot 0\)') {
        throw "FAIL unoptimized IR stream: $irUnopt"
    }
    Write-Host 'PASS unoptimized IR stream'

    $irOpt = (& $compiler --dump-optimized-ir '.\tests\golden\programs\arithmetic_fold.bg' | Out-String)
    if ($LASTEXITCODE -ne 0 -or $irOpt -notmatch 'result \(slot 0\) = 6' -or $irOpt -notmatch 'print result \(slot 0\)') {
        throw "FAIL optimized IR stream: $irOpt"
    }
    Write-Host 'PASS optimized IR stream'

    $bytecodeOpt = (& $compiler --dump-bytecode '.\tests\golden\programs\arithmetic_fold.bg' | Out-String)
    if ($LASTEXITCODE -ne 0 -or $bytecodeOpt -notmatch 'PUSH\s+6') {
        throw "FAIL optimized bytecode output: $bytecodeOpt"
    }
    Write-Host 'PASS optimized bytecode output'

    $bytecodeUnopt = (& $compiler --dump-unoptimized-bytecode '.\tests\golden\programs\arithmetic_fold.bg' | Out-String)
    if ($LASTEXITCODE -ne 0 -or $bytecodeUnopt -notmatch 'PUSH\s+4' -or
        $bytecodeUnopt -notmatch 'PUSH\s+2' -or $bytecodeUnopt -notmatch 'ADD') {
        throw "FAIL unoptimized bytecode output: $bytecodeUnopt"
    }
    Write-Host 'PASS unoptimized bytecode output'

    & $compiler --dump-ir '.\examples\divide_by_zero.bg' | Out-Null
    if ($LASTEXITCODE -ne 0) { throw 'FAIL --dump-ir executed runtime-failing program' }
    & $compiler --dump-optimized-ir '.\examples\divide_by_zero.bg' | Out-Null
    if ($LASTEXITCODE -ne 0) { throw 'FAIL --dump-optimized-ir executed runtime-failing program' }
    & $compiler --dump-unoptimized-bytecode '.\examples\divide_by_zero.bg' | Out-Null
    if ($LASTEXITCODE -ne 0) { throw 'FAIL --dump-unoptimized-bytecode executed runtime-failing program' }
    Write-Host 'PASS IR inspection does not execute program'

    & $compiler --dump-ir '.\examples\undeclared.bg' 2>&1 | Out-Null
    if ($LASTEXITCODE -eq 0) { throw 'FAIL --dump-ir should fail on undeclared variable' }
    Write-Host 'PASS IR inspection rejects semantic errors'

    $testCompiler = Get-Command gcc -ErrorAction SilentlyContinue
    if (-not $testCompiler) { $testCompiler = Get-Command clang -ErrorAction SilentlyContinue }
    if (-not $testCompiler) { $testCompiler = Get-Command cc -ErrorAction SilentlyContinue }
    if (-not $testCompiler) {
        throw 'A C compiler (gcc, clang, or cc) is required to run IR validation tests.'
    }

    $irTestBin = Join-Path ([System.IO.Path]::GetTempPath()) "bugzero-ir-validation-$PID-$([guid]::NewGuid().ToString('N')).exe"
    try {
        & $testCompiler.Source -std=c11 -Wall -Wextra -Wpedantic '-I.' '.\tests\test-ir-validation.c' '.\ast.c' '.\eval.c' '.\value.c' '.\ir.c' '.\icg.c' '.\opt.c' '-o' $irTestBin
        if ($LASTEXITCODE -ne 0) { throw "IR validation test compilation failed with exit code $LASTEXITCODE" }

        & $irTestBin
        if ($LASTEXITCODE -ne 0) { throw "IR validation tests failed with exit code $LASTEXITCODE" }
    }
    finally {
        if (Test-Path -LiteralPath $irTestBin) {
            Remove-Item -LiteralPath $irTestBin -Force
        }
    }

    & (Join-Path $PSScriptRoot 'run-golden.ps1')
    Write-Host 'All Bugzero checks passed.'
}
finally {
    Pop-Location
}
