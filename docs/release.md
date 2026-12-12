# 发布前检查

[项目首页](../README.md) | [构建与打包](build.md) | [第三方声明](../THIRD_PARTY_NOTICES.md)

## 首次公开源码

在仓库根目录检查工作区、暂存区和准备公开的提交。以下命令仅用于本地核对，输出中可能包含邮箱和文件路径。

```powershell
git status --short --ignored
git diff --check
git diff --cached --check
git diff --cached --stat
git ls-files -ci --exclude-standard
git log --all --format="%h %an <%ae> %cn <%ce>"
git log --all --name-only --pretty=format: | Sort-Object -Unique
```

- [ ] 检查暂存内容和历史文件。排除本机路径、私有文档、日志、凭据、签名文件、构建目录和发布包。检查截图、示例和链接是否适合公开。
- [ ] 确认 `git ls-files -ci --exclude-standard` 无意外输出。`.gitignore` 不会移除已跟踪文件或旧提交中的内容。如发现真实凭据，先撤销或轮换，再处理历史记录。
- [ ] 确认作者和提交者的姓名、邮箱可公开。配置 [GitHub 隐私邮箱](https://docs.github.com/en/account-and-profile/how-tos/email-preferences/setting-your-commit-email-address)只影响后续提交。若需要清理已有记录，应在首次推送前另行备份、核对和处理。
- [ ] 保留 `native/Cargo.lock`、内置示例、图标、截图、[项目许可证](../LICENSE)和第三方声明。用独立的源码副本验证构建，避免依赖未提交的文件。
- [ ] 核对 GitHub 仓库的可见性、推送地址和默认分支。检查 Issue 与 PR 模板，设置[私密报告渠道](../SECURITY.md)。

## 每个版本

- [ ] 以 `CMakeLists.txt` 的项目版本为准，核对程序版本、两份 README、[更新记录](../CHANGELOG.md)和发布说明。内部 Rust 库有独立的版本号。
- [ ] 按[构建指南](build.md)生成 Release 构建并运行测试。改动性能相关代码时，用[同一组样本](performance.md)复测。
- [ ] 在临时副本中试用[表格和嵌套列表](editing.md)、跨格式选区、中文输入、撤销、保存和重新打开。对比源文件，确认未编辑的标记保留。
- [ ] 检查四种视图、最近文件、外观设置、外部修改提示和[公式与图表](graphics.md)的离线显示。记录已知限制。

## 附带 Windows 便携包时

仅发布源码时可以跳过本节。Rust 的报错信息可能保留依赖源码和工具链路径，即使已去掉调试符号，也可能包含本机用户名。请按[构建指南](build.md)准备好 Qt、编译器和 Cargo 缓存，再用 [Rust 路径映射](https://doc.rust-lang.org/rustc/remap-source-paths.html)生成发行版。

以下命令适用于 Windows 上的 PowerShell 7。在专用终端运行，避免覆盖日常构建的 Rust 编译参数。使用全新的构建目录，防止 CMake 沿用旧 DLL。若使用自定义 Cargo 或工具链目录，请核对路径是否匹配。

```powershell
$rustRoot = (rustc --print sysroot).Trim()
$cargoHome = $env:CARGO_HOME ?? "$env:USERPROFILE\.cargo"
$env:CARGO_ENCODED_RUSTFLAGS = @(
    "--remap-path-prefix=$env:USERPROFILE=/home"
    "--remap-path-prefix=$PWD=/project"
    "--remap-path-prefix=$cargoHome=/cargo"
    "--remap-path-prefix=$rustRoot=/rust"
) -join [char]31
cmake -S . -B build-release -G Ninja "-DCMAKE_PREFIX_PATH=$qt" -DCMAKE_BUILD_TYPE=Release
cmake --build build-release --parallel
ctest --test-dir build-release --output-on-failure
```

构建和测试通过后，再用同一终端打包。下例同时验证 ZIP 的 SHA-256，并将它解压到独立目录。

```powershell
$out = "dist\release-0.4.0"
.\tools\package.ps1 -BuildDir build-release -OutputDir $out
$zip = Join-Path $out "YYMarkdownReader-win64.zip"
$expected = ((Get-Content -LiteralPath "$zip.sha256" -Raw) -split "\s+")[0]
if ((Get-FileHash -LiteralPath $zip -Algorithm SHA256).Hash -ne $expected) {
    throw "SHA-256 mismatch"
}
Expand-Archive -LiteralPath $zip -DestinationPath "$out\check"
```

- [ ] 检查打包警告。脚本在主程序和原生模块中查找当前工程、用户目录与 Cargo 缓存路径的 UTF-8 文本。若有提示，先核对路径映射并重新构建。此检查无法覆盖所有编码、工具链和机器上的路径。
- [ ] 检查 `licenses/`，核对 Qt、编译器运行库、Rust 依赖、字体声明以及项目的 `LICENSE`。参照[第三方声明](../THIRD_PARTY_NOTICES.md)处理适用的源码提供要求，尤其是 LGPL 下的 Qt 库。脚本没有打包 Qt 源码。
- [ ] 在未安装开发工具的 Windows x64 环境中，从解压目录启动 `YYMarkdownReader.exe`。断网检查中文界面、图片、公式与 Mermaid。核对文档中的相对链接和截图。
- [ ] 确认包内没有探针、测试样本、用户设置和调试文件。核对标签对应的提交，发布说明中写明架构、使用方法、已知问题、依赖许可与源码获取方式。
- [ ] 将 ZIP 和对应的 `.sha256` 文件作为 Release 附件。下载后重新计算哈希，和发布时的值比较。无需将生成物提交到源码仓库。
