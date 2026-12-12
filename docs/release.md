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

## 发布 Windows 安装包

仅发布源码时可以跳过本节。先按[构建指南](build.md)准备工具链和 Inno Setup。更新版本时只改 CMake 项目版本，使用三段十进制数字。程序和安装器的文件版本、产品版本以及“已安装的应用”会显示对应版本。

```powershell
$build = "build/release-0.4.4"
$out = "dist/release-0.4.4"
python scripts/build_windows.py --build-dir $build
python scripts/package_windows.py --build-dir $build --output-dir $out
$setup = Join-Path $out "YYMarkdownReader-0.4.4-windows-x64-setup.exe"
(Get-Item -LiteralPath $setup).VersionInfo | Format-List FileVersion,ProductVersion
$expected = ((Get-Content -LiteralPath "$setup.sha256" -Raw) -split "\s+")[0]
if ((Get-FileHash -LiteralPath $setup -Algorithm SHA256).Hash -ne $expected) {
    throw "SHA-256 mismatch"
}
```

- [ ] 使用全新构建目录。构建脚本自动设置 [Rust 路径映射](https://doc.rust-lang.org/rustc/remap-source-paths.html)。打包时检查主程序和原生模块中的当前用户、工程和 Cargo 路径。仍需复查其他路径或编码，尤其是自定义工具链。
- [ ] 在独立 Windows 测试环境中验证首次安装的管理员授权、64 位 Program Files 默认目录和自定义中文路径。确认旧个人版会触发迁移提示。使用另一普通账户检查公共快捷方式、系统卸载项与个人设置，确认未覆盖已有默认应用。通过“打开方式”打开四种 Markdown 扩展名，并验证[默认应用设置入口](https://learn.microsoft.com/en-us/windows/apps/develop/launch/launch-default-apps-settings)。
- [ ] 打开文档后再次运行安装包，确认安装器提示先关闭应用。保存退出后从旧版升级，核对路径、个人设置、文件关联、快捷方式和版本号。同版本支持重新安装，低版本应拒绝覆盖。
- [ ] 在没有开发工具的机器上断网运行，检查中文界面、图片、公式与 Mermaid。安装版和便携版共用部署清单，核对文档链接、截图和原生渲染库。
- [ ] 卸载后检查应用及其注册、快捷方式均已移除，原有笔记和个人设置仍在。安装和卸载均不得改写系统的默认应用选择。
- [ ] 核对 `licenses/`、项目 `LICENSE` 和[第三方声明](../THIRD_PARTY_NOTICES.md)，落实适用的源码提供要求，尤其是 LGPL 下的 Qt 库。打包脚本没有附带 Qt 源码。
- [ ] 确认包内没有探针、用户设置、构建记录和调试文件。脚本生成的安装包未签名。如需签名，请对最终成品重新计算 SHA-256。将程序包和匹配的校验文件作为 Release 附件，勿提交到源码仓库。

## 可选的便携包

沿用上面的构建目录，在 PowerShell 中恢复与构建相同的 Qt、MinGW 和 Cargo 环境。便携版不需要安装器或文件关联。输出到新目录，核对校验值并解压检查。

```powershell
.\tools\package.ps1 -BuildDir $build -OutputDir "$out\portable"
$zip = Join-Path $out "portable\YYMarkdownReader-win64.zip"
Get-FileHash -LiteralPath $zip -Algorithm SHA256
Expand-Archive -LiteralPath $zip -DestinationPath "$out\check"
```
