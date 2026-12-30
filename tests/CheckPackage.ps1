# Run after tools/package.py. Pass -InstalledMod <mods/fABsPunchy> before
# the first launch to check the clean install, before settings are created.
param(
    [Parameter(Mandatory)][string]$Archive,
    [string]$InstalledMod,
    [string]$LocalClips,
    [string]$LocalModels,
    [string]$LocalLanterns,
    [string]$LocalEffects,
    [string]$LocalInspectionSounds
)
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.IO.Compression.FileSystem
$root = (Resolve-Path -LiteralPath "$PSScriptRoot/..").Path
$zip = Get-Item -LiteralPath $Archive
$hash = (Get-FileHash -LiteralPath $zip.FullName -Algorithm SHA256).Hash
$checksum = Get-Content -LiteralPath "$($zip.FullName).sha256" -Raw
if ($checksum.TrimEnd() -cne "$($hash.ToLowerInvariant())  $($zip.Name)") {
    throw 'SHA256 or archive filename differs from the checksum file'
}

$mod = 'fABsPunchy'
$pack = 'resource_packs/Punchy'
$files = @(
    'manifest.json', "$mod.dll", 'icon.png', 'Playback-MIT.txt', "$pack/manifest.json", "$pack/pack_icon.png",
    "$pack/animations/fabs_punchy.json", "$pack/render_controllers/fabs_punchy.json",
    "$pack/animation_controllers/fabs_punchy.json"
)
if ($LocalClips) {
    $files += @('config/first/index.json','config/first/animations/player.animation.json')
}
if ($LocalModels) {
    $files += "config/held.bin"
    $parts = @('config/held_parts.bin', 'config/held_parts.json')
    $selected = @($parts | Where-Object { Test-Path -LiteralPath "$LocalModels/$_" -PathType Leaf })
    if ($selected.Count -eq 1) { throw 'Incomplete articulated item models' }
    $files += $selected
    if (Test-Path -LiteralPath "$LocalModels/config/held_glow.json" -PathType Leaf) {
        $files += "config/held_glow.json"
    }
    foreach ($binding in "config/held.pose", "config/held_third_left.pose") {
        if (Test-Path -LiteralPath "$LocalModels/$binding" -PathType Leaf) { $files += $binding }
    }
    $pair = @("config/held_third_right.bin", "config/held_third_left.bin")
    $hands = @($pair | Where-Object { Test-Path -LiteralPath "$LocalModels/$_" -PathType Leaf })
    if ($hands.Count -eq 1) { throw 'Expected both third-person held item files' }
    $files += $hands
    if (Test-Path -LiteralPath "$LocalModels/config/held_offhand.bin" -PathType Leaf) {
        if ($hands.Count -ne 2) { throw 'Offhand profiles need the paired third-person models' }
        $files += "config/held_offhand.bin"
    }
}
if ($LocalLanterns) {
    $files += @("config/lanterns.bin","config/lanterns_third_left.bin","config/lanterns_third_right.bin","config/lanterns_offhand.bin")
}
if ($LocalEffects) { $files += "config/arm_effects.bin" }
if ($LocalInspectionSounds) {
    $files += "$pack/sounds/sound_definitions.json"
    $files += "$pack/sounds/fabs_punchy/bow/load_bow.ogg"
    $files += 'diamond','firstspinv2','hitrockv2','lastspinv2','move1','move2','move3','move4','spin2','sword_attack2' |
        ForEach-Object { "$pack/sounds/fabs_punchy/inspect/$_.ogg" }
}
$textures = @{}
foreach ($folder in @($LocalModels,$LocalLanterns,$LocalEffects)) {
    if (!$folder) { continue }
    $images = @(Get-ChildItem -LiteralPath "$folder/$pack/textures/punchy/items" -File -Filter '*.png')
    if (!$images.Count) { throw "No textures in $folder" }
    foreach ($image in $images) {
        $entry = "$pack/textures/punchy/items/$($image.Name)"
        if ($textures.ContainsKey($entry) -and
            (Get-FileHash -LiteralPath $textures[$entry]).Hash -ne (Get-FileHash -LiteralPath $image.FullName).Hash) {
            throw "Conflicting texture at $entry"
        }
        $textures[$entry] = $image.FullName
    }
}
$files += @($textures.Keys)
$expected = $files | ForEach-Object { "$mod/$_" }
$archiveFile = [IO.Compression.ZipFile]::OpenRead($zip.FullName)
try {
    if (Compare-Object $expected @($archiveFile.Entries.FullName) -CaseSensitive) {
        throw 'Missing, unexpected or duplicate archive entry'
    }
    if ($InstalledMod) {
        $install = Get-Item -LiteralPath $InstalledMod
        $contents = @(Get-ChildItem -LiteralPath $install.FullName -File -Recurse -Force)
        if ($install.Name -cne $mod -or $contents.Count -ne $files.Count) {
            throw 'Expected a clean mods/fABsPunchy installation'
        }
    }
    foreach ($file in $files) {
        $source = if ($file.StartsWith("$pack/")) { "$root/$file" } else { "$root/bin/$mod/$file" }
        if ($file -ceq 'icon.png' -or $file -ceq "$pack/pack_icon.png") { $source = "$root/icon.png" }
        if ($file -ceq 'Playback-MIT.txt') { $source = "$root/src/third_party/playback/LICENSE" }
        if ($LocalClips -and $file.StartsWith("config/first/")) {
            $source = Join-Path $LocalClips $file.Substring("config/first/".Length)
        }
        if ($LocalModels -and $file.StartsWith('config/held')) {
            $source = Join-Path $LocalModels $file
        }
        if ($LocalLanterns -and $file.StartsWith('config/lanterns')) {
            $source = Join-Path $LocalLanterns $file
        }
        if ($LocalEffects -and $file -ceq 'config/arm_effects.bin') {
            $source = Join-Path $LocalEffects $file
        }
        if ($LocalInspectionSounds -and $file.StartsWith("$pack/sounds/")) {
            $source = Join-Path $LocalInspectionSounds $file
        }
        if ($textures.ContainsKey($file)) { $source = $textures[$file] }
        $stream = $archiveFile.GetEntry("$mod/$file").Open()
        try { $digest = (Get-FileHash -InputStream $stream -Algorithm SHA256).Hash }
        finally { $stream.Dispose() }
        if ($digest -ne (Get-FileHash -LiteralPath $source -Algorithm SHA256).Hash) {
            throw "Archive differs from build or source at $file"
        }
        if ($InstalledMod -and $digest -ne (Get-FileHash -LiteralPath "$InstalledMod/$file" -Algorithm SHA256).Hash) {
            throw "Installed file differs from archive at $file"
        }
    }
} finally {
    $archiveFile.Dispose()
}

$build = Get-Content -LiteralPath "$root/xmake.lua" -Raw
if ($build -cnotmatch 'local version = "((\d+)\.(\d+)\.(\d+)(?:-(?:dev|beta|rc)\.(\d+))?)"') {
    throw 'Cannot determine client version from xmake.lua'
}
$version = $Matches[1]
$patch = if ($Matches[5]) { $Matches[5] } else { $Matches[4] }
$packVersion = "$($Matches[2]).$($Matches[3]).$patch"
$native = Get-Content -LiteralPath "$root/bin/$mod/manifest.json" -Raw | ConvertFrom-Json
if ($native.name -cne $mod -or $native.entry -cne "$mod.dll" -or $native.version -cne $version -or
    $native.type -cne 'native' -or $native.platform -cne 'client' -or $native.dependencies) {
    throw "Expected a standalone $mod $version native client"
}
$manifest = Get-Content -LiteralPath "$root/$pack/manifest.json" -Raw | ConvertFrom-Json
$module = $manifest.modules[0]
if ($manifest.format_version -ne 2 -or $manifest.modules.Count -ne 1 -or $module.type -cne 'resources' -or
    $manifest.header.uuid -ne '4353811c-aabc-4d1d-ab59-040039275fdd' -or
    $module.uuid -ne 'a6dedbf8-79f5-4907-bf29-3f16c8171088' -or
    ($manifest.header.version -join '.') -ne $packVersion -or ($module.version -join '.') -ne $packVersion) {
    throw "Incorrect resource pack identity or version, expected $packVersion"
}

$controller = Get-Content -LiteralPath "$root/$pack/render_controllers/fabs_punchy.json" -Raw
$animation = Get-Content -LiteralPath "$root/$pack/animations/fabs_punchy.json" -Raw
$visibility = ($controller | ConvertFrom-Json).render_controllers.'controller.render.player.first_person'.part_visibility
$bones = ($animation | ConvertFrom-Json).animations.'animation.player.first_person.empty_hand'.bones
if (!($visibility.rightArm -cmatch 'v\.fabs_punchy_grip') -or !($visibility.leftArm -cmatch 'v\.fabs_punchy_support') -or
    !$bones.rightitem -or !$bones.leftarm) {
    throw 'Missing first-person player controller or animation bindings'
}
$binary = [Text.Encoding]::ASCII.GetString([IO.File]::ReadAllBytes("$root/bin/$mod/$mod.dll"))
if (!$binary.Contains("$mod $version |") -or !$binary.Contains("ll_mod_load`0")) {
    throw "Missing client version or loader entry point in $mod.dll"
}
$attack = Get-Content -LiteralPath "$root/$pack/animation_controllers/fabs_punchy.json" -Raw
$gates = ($attack | ConvertFrom-Json).animation_controllers.'controller.animation.player.first_person_attack'.states.default.animations
if ($gates.Count -ne 2 -or ($gates | Where-Object { $_.PSObject.Properties.Value -notmatch 'fabs_punchy_attack' })) {
    throw 'Missing first-person attack override or native fallback'
}
$bindings = [regex]::Matches("$controller $animation $attack", '\bv\.(fabs_punchy_\w+)') |
    ForEach-Object { $_.Groups[1].Value } | Sort-Object -Unique
foreach ($key in $bindings) {
    if (!$binary.Contains("variable.$key`0")) { throw "Missing DLL binding for $key" }
}
Write-Output "Verified $mod $version, resource pack $packVersion, $($bindings.Count) Molang bindings, SHA256 $hash"
if ($InstalledMod) { Write-Output "All $($files.Count) installed files match the ZIP." }
