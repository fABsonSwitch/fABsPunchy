# Run from a Visual Studio x64 developer shell with the SDK JSON include directory.
param([Parameter(Mandatory)][string]$JsonInclude)
$ErrorActionPreference = 'Stop'
$include = (Resolve-Path -LiteralPath $JsonInclude).Path
if (!(Test-Path -LiteralPath "$include/nlohmann/json.hpp")) { throw "JSON headers missing" }
$out = Join-Path $PSScriptRoot '../build/settings-check'
New-Item -ItemType Directory -Path $out -Force | Out-Null
Push-Location $out
try {
    $flags = @('/nologo','/std:c++20','/EHsc','/W4','/WX','/MD','/wd4191','/utf-8',"/external:I$include",'/external:W0')
    & cl.exe @flags /LD /DPUNCHY_MENU_FIXTURE /Fo:fixture.obj /Fe:ModMenuBE.dll "$PSScriptRoot/SettingsTests.cpp"
    if ($LASTEXITCODE) { throw "Settings fixture did not compile" }
    & cl.exe @flags /Fo:test.obj /Fe:settings-tests.exe "$PSScriptRoot/SettingsTests.cpp"
    if ($LASTEXITCODE) { throw "Settings tests did not compile" }
    & ./settings-tests.exe
    if ($LASTEXITCODE) { throw "Settings tests failed" }
} finally {
    Pop-Location
}
