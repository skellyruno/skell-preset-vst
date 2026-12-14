param(
    [Parameter(Mandatory=$true)][string]$Fixture,
    [Parameter(Mandatory=$true)][string]$Renderer
)
$ErrorActionPreference='Stop'
$fixturePath=(Resolve-Path -LiteralPath $Fixture).Path
if ((Split-Path $fixturePath -Leaf) -ne 'SkellHostFixture.vst3' -or -not (Test-Path -LiteralPath $fixturePath -PathType Container)) { throw 'Use the owned VST3 fixture bundle' }
$temporaryBase=[IO.Path]::GetFullPath([IO.Path]::GetTempPath()).TrimEnd('\','/')+[IO.Path]::DirectorySeparatorChar
$scratch=Join-Path $temporaryBase ('SkellVstPreset-'+[guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $scratch | Out-Null
$previousCommon=$env:COMMONPROGRAMFILES
$previousLocal=$env:LOCALAPPDATA
try {
    $localRoot=Join-Path $scratch 'Local'
    $plugins=Join-Path $localRoot 'Programs/Common/VST3'
    New-Item -ItemType Directory -Path $plugins | Out-Null
    Copy-Item -LiteralPath $fixturePath -Destination $plugins -Recurse
    $env:COMMONPROGRAMFILES=$scratch
    $env:LOCALAPPDATA=$localRoot
    & $Renderer --vstpreset-workflow-audit (Join-Path $plugins 'SkellHostFixture.vst3') (Join-Path $scratch 'result')
    if ($LASTEXITCODE -ne 0) { throw "Installed VST3 preset workflow failed: $LASTEXITCODE" }
} finally {
    $env:COMMONPROGRAMFILES=$previousCommon
    $env:LOCALAPPDATA=$previousLocal
    $resolved=[IO.Path]::GetFullPath((Resolve-Path -LiteralPath $scratch).Path)
    if (-not $resolved.StartsWith($temporaryBase,[StringComparison]::OrdinalIgnoreCase) -or (Get-Item -LiteralPath $resolved).LinkType) { throw 'Unsafe temporary cleanup target' }
    Remove-Item -LiteralPath $resolved -Recurse -Force
}
