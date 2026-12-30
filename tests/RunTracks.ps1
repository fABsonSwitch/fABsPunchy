param([Parameter(Mandatory)][string]$GlmInclude,
      [Parameter(Mandatory)][string]$JsonInclude,
      [Parameter(Mandatory)][string]$Bank,
      [string]$Models,
      [string]$Python = "python")
$ErrorActionPreference = 'Stop'
$bankPath = (Resolve-Path -LiteralPath $Bank).Path
$glm = (Resolve-Path -LiteralPath $GlmInclude).Path
$json = (Resolve-Path -LiteralPath $JsonInclude).Path
if ($Models) { $Models = (Resolve-Path -LiteralPath $Models).Path }
Push-Location "$PSScriptRoot/.."
try {
    $out = 'build/track-tests'
    New-Item -ItemType Directory $out -Force | Out-Null
    $common = '/nologo','/std:c++20','/EHsc','/W4','/WX','/Isrc',"/external:I$glm","/external:I$json",'/external:W0',"/Fo:$out/"
    & cl.exe @common /c src/ClipBank.cpp src/HandProfiles.cpp
    if ($LASTEXITCODE) { throw 'Could not compile the shared test sources' }
    foreach ($name in 'SpearMeshTests','RangedAttachmentTests','SteadyGripTests','HandProfilesTests','BarePunchTests','MiningTests','StrikeSelectionTests','StrikePlaybackTests','SpecialPlaybackTests','LoyaltyTests','InspectionAudioTests',
                      'ChangeTests','PassProfileTests','NativeTransferTests','OffhandInspectionTests','OffhandClipTests','OffhandSpriteTests','RangedLoadTests','UseHookTests','UsePlaybackTests','ConsumeDisplayTests','ConsumePlaybackTests',
                      'HeldMaterialMotionTests','AnimationMixTests','AnimationMixSettingsTests','CreatureMotionTests','ReplayMotionTests','ReplaySpearTests','ReplayBowTests','InspectionMixTests','ModelPartsTests','ReplayPublicationTests','ItemGlowTests','ItemParticlesTests','HeldWorldTests','PackMovementTests','RidePlaybackTests','PaddleTests','MountCameraTests','ArmArmorTests','ArmArmorTrimTests','ArmFlamesTests','FlameOverlayTests','ArmEffectsTests','WaterPlaybackTests','MobilityTests','CrawlTests','SwordInspectionTests','MapPoseTests','ClipBankTests') {
        $extra = @()
        if ($name -eq "ModelPartsTests") {
            if (!$Models -or !(Test-Path -LiteralPath "$Models/held_parts.json")) {
                Write-Output 'SKIP articulated models (no exported parts supplied)'
                continue
            }
            $extra += 'src/ModelParts.cpp'
        }
        & cl.exe @common "/Fe:$out/$name.exe" "tests/$name.cpp" "$out/ClipBank.obj" "$out/HandProfiles.obj" @extra
        if ($LASTEXITCODE) { throw "Could not compile $name" }
        if ($name -eq "AnimationMixTests") {
            $fixture = Join-Path $out ("mix-" + [Guid]::NewGuid().ToString('N'))
            & $Python -B tests/test_animation_mix.py $bankPath $fixture
            if ($LASTEXITCODE) { throw 'Could not prepare alternate animation packs' }
            & "$out/$name.exe" $bankPath "$fixture/mix"
        } elseif ($name -in 'AnimationMixSettingsTests','HeldMaterialMotionTests') { & "$out/$name.exe" }
        elseif ($name -in 'CreatureMotionTests','ModelPartsTests') {
            if ($Models) { & "$out/$name.exe" $Models } else { & "$out/$name.exe" }
        } elseif ($name -eq "ItemGlowTests") {
            if ($Models) { & "$out/$name.exe" "$Models/held_glow.json" } else { & "$out/$name.exe" }
        } elseif ($Models -and $name -eq "OffhandClipTests") {
            & "$out/$name.exe" $bankPath $Models
        } elseif ($name -in 'HandProfilesTests','SpearMeshTests','ArmEffectsTests') { & "$out/$name.exe" } else { & "$out/$name.exe" $bankPath }
        if ($LASTEXITCODE) { throw "$name failed" }
    }
} finally {
    Pop-Location
}
