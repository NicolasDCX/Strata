# Builds the release preset and runs one test tier. Stops at the first failure.
#
#     .\scripts\test.ps1            # quick: unit tests minus the equivalence sweeps (~10 s with the build)
#     .\scripts\test.ps1 unit       # all unit tests (~20 s)
#     .\scripts\test.ps1 editor     # all unit tests + the correctness self-tests at the default level (~45 s)
#     .\scripts\test.ps1 editor -Scenario move,symmetry   # only these self-test scenarios after the unit tests
#     .\scripts\test.ps1 editor -Visible                  # show the self-test window on screen
#
# The self-tests run in the background (window just beyond the desktop edge,
# no focus, no taskbar button) and ignore real mouse and keyboard input, so the
# machine can be used while they run. Captures and reports go to
# selftest-output\<scenario>.
# Performance runs (--selftest-perf, 84M levels, se_bench) stay manual:
# see docs/Development.md, "Tests".
param(
    [ValidateSet('quick', 'unit', 'editor')]
    [string]$Tier = 'quick',
    [string[]]$Scenario = @('standard', 'symmetry', 'smooth', 'move', 'brow', 'clayfeel', 'matcap'),
    [switch]$Visible
)

$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
Push-Location $root
try {
    if (-not (Get-Command cmake -ErrorAction SilentlyContinue)) {
        . (Join-Path $PSScriptRoot 'env.ps1')
    }
    $clock = [Diagnostics.Stopwatch]::StartNew()

    cmake --build --preset release
    if ($LASTEXITCODE -ne 0) { throw 'build failed' }

    $preset = if ($Tier -eq 'quick') { 'release-quick' } else { 'release' }
    ctest --preset $preset
    if ($LASTEXITCODE -ne 0) { throw "ctest --preset $preset failed" }

    if ($Tier -eq 'editor') {
        $exe = Join-Path $root 'build\release\bin\SculptEngine.exe'
        $failed = @()
        foreach ($name in $Scenario) {
            $out = Join-Path $root "selftest-output\$name"
            $arguments = @('--selftest', $out)
            if ($name -ne 'standard') { $arguments += @('--selftest-scenario', $name) }
            if ($Visible) { $arguments += '--selftest-visible' }
            $run = [Diagnostics.Stopwatch]::StartNew()
            $process = Start-Process -FilePath $exe -ArgumentList $arguments -PassThru -Wait -NoNewWindow `
                -RedirectStandardOutput (Join-Path $env:TEMP "se-selftest-$name.out") `
                -RedirectStandardError (Join-Path $env:TEMP "se-selftest-$name.err")
            $result = if ($process.ExitCode -eq 0) { 'PASS' } else { 'FAIL' }
            Write-Host ("self-test {0,-10} {1}  {2:N1} s  ({3})" -f $name, $result, $run.Elapsed.TotalSeconds, $out)
            if ($process.ExitCode -ne 0) {
                $failed += $name
                Get-Content (Join-Path $out 'report.txt') -ErrorAction SilentlyContinue |
                    Select-String -Pattern '^\[FAIL\]' | ForEach-Object { Write-Host "    $($_.Line)" }
            }
        }
        if ($failed.Count -gt 0) { throw "self-test failed: $($failed -join ', ')" }
    }
    Write-Host ("tier '{0}' passed in {1:N1} s" -f $Tier, $clock.Elapsed.TotalSeconds)
}
finally {
    Pop-Location
}
