param([Parameter(Mandatory)][string]$GlmInclude)
$ErrorActionPreference = 'Stop'
$glm = (Resolve-Path -LiteralPath $GlmInclude).Path
Push-Location "$PSScriptRoot/.."
try {
    $out = 'build/bridge-tests'
    New-Item -ItemType Directory $out -Force | Out-Null
    & cl.exe /nologo /W4 /WX /std:c17 /LD "/Fo:$out/" "/Fe:$out/ModelProvider.dll" tests/ModelProvider.c
    if ($LASTEXITCODE) { throw 'Could not build test provider' }
    & cl.exe /nologo /W4 /WX /std:c++20 /EHsc /DNOMINMAX /Isrc "/external:I$glm" /external:W0 "/Fo:$out/" "/Fe:$out/host.exe" src/ItemBridge.cpp tests/ItemBridgeTests.cpp
    if ($LASTEXITCODE) { throw 'Could not build test host' }
    & "$out/host.exe" (Resolve-Path "$out/ModelProvider.dll").Path
    if ($LASTEXITCODE) { throw 'Provider test failed' }
} finally {
    Pop-Location
}
