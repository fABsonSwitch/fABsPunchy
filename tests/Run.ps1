# Run from a Visual Studio x64 developer shell with the GLM include directory
# used by the client SDK. All output stays under the local build folder.
param([Parameter(Mandatory)][string]$GlmInclude)
$ErrorActionPreference = 'Stop'
$includePath = (Resolve-Path -LiteralPath $GlmInclude).Path
if (!(Test-Path -LiteralPath "$includePath/glm/glm.hpp")) { throw "GLM headers missing" }
Push-Location "$PSScriptRoot/.."
try {
    New-Item -ItemType Directory -Path build -Force | Out-Null
    foreach ($test in 'MotionTests','TransformTests') {
        & cl.exe /nologo /std:c++20 /EHsc /W4 /WX /Isrc "/external:I$includePath" /external:W0 "/Fo:build/$test.obj" "/Fe:build/$test.exe" "tests/$test.cpp"
        if ($LASTEXITCODE -ne 0) { throw "$test did not compile" }
        & "./build/$test.exe"
        if ($LASTEXITCODE -ne 0) { throw "$test failed" }
    }
} finally {
    Pop-Location
}
