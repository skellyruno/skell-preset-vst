param(
    [Parameter(Mandatory=$true)][string]$StudioCheckout,
    [Parameter(Mandatory=$true)][string]$OutputDirectory,
    [switch]$RunTests
)
$ErrorActionPreference = 'Stop'
$pin = 'e215efa9845b8eb07c59801ce68472d20df443cf'
$studio = (Resolve-Path $StudioCheckout).Path
$OutputDirectory = $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($OutputDirectory)
$head = (& git -C $studio rev-parse HEAD).Trim()
if ($LASTEXITCODE -ne 0 -or $head -ne $pin) { throw "Expected exact Skell Studio checkout $pin" }
$source = Join-Path $PSScriptRoot 'skell-preset-native-worker.rs'
$target = Join-Path $studio 'tools/os-native-probe/src/bin/skell-preset-native-worker.rs'
if (Test-Path $target) { throw 'Worker source already exists; refusing to overwrite' }
New-Item -ItemType Directory -Force (Split-Path -Parent $target) | Out-Null
Copy-Item -LiteralPath $source -Destination $target
try {
    Push-Location $studio
    try {
        if ($RunTests) {
            cargo test --locked --release -p os-native-probe --bin skell-preset-native-worker
            if ($LASTEXITCODE -ne 0) { throw 'Native worker regression tests failed' }
        }
        cargo build --locked --release -p os-native-probe --bin skell-preset-native-worker
        if ($LASTEXITCODE -ne 0) { throw 'Native worker compilation failed' }
        New-Item -ItemType Directory -Force $OutputDirectory | Out-Null
        Copy-Item -LiteralPath 'target/release/skell-preset-native-worker.exe' -Destination $OutputDirectory
    } finally { Pop-Location }
} finally { Remove-Item -LiteralPath $target }
