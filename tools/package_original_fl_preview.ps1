param(
    [Parameter(Mandatory=$true)][string]$Bundle,
    [Parameter(Mandatory=$true)][string]$Worker,
    [Parameter(Mandatory=$true)][string]$OutputDirectory,
    [Parameter(Mandatory=$true)][string]$Python,
    [string]$Screenshots=''
)
$ErrorActionPreference='Stop'
$source=(Resolve-Path (Join-Path $PSScriptRoot '..')).Path
$revision=(& git -C $source rev-parse HEAD).Trim()
if ($LASTEXITCODE -ne 0 -or $revision -notmatch '^[0-9a-f]{40}$') { throw 'Source commit unavailable' }
if (& git -C $source status --porcelain --untracked-files=no) { throw 'Commit tracked changes before packaging' }
function Assert-X64([string]$Path) {
    $bytes=[IO.File]::ReadAllBytes($Path)
    if ($bytes.Length -lt 64 -or $bytes[0] -ne 0x4d -or $bytes[1] -ne 0x5a) { throw "Invalid PE: $Path" }
    $offset=[BitConverter]::ToInt32($bytes,0x3c)
    if ($offset -lt 0 -or $offset+6 -gt $bytes.Length -or [BitConverter]::ToUInt32($bytes,$offset) -ne 0x4550 -or [BitConverter]::ToUInt16($bytes,$offset+4) -ne 0x8664) { throw "Not x64 PE: $Path" }
}
$bundlePath=(Resolve-Path -LiteralPath $Bundle).Path
$workerPath=(Resolve-Path -LiteralPath $Worker).Path
$destination=$ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($OutputDirectory)
if (Test-Path -LiteralPath $destination) { throw 'Choose a new output folder; previews are preserved' }
Assert-X64 $workerPath
$workerMetadata=Join-Path (Split-Path -Parent $workerPath) 'WORKER_PROVENANCE.json'
& $Python (Join-Path $source 'tools/verify_native_worker.py') --worker $workerPath --metadata $workerMetadata
if ($LASTEXITCODE -ne 0) { throw 'Native worker does not match this source, SDK or protocol' }
$verifiedImages=@()
if ($Screenshots) {
    $screenshotRoot=(Resolve-Path -LiteralPath $Screenshots).Path
    $captureReport=Join-Path $screenshotRoot 'quick4-report.json'
    if (-not (Test-Path -LiteralPath $captureReport) -or (Get-Item -LiteralPath $captureReport).Length -gt 1MB) { throw 'Quick4 report missing or oversized' }
    $capture=Get-Content -LiteralPath $captureReport -Raw | ConvertFrom-Json -ErrorAction Stop
    if ($capture.passed -isnot [bool] -or -not $capture.passed -or $capture.source_commit -ne $revision -or $capture.plugin -ne 'skell-preset-vst') { throw 'Quick4 captures do not match the packaged source commit' }
    $images=@($capture.scenes)+@($capture.auxiliary_scenes)
    if ($images.Count -lt 4 -or $images.Count -gt 2000) { throw 'Invalid capture inventory bounds' }
    $seen=@{}
    foreach ($entry in $images) {
        if ($entry.file -notmatch '^[A-Za-z0-9][A-Za-z0-9_.-]*\.png$' -or $seen.ContainsKey($entry.file)) { throw 'Unsafe or duplicate capture name' }
        $seen[$entry.file]=$true
        $file=Join-Path $screenshotRoot $entry.file
        $info=Get-Item -LiteralPath $file -ErrorAction Stop
        if ($info.LinkType -or $info.Length -le 0 -or $info.Length -gt 16MB -or (Get-FileHash -LiteralPath $file -Algorithm SHA256).Hash.ToLowerInvariant() -ne $entry.sha256) { throw 'Capture identity mismatch' }
        $verifiedImages+=,$file
    }
}
New-Item -ItemType Directory -Path $destination | Out-Null
$stage=Join-Path $destination 'Skell-Preset-Original-FL-PREVIEW'
New-Item -ItemType Directory -Path $stage | Out-Null
Copy-Item -LiteralPath $bundlePath -Destination $stage -Recurse
$staged=Join-Path $stage (Split-Path $bundlePath -Leaf)
$binary=Get-ChildItem -LiteralPath (Join-Path $staged 'Contents/x86_64-win') -File -Filter '*.vst3' | Select-Object -First 1
if (-not $binary) { throw 'VST3 module missing' }
Assert-X64 $binary.FullName
$helpers=Join-Path $binary.DirectoryName 'SkellNativeWorkers'
New-Item -ItemType Directory -Force $helpers | Out-Null
Copy-Item -LiteralPath $workerPath -Destination $helpers -Force
if ((Get-FileHash -LiteralPath (Join-Path $helpers (Split-Path $workerPath -Leaf))).Hash -ne (Get-FileHash -LiteralPath $workerPath).Hash) { throw 'Packaged worker identity differs' }
Copy-Item -LiteralPath $workerMetadata -Destination $stage
& $Python (Join-Path $source 'tools/normalize_vst3_moduleinfo.py') (Join-Path $staged 'Contents/Resources/moduleinfo.json')
if ($LASTEXITCODE -ne 0) { throw 'Invalid VST3 metadata' }
Copy-Item -LiteralPath (Join-Path $source 'licenses') -Destination $stage -Recurse
$workerSource=Join-Path $stage 'worker-source'
New-Item -ItemType Directory -Path $workerSource | Out-Null
foreach ($name in @('skell-preset-native-worker.rs','build-studio-worker.ps1')) { Copy-Item -LiteralPath (Join-Path $source "tools/isolated-host/$name") -Destination $workerSource }
Copy-Item -LiteralPath (Join-Path $source 'docs/ORIGINAL_FL_COMPATIBILITY.md') -Destination $stage
if ($Screenshots) {
    $ui=Join-Path $stage 'current-ui'
    New-Item -ItemType Directory -Path $ui | Out-Null
    foreach ($file in $verifiedImages) { Copy-Item -LiteralPath $file -Destination $ui }
    Copy-Item -LiteralPath $captureReport -Destination $ui
}
@(
    'DEVELOPMENT PREVIEW - Windows x64; not a stable release.',
    "Source commit: $revision",
    'The optional current-ui folder contains actual compiled-editor Quick4 captures from this source commit.',
    'Copy the complete Skell-Preset.vst3 bundle, including SkellNativeWorkers, into your VST3 folder; rescan in FL Studio.',
    'Requires the matching locally installed original FL effects and Microsoft Visual C++ x64 runtime. No Image-Line DLLs or banks are included.',
    'In an empty slot choose FL Studio, then an installed effect. Its real editor opens inside the selected slot; DETACH UI opens a separate window.',
    'Original hosting adds 256-1024 samples per effect according to the host buffer, plus vendor PDC. A 128-sample host buffer uses the 256-sample bridge. Offline export uses the matching worker.',
    'Native Limiter, Maximus and Soundgoodizer offer an optional LOW LATENCY monitoring mode. It removes lookahead and changes transient response; switching it off restores the imported settings.',
    'Centered whole-rack Tone/Punch/Space/Grit use 0 as unchanged. Left is less, right is more. Missing VST3 inserts retain their saved settings and can be relinked.',
    'Preset-browser saves request fresh original-FL state. Immediate DAW project saves after editing, full native transport/automation, sidechains, long stress and physical DAW validation remain release gates.',
    'GPL-3.0-or-later worker corresponding upstream source: https://github.com/skellyruno/skell-studio/tree/e215efa9845b8eb07c59801ce68472d20df443cf',
    "Worker additions and complete Skell Preset source: https://github.com/skellyruno/skell-preset-vst/tree/$revision"
) | Set-Content -LiteralPath (Join-Path $stage 'READ-ME-FIRST.txt') -Encoding utf8
$revision | Set-Content -LiteralPath (Join-Path $stage 'SOURCE_COMMIT.txt') -Encoding ascii
$files=Get-ChildItem -LiteralPath $stage -Recurse -File | ForEach-Object {
    [ordered]@{path=$_.FullName.Substring($stage.Length+1).Replace('\','/');bytes=$_.Length;sha256=(Get-FileHash -LiteralPath $_.FullName -Algorithm SHA256).Hash.ToLowerInvariant()}
}
[ordered]@{commit=$revision;built_at_utc=[DateTime]::UtcNow.ToString('o');files=@($files)} | ConvertTo-Json -Depth 5 | Set-Content -LiteralPath (Join-Path $stage 'MANIFEST.json') -Encoding utf8
$zip=Join-Path $destination ("Skell-Preset-Original-FL-"+$revision.Substring(0,7)+'-PREVIEW.zip')
Compress-Archive -LiteralPath $stage -DestinationPath $zip
$hash=(Get-FileHash -LiteralPath $zip -Algorithm SHA256).Hash.ToLowerInvariant()
"$hash  $(Split-Path $zip -Leaf)" | Set-Content -LiteralPath ($zip+'.sha256') -Encoding ascii
Write-Output $zip
Write-Output "SHA256 $hash"
