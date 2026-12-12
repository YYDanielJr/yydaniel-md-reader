param(
    [string]$BuildDir = "build",
    [string]$OutputDir = "dist"
)
$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $PSScriptRoot
$exe = Join-Path $BuildDir "YYMarkdownReader.exe"
if (!(Test-Path -LiteralPath $exe)) {
    throw "Build YYMarkdownReader.exe in $BuildDir first."
}
$qtBin = Split-Path -Parent (Get-Command windeployqt.exe).Source
$qt = Split-Path -Parent $qtBin
$folder = Join-Path $OutputDir "YYMarkdownReader"
$archive = Join-Path $OutputDir "YYMarkdownReader-win64.zip"
if ((Test-Path -LiteralPath $folder) -or (Test-Path -LiteralPath $archive)) {
    throw "Choose an empty -OutputDir to avoid shipping old files."
}
New-Item -ItemType Directory -Path $folder -Force | Out-Null
$target = Join-Path $folder "YYMarkdownReader.exe"
Copy-Item -LiteralPath $exe -Destination $target
Copy-Item -LiteralPath (Join-Path $BuildDir "inkpage_render.dll") -Destination $folder
& windeployqt.exe --release --compiler-runtime --no-translations --no-opengl-sw `
    --no-system-d3d-compiler --no-system-dxc-compiler --no-quick-import `
    --skip-plugin-types "networkinformation,tls,generic,iconengines" --exclude-plugins qsvg $target
if ($LASTEXITCODE -ne 0) {
    throw "windeployqt failed"
}
$translations = New-Item -ItemType Directory -Force -Path (Join-Path $folder "translations")
Copy-Item -LiteralPath (Join-Path $qt "translations\qtbase_zh_CN.qm") -Destination $translations.FullName
$notices = New-Item -ItemType Directory -Force -Path (Join-Path $folder "licenses")
$native = New-Item -ItemType Directory -Force -Path (Join-Path $notices.FullName "native")
Copy-Item -LiteralPath (Join-Path $root "native\RaTeX-LICENSE.txt") -Destination $native.FullName
$rustHost = (rustc -vV | Select-String "^host: ").Line.Substring(6)
$metadata = cargo metadata --format-version 1 --locked --offline --filter-platform $rustHost `
    --manifest-path (Join-Path $root "native\Cargo.toml") | ConvertFrom-Json
if ($LASTEXITCODE -ne 0 -or !$metadata.packages) {
    throw "Unable to read native package metadata. Use the same CARGO_HOME as for the build."
}
foreach ($package in $metadata.packages) {
    if (!$package.source) { continue }
    $source = Split-Path -Parent $package.manifest_path
    $id = "$($package.name)-$($package.version)"
    Get-ChildItem -LiteralPath $source -File |
        Where-Object Name -Match '^(LICENSE|LICENCE|COPYING|NOTICE|UNLICENSE|COPYRIGHT)' |
        ForEach-Object { Copy-Item -LiteralPath $_.FullName -Destination (Join-Path $native.FullName "$id-$($_.Name)") }
    if ($package.name -eq "ratex-katex-fonts") {
        Copy-Item -LiteralPath (Join-Path $source "fonts\FONT_NOTICE.txt"), (Join-Path $source "fonts\OFL.txt") `
            -Destination $native.FullName
    }
    "$id  $($package.license)  $($package.repository)" | Add-Content -LiteralPath (Join-Path $native.FullName "packages.txt") -Encoding utf8
}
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
Copy-Item -LiteralPath (Join-Path $root "docs\graphics.md") -Destination $docs.FullName
Copy-Item -LiteralPath (Join-Path $root "docs\editing.md") -Destination $docs.FullName
Copy-Item -LiteralPath (Join-Path $root "docs\editing.png") -Destination $docs.FullName
Compress-Archive -LiteralPath $folder -DestinationPath $archive -CompressionLevel Optimal
Get-Item -LiteralPath $archive | Select-Object FullName, Length
