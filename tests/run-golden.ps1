$ErrorActionPreference = 'Stop'

function Normalize-Text([string]$Path) {
    if (-not (Test-Path -LiteralPath $Path)) { return '' }
    $text = [System.IO.File]::ReadAllText($Path)
    return $text -replace "`r`n", "`n"
}

Push-Location (Join-Path $PSScriptRoot '..')
$temp = Join-Path ([System.IO.Path]::GetTempPath()) ("bugzero-golden-" + [guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $temp | Out-Null
try {
    $compiler = (Resolve-Path '.\bugzero.exe').Path
    $expectedDir = Join-Path $PSScriptRoot 'golden\expected'
    $casesPath = Join-Path $PSScriptRoot 'golden\cases.txt'
    $failures = 0
    $casesSeen = 0

    foreach ($line in Get-Content -LiteralPath $casesPath) {
        if ([string]::IsNullOrWhiteSpace($line) -or $line.StartsWith('#')) { continue }
        $casesSeen += 1
        $parts = $line.Split('|')
        if ($parts.Count -ne 3 -and $parts.Count -ne 4) { throw "Bad golden case line: $line" }

        $name = $parts[0]
        $mode = $parts[1]
        $source = $parts[2]
        $stdinPath = if ($parts.Count -eq 4) { $parts[3] } else { '' }

        if (-not [string]::IsNullOrEmpty($stdinPath) -and
            -not (Test-Path -LiteralPath $stdinPath -PathType Leaf)) {
            Write-Host "FAIL $name`: missing stdin file $stdinPath"
            $failures += 1
            continue
        }

        switch ($mode) {
            'run' { $arguments = @($source) }
            'tokens' { $arguments = @('--tokens', $source) }
            'bytecode' { $arguments = @('--dump-bytecode', $source) }
            'bytecode-unopt' { $arguments = @('--dump-unoptimized-bytecode', $source) }
            'ast' { $arguments = @('--dump-ast', $source) }
            'ir' { $arguments = @('--dump-ir', $source) }
            'opt-ir' { $arguments = @('--dump-optimized-ir', $source) }
            default { throw "Unknown golden mode <$mode> for $name" }
        }

        $stdoutPath = Join-Path $temp "$name.stdout"
        $stderrPath = Join-Path $temp "$name.stderr"
        $startParams = @{
            FilePath = $compiler
            ArgumentList = $arguments
            NoNewWindow = $true
            Wait = $true
            PassThru = $true
            RedirectStandardOutput = $stdoutPath
            RedirectStandardError = $stderrPath
        }
        if (-not [string]::IsNullOrEmpty($stdinPath)) {
            $startParams.RedirectStandardInput = (Resolve-Path -LiteralPath $stdinPath).Path
        }
        $process = Start-Process @startParams

        $ok = $true
        foreach ($stream in @('stdout', 'stderr')) {
            $actualPath = if ($stream -eq 'stdout') { $stdoutPath } else { $stderrPath }
            $expectedPath = Join-Path $expectedDir "$name.$stream"
            if (-not (Test-Path -LiteralPath $expectedPath)) {
                Write-Host "FAIL $name`: missing $expectedPath"
                $ok = $false
                continue
            }
            $actual = Normalize-Text $actualPath
            $expected = Normalize-Text $expectedPath
            if ($actual -cne $expected) {
                Write-Host "FAIL $name`: $stream differs"
                Write-Host "  expected: <$expected>"
                Write-Host "  actual:   <$actual>"
                $ok = $false
            }
        }

        $exitPath = Join-Path $expectedDir "$name.exit"
        if (-not (Test-Path -LiteralPath $exitPath)) {
            Write-Host "FAIL $name`: missing $exitPath"
            $ok = $false
        }
        else {
            $expectedStatus = (Normalize-Text $exitPath).TrimEnd("`n")
            $actualStatus = "$($process.ExitCode)"
            if ($actualStatus -cne $expectedStatus) {
                Write-Host "FAIL $name`: expected exit $expectedStatus, got $actualStatus"
                $ok = $false
            }
        }

        if ($ok) {
            Write-Host "PASS $name"
        }
        else {
            $failures += 1
        }
    }

    if ($casesSeen -eq 0) { throw "No golden cases found in $casesPath" }
    if ($failures -ne 0) { throw "$failures golden check(s) failed." }
    Write-Host 'All golden checks passed.'
}
finally {
    Pop-Location
    Remove-Item -LiteralPath $temp -Recurse -Force -ErrorAction SilentlyContinue
}
