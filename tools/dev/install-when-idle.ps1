# Take the agent-run lock (so no test starts mid-install), wait for no game, then install dev.
$repo = (Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path
$lock = 'F:\Games\XB\work\sandbox\.lock'
$deadline = (Get-Date).AddHours(3)
$fs = $null
while ($true) {
    try { $fs = [System.IO.File]::Open($lock, 'OpenOrCreate', 'ReadWrite', 'None') } catch { $fs = $null }
    if ($fs) {
        if (-not (Get-Process xc1de_boot -ErrorAction SilentlyContinue)) { break }
        $fs.Dispose(); $fs = $null
    }
    if ((Get-Date) -ge $deadline) { throw 'no idle moment within 3 h' }
    Start-Sleep -Seconds 10
}
try {
    "idle at $(Get-Date -Format HH:mm:ss); installing"
    Set-Location $repo
    & powershell -NoProfile -File tools\dev\install.ps1
    "install exit $LASTEXITCODE"
} finally { $fs.Dispose() }
