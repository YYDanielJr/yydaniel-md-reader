param(
    [string]$BuildDir = "build",
    [string]$OutputDir = "dist",
    [switch]$StageOnly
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
$checksum = "$archive.sha256"
if ((Test-Path -LiteralPath $folder) -or (Test-Path -LiteralPath $archive) -or (Test-Path -LiteralPath $checksum)) {
    throw "Choose an empty -OutputDir to avoid shipping old files."
}
New-Item -ItemType Directory -Path $folder -Force | Out-Null
$target = Join-Path $folder "YYMarkdownReader.exe"
Copy-Item -LiteralPath $exe -Destination $target
Copy-Item -LiteralPath (Join-Path $BuildDir "inkpage_render.dll") -Destination $folder
# Release binaries can still contain absolute source paths in panic messages.
foreach ($name in @("YYMarkdownReader.exe", "inkpage_render.dll")) {
    $file = Get-Item -LiteralPath (Join-Path $folder $name)
    $text = [Text.Encoding]::UTF8.GetString([IO.File]::ReadAllBytes($file.FullName)).Replace('\', '/')
    foreach ($path in @($root, $env:USERPROFILE, $env:CARGO_HOME)) {
        if ($path -and $text.IndexOf($path.Replace('\', '/'), [StringComparison]::OrdinalIgnoreCase) -ge 0) {
            if ($StageOnly) {
                throw "$name contains a local path. Use scripts/build_windows.py with a fresh build directory."
            }
            Write-Warning "$name contains a local path. Rebuild as described in docs/release.md before publishing."
            break
        }
    }
}
$text = $null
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
} else {
    if ($StageOnly) { throw "Qt license not found at $qtLicense" }
    Write-Warning "Qt license not found at $qtLicense. Review the Qt notices before distribution."
}
if (Test-Path -LiteralPath (Join-Path $folder "libstdc++-6.dll")) {
    $mingw = Split-Path -Parent (Split-Path -Parent (Get-Command g++.exe).Source)
    foreach ($library in @("gcc", "winpthreads", "mingw-w64")) {
        $source = Join-Path $mingw "licenses\$library"
        if (Test-Path -LiteralPath $source) {
            Copy-Item -LiteralPath $source -Destination $notices.FullName -Recurse
        } else {
            if ($StageOnly) { throw "Missing MinGW license directory: $source" }
            Write-Warning "Missing MinGW license directory: $source"
        }
    }
}
foreach ($name in @("README.md", "README.en.md", "LICENSE", "THIRD_PARTY_NOTICES.md",
                    "CHANGELOG.md", "CONTRIBUTING.md", "SECURITY.md")) {
    Copy-Item -LiteralPath (Join-Path $root $name) -Destination $folder
}
$docs = New-Item -ItemType Directory -Force -Path (Join-Path $folder "docs")
foreach ($name in @("usage.md", "build.md", "release.md", "performance.md",
                    "editing.md", "graphics.md", "split.png", "editing.png")) {
    Copy-Item -LiteralPath (Join-Path $root "docs\$name") -Destination $docs.FullName
}
if ($StageOnly) { return }
Compress-Archive -LiteralPath $folder -DestinationPath $archive -CompressionLevel Optimal
$hash = (Get-FileHash -LiteralPath $archive -Algorithm SHA256).Hash.ToLowerInvariant()
"$hash  $(Split-Path -Leaf $archive)" | Set-Content -LiteralPath $checksum -Encoding ascii
Get-Item -LiteralPath $archive, $checksum | Select-Object FullName, Length
