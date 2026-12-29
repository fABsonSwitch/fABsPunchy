param([Parameter(Mandatory)][string]$GlmInclude,
      [Parameter(Mandatory)][string]$JsonInclude,
      [Parameter(Mandatory)][string]$Bank)
$ErrorActionPreference = 'Stop'
$bankPath = (Resolve-Path -LiteralPath $Bank).Path
$glm = (Resolve-Path -LiteralPath $GlmInclude).Path
$json = (Resolve-Path -LiteralPath $JsonInclude).Path
Push-Location "$PSScriptRoot/.."
try {
    $out = 'build/track-tests'
    New-Item -ItemType Directory $out -Force | Out-Null
    $common = '/nologo','/std:c++20','/EHsc','/W4','/WX','/Isrc',"/external:I$glm","/external:I$json",'/external:W0',"/Fo:$out/"
    & cl.exe @common /c src/ClipBank.cpp src/HandProfiles.cpp
    if ($LASTEXITCODE) { throw 'Could not compile the shared test sources' }
    foreach ($name in 'HandProfilesTests','BarePunchTests','MiningTests','StrikeSelectionTests','StrikePlaybackTests','SpecialPlaybackTests',
                      'UseHookTests','UsePlaybackTests','ConsumeDisplayTests','ConsumePlaybackTests',
                      'RidePlaybackTests','WaterPlaybackTests','MobilityTests','CrawlTests','ClipBankTests') {
        $inputs = if ($name -eq 'HandProfilesTests') { 'HandProfiles' } else { 'ClipBank' }
        & cl.exe @common "/Fe:$out/$name.exe" "tests/$name.cpp" "$out/$inputs.obj"
        if ($LASTEXITCODE) { throw "Could not compile $name" }
        if ($name -eq 'HandProfilesTests') { & "$out/$name.exe" } else { & "$out/$name.exe" $bankPath }
        if ($LASTEXITCODE) { throw "$name failed" }
    }
} finally {
    Pop-Location
}
