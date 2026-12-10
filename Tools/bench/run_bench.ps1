# Runs BakingLab in -bench mode and prints the reports.
# Profiles:
#   perf    - Sponza, 256 light map, 64x64 samples: measures bake wall clock time
#   quality - Box, 64 light map, 16x16 samples compared against the stored reference
#
# @SStudio paultang

param(
    [ValidateSet('perf', 'quality')]
    [string]$Profile = 'perf',

    [int]$Repeat = 3,

    [string]$Exe = 'G:\Work\BakingLab\BakingLab\Release\x64\BakingLab.exe',
    [string]$WorkDir = 'G:\Work\BakingLab\BakingLab',
    [string]$Ref = 'G:\Work\BakingLab\Tools\bench\ref_box_64_sg5.raw'
)

if ((Test-Path $Exe) -eq $false) {
    Write-Error "BakingLab.exe not found at $Exe"
    exit 1
}

if ($Profile -eq 'perf') {
    $benchArgs = @('-bench', '-scene=2', '-lightmap=256', '-samples=64')
}
else {
    if ((Test-Path $Ref) -eq $false) {
        Write-Error "Reference light map not found at $Ref"
        exit 1
    }
    $benchArgs = @('-bench', '-scene=0', '-lightmap=64', '-samples=16', "-ref=$Ref")
}

$logPath = Join-Path $env:TEMP 'bakinglab_bench.log'
$errPath = Join-Path $env:TEMP 'bakinglab_bench.err'

$seconds = @()
$relRmse = @()
$lowFreqRmse = @()

for ($i = 1; $i -le $Repeat; $i++) {
    $process = Start-Process -FilePath $Exe -ArgumentList $benchArgs -WorkingDirectory $WorkDir `
        -Wait -PassThru -RedirectStandardOutput $logPath -RedirectStandardError $errPath

    if ($process.ExitCode -ne 0) {
        Write-Warning "run $i exited with $($process.ExitCode)"
    }

    $lines = Get-Content $logPath
    $result = $lines | Select-String 'RESULT status=(\w+) seconds=([\d.]+)'
    if ($result) {
        $seconds += [double]$result.Matches[0].Groups[2].Value
        Write-Host ("run {0}: {1}" -f $i, $result.Matches[0].Value.Trim())
    }

    $quality = $lines | Select-String 'quality: rmse=([\d.]+) rel_rmse=([\d.]+)'
    if ($quality) {
        $relRmse += [double]$quality.Matches[0].Groups[2].Value
        Write-Host ("        {0}" -f $quality.Matches[0].Value.Trim())
    }

    $lowFreq = $lines | Select-String 'quality: low_freq_rmse=([\d.]+)'
    if ($lowFreq) {
        $lowFreqRmse += [double]$lowFreq.Matches[0].Groups[1].Value
        Write-Host ("        {0}" -f $lowFreq.Matches[0].Value.Trim())
    }
}

if ($seconds.Count -gt 0) {
    $sorted = $seconds | Sort-Object
    Write-Host ("bake seconds: min={0:N3} median={1:N3} max={2:N3}" -f $sorted[0], $sorted[[int]($sorted.Count / 2)], $sorted[-1])
}

if ($relRmse.Count -gt 0) {
    $sorted = $relRmse | Sort-Object
    Write-Host ("rel_rmse:     min={0:N6} median={1:N6} max={2:N6}" -f $sorted[0], $sorted[[int]($sorted.Count / 2)], $sorted[-1])
}

if ($lowFreqRmse.Count -gt 0) {
    $sorted = $lowFreqRmse | Sort-Object
    Write-Host ("low_freq_rmse: min={0:N6} median={1:N6} max={2:N6}" -f $sorted[0], $sorted[[int]($sorted.Count / 2)], $sorted[-1])
}
