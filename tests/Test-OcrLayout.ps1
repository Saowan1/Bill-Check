# Run from an x64 Developer PowerShell for Visual Studio.
# Requires the same OpenCV and Tesseract setup as ReceiptOCR.
param(
    [string]$OpenCVRoot = $env:OpenCVRoot,
    [string]$ModelDirectory = 'x64\Release\tessdata'
)

$ErrorActionPreference = 'Stop'
Push-Location (Split-Path -Parent $PSScriptRoot)
try {
    if (!$OpenCVRoot) { $OpenCVRoot = 'C:\opencv\build' }
    $OpenCVRoot = (Resolve-Path -LiteralPath $OpenCVRoot).Path
    $ModelDirectory = (Resolve-Path -LiteralPath $ModelDirectory).Path
    if (!$env:TESSERACT_EXE) {
        $env:TESSERACT_EXE = [Environment]::GetEnvironmentVariable('TESSERACT_EXE', 'User')
    }
    if (!$env:TESSERACT_EXE) { throw 'Set TESSERACT_EXE before running this test.' }

    msbuild.exe ReceiptOCR.sln /nologo /v:q /nr:false /p:Configuration=Release /p:Platform=x64 `
        /p:OutDir=x64\LayoutTests\ /p:IntDir=x64\LayoutTestsObj\ "/p:OpenCVRoot=$OpenCVRoot"
    if ($LASTEXITCODE) { throw 'Test build failed.' }
    $out = (Resolve-Path x64\LayoutTests).Path
    $models = New-Item -ItemType Directory -Path "$out\tessdata" -Force
    foreach ($language in 'tha', 'eng') {
        Copy-Item -LiteralPath (Join-Path $ModelDirectory "$language.traineddata") -Destination $models.FullName
    }

    # Link the same compiled objects into a temporary DLL to invoke ReadPng directly.
    $objects = Get-ChildItem -LiteralPath x64\LayoutTestsObj -Filter *.obj
    & link.exe /nologo /dll "/out:$out\LayoutCheck.dll" "/libpath:$OpenCVRoot\x64\vc16\lib" `
        $objects.FullName opencv_world510.lib winsqlite3.lib kernel32.lib user32.lib
    if ($LASTEXITCODE) { throw 'Test DLL link failed.' }
    & "$env:WINDIR\Microsoft.NET\Framework64\v4.0.30319\csc.exe" /nologo /platform:x64 `
        "/r:$out\LayoutCheck.dll" "/out:$out\LayoutIntegration.exe" "$PSScriptRoot\OcrLayoutCases.cs"
    if ($LASTEXITCODE) { throw 'Test harness build failed.' }
    & "$out\LayoutIntegration.exe"
    if ($LASTEXITCODE) { throw 'Layout integration test failed.' }
} finally {
    Pop-Location
}
