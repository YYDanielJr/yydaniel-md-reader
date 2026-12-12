param(
    [string]$BuildDir = "build",
    [string]$OutputDir = "dist"
)
$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $PSScriptRoot
$exe = Join-Path $BuildDir "InkPage.exe"
if (!(Test-Path -LiteralPath $exe)) {
    throw "Build InkPage.exe in $BuildDir first."
}
$qtBin = Split-Path -Parent (Get-Command windeployqt.exe).Source
$qt = Split-Path -Parent $qtBin
$folder = Join-Path $OutputDir "InkPage"
$archive = Join-Path $OutputDir "InkPage-win64.zip"
if ((Test-Path -LiteralPath $folder) -or (Test-Path -LiteralPath $archive)) {
    throw "Choose an empty -OutputDir to avoid shipping old files."
}
New-Item -ItemType Directory -Path $folder -Force | Out-Null
$target = Join-Path $folder "InkPage.exe"
Copy-Item -LiteralPath $exe -Destination $target
& windeployqt.exe --release --compiler-runtime --no-translations --no-opengl-sw `
    --no-system-d3d-compiler --no-system-dxc-compiler --no-quick-import `
    --skip-plugin-types "networkinformation,tls,generic,iconengines" --exclude-plugins qsvg $target
if ($LASTEXITCODE -ne 0) {
    throw "windeployqt failed"
}
$translations = New-Item -ItemType Directory -Force -Path (Join-Path $folder "translations")
Copy-Item -LiteralPath (Join-Path $qt "translations\qtbase_zh_CN.qm") -Destination $translations.FullName
$notices = New-Item -ItemType Directory -Force -Path (Join-Path $folder "licenses")
$qtLicense = Join-Path $qt "..\..\Licenses\LICENSE"
if (Test-Path -LiteralPath $qtLicense) {
    Copy-Item -LiteralPath $qtLicense -Destination (Join-Path $notices.FullName "Qt.txt")
}
if (Test-Path -LiteralPath (Join-Path $folder "libstdc++-6.dll")) {
    $mingw = Split-Path -Parent (Split-Path -Parent (Get-Command g++.exe).Source)
    foreach ($library in @("gcc", "winpthreads", "mingw-w64")) {
        $source = Join-Path $mingw "licenses\$library"
        if (Test-Path -LiteralPath $source) {
            Copy-Item -LiteralPath $source -Destination $notices.FullName -Recurse
        }
    }
}
Copy-Item -LiteralPath (Join-Path $root "README.md") -Destination $folder
$docs = New-Item -ItemType Directory -Force -Path (Join-Path $folder "docs")
Copy-Item -LiteralPath (Join-Path $root "docs\split.png") -Destination $docs.FullName
Compress-Archive -LiteralPath $folder -DestinationPath $archive -CompressionLevel Optimal
Get-Item -LiteralPath $archive | Select-Object FullName, Length
