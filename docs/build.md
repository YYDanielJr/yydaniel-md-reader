# Windows 构建与测试

[项目首页](../README.md) | [性能测量](performance.md) | [发布检查](release.md)

以下命令使用 PowerShell 7，在含 `CMakeLists.txt` 的项目根目录执行。已验证 Windows 11 x64。其他平台的构建和分发尚未验证。

## 准备工具链

| 工具 | 要求 | 已验证的配置 |
| --- | --- | --- |
| Qt | 6.8 或更高，Widgets、Svg，运行测试还需要 Test | Qt 6.11.1，MinGW 64 位 |
| C++ | 支持 C++20，架构和 ABI 与 Qt 套件一致 | MinGW 13.1 x64 |
| 构建工具 | CMake 3.21 或更高，以下命令使用 Ninja | CMake 4.4.0，Ninja 1.12.1 |
| Rust | 支持 2024 edition 的稳定版 Rust 和 Cargo | Rust 1.99，`x86_64-pc-windows-msvc` |

可以从 [Qt](https://www.qt.io/download)、[CMake](https://cmake.org/download/) 和 [Rust](https://rustup.rs/) 获取工具。使用 Rust MSVC 工具链时还需要 Visual Studio C++ 生成工具和 Windows SDK。Qt 应用和 Rust 动态库通过 C 接口通信，因此可分别使用 MinGW 和 MSVC。

## 用 Python 构建和打包

脚本面向 Windows x64 和 Qt MinGW 64 位套件，使用 Python 3.11 或更高版本的标准库。制作 Setup 还需要 [Inno Setup](https://jrsoftware.org/inno-setup/downloads)，已验证 6.7.4。安装包需要管理员授权，默认安装到系统的 64 位 Program Files 目录。用户运行成品时无需安装这些工具。

```powershell
$env:QTDIR = "C:\Qt\6.11.1\mingw_64"
python scripts/build_windows.py
python scripts/package_windows.py
```

首次构建需要联网下载未缓存的 Rust 依赖。两个脚本均可用 `--version` 查看应用版本，或用 `--help` 查看选项。版本取自 `CMakeLists.txt` 的 `project(... VERSION ...)`。

| 步骤 | 输入和输出 |
| --- | --- |
| 构建 | 配置 Ninja Release，编译 C++ 和 Rust，默认运行 CTest。主程序和原生库位于 `build/windows-x64/`，`windows-build.json` 记录版本、构建环境和文件哈希，仅供本地打包使用。 |
| 打包 | 读取同一次构建的记录，检查版本与哈希，调用 `tools/package.ps1 -StageOnly` 部署 Qt 和许可证，最后调用 Inno Setup。生成 `dist/windows/YYMarkdownReader-0.4.2-windows-x64-setup.exe` 和 `.exe.sha256`。 |

- `--qt-dir` 优先于 `QTDIR`。都未指定时依次检查 PATH 中的 `windeployqt` 和项目 CMake 缓存。默认在 Qt 安装树的 `Tools` 中查找 Ninja 和配套 MinGW。可用 `--mingw-dir` 手动指定工具链。
- `--offline` 仅使用本机 Cargo 缓存。优先使用 `CARGO_HOME`，其次为已有的 `build/cargo-home`，最后为当前用户的 `.cargo`。用 `-j 4` 限制并行编译任务。仅在本地快速验证时使用 `--skip-tests`。
- 如需自定义构建目录，两个命令传入相同的 `--build-dir`。更换 Qt 套件或编译器时请用新目录。
- 如未找到编译器，用 `--iscc "C:\Program Files (x86)\Inno Setup 6\ISCC.exe"` 或 `ISCC` 环境变量指定路径。脚本还会检查 `build/inno/ISCC.exe`、PATH 和常见安装位置。
- 打包时用 `--output-dir` 另选目录。已有同名输出时脚本会停止，确认需要替换时加 `--force`。安装程序默认不签名。发布前核对[发布检查](release.md)。

## 手动构建

按本机环境修改 Qt 根目录、套件和工具路径。若已配置正确的 `PATH`，可省略相应行。使用独立的 `build` 目录，保持源码目录干净。

```powershell
$base = "C:\Qt"
$qt = "$base\6.11.1\mingw_64"
$env:PATH = "$qt\bin;$base\Tools\mingw1310_64\bin;$base\Tools\Ninja;$env:PATH"
Get-Command cmake, ninja, g++, cargo, rustc, windeployqt
rustc -vV

cmake -S . -B build -G Ninja "-DCMAKE_PREFIX_PATH=$qt" -DCMAKE_BUILD_TYPE=Release
$env:CARGO_HOME = "$PWD\build\cargo-home"
$env:CARGO_NET_OFFLINE = $null
cargo fetch --manifest-path native/Cargo.toml --locked
$env:CARGO_NET_OFFLINE = "true"
cmake --build build --parallel
ctest --test-dir build --output-on-failure
.\build\YYMarkdownReader.exe .\docs\editing.md
```

首次获取 Rust 依赖需要网络。项目将依赖版本固定在 `native/Cargo.lock`。如果使用已有的 Cargo 缓存，可以省略设置 `CARGO_HOME` 的行。后续构建和打包请使用同一缓存。重新打开终端后需重新设置上述路径和环境变量。

- 默认构建应用和测试。只构建应用时，可在配置命令中加入 `-DBUILD_TESTING=OFF`。此时没有测试和性能探针目标。
- Rust 模块由 CMake 自动构建为 Release 动态库，并将 `inkpage_render.dll` 复制到程序目录。单独复制 EXE 无法得到完整应用。
- 测试使用 Qt offscreen 平台和临时设置目录。一个 CTest 条目会运行多个 Qt Test 用例。

## 修改后验证

```powershell
cmake --build build --parallel
ctest --test-dir build --output-on-failure
cargo fmt --manifest-path native/Cargo.toml --check
git diff --check
```

需要检查界面时，可在运行测试前设置 `$env:INKPAGE_SNAPSHOTS = "$PWD\build\screens"`。确认截图不含个人信息后，再按需更新 `docs/split.png` 或 `docs/editing.png`。性能探针需单独构建，参见[测量方法](performance.md)。

## 制作 Windows 便携包

当前脚本面向 Windows x64、单配置 Release 构建。保持与构建时相同的 Qt、MinGW 和 Cargo 环境。下例用于本机试用。**准备公开发布时，请先按[发布检查](release.md)重新构建，减少二进制中残留的本机路径。**

```powershell
.\tools\package.ps1 -BuildDir build -OutputDir dist\0.4.2
Get-FileHash -Algorithm SHA256 -LiteralPath dist\0.4.2\YYMarkdownReader-win64.zip
```

脚本使用 `windeployqt` 部署运行库和插件，并复制中文翻译、原生模块、文档、示例及许可证。输出包括程序目录、ZIP 和同名的 `.zip.sha256` 校验文件。若已有同名输出，请为 `-OutputDir` 指定新路径。公开分发前按[发布检查](release.md)核对压缩包。

## 常见构建问题

| 现象 | 检查方法 |
| --- | --- |
| CMake 找不到 Qt6 或 Svg | 检查 `$qt\lib\cmake\Qt6`，确认安装了对应套件的 Qt Svg 模块。 |
| 链接错误或 Qt DLL 版本不符 | 检查 `Get-Command g++, windeployqt` 的结果。切换 Qt 套件、编译器或生成器时使用新构建目录。 |
| Rust 找不到链接器或 Windows SDK | 用 `rustc -vV` 查看主机工具链，检查 MSVC 生成工具与 Windows SDK。 |
| Cargo 离线模式缺少依赖 | 确认 `CARGO_HOME`，临时将 `CARGO_NET_OFFLINE` 设为 `$null`，重新执行带 `--locked` 的获取命令。 |
| 公式或图表没有排版 | 检查程序旁的原生模块和 Qt SVG 运行库，打开[图文示例](graphics.md)复测。 |
