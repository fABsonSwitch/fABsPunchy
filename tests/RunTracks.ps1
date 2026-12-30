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
    foreach ($name in 'SpearMeshTests','RangedAttachmentTests','SteadyGripTests','HandProfilesTests','BarePunchTests','MiningTests','StrikeSelectionTests','StrikePlaybackTests','SpecialPlaybackTests','LoyaltyTests','InspectionAudioTests',
                      'ChangeTests','PassProfileTests','NativeTransferTests','OffhandInspectionTests','OffhandClipTests','OffhandSpriteTests','RangedLoadTests','UseHookTests','UsePlaybackTests','ConsumeDisplayTests','ConsumePlaybackTests',
                      'ItemParticlesTests','HeldWorldTests','PackMovementTests','RidePlaybackTests','PaddleTests','MountCameraTests','ArmArmorTests','ArmArmorTrimTests','ArmFlamesTests','FlameOverlayTests','ArmEffectsTests','WaterPlaybackTests','MobilityTests','CrawlTests','SwordInspectionTests','MapPoseTests','ClipBankTests') {
        & cl.exe @common "/Fe:$out/$name.exe" "tests/$name.cpp" "$out/ClipBank.obj" "$out/HandProfiles.obj"
        if ($LASTEXITCODE) { throw "Could not compile $name" }
        if ($name -in 'HandProfilesTests','SpearMeshTests','ArmEffectsTests') { & "$out/$name.exe" } else { & "$out/$name.exe" $bankPath }
        if ($LASTEXITCODE) { throw "$name failed" }
    }
} finally {
    Pop-Location
}
