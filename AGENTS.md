# YY Markdown阅读器维护指南

## 项目结构

- `src/main.cpp` 负责进程初始化、本地化和命令行文件打开。
- `src/mainwindow.*` 负责四种模式、文件操作、快捷键、查找、大纲、同步滚动和延迟刷新。
- `src/editor.*` 实现源码编辑、行号、按块高亮、Markdown 标记操作和按需载入。
- `src/preview.*` 负责 Qt 原生 Markdown 排版、文档生命周期、链接和图片处理。
- `src/liveedit.*` 管理即时编辑、输入法、光标、快捷键和大表格临时输入框。`src/liveblocks.cpp` 识别段落并处理列表树。`src/livemap.*` 管理字面文字区间和行内标记边界。`src/livetable.*` 处理表格映射、行列和对齐。只在即时编辑模式创建映射，保留视图编号 0 到 3 的含义。
- `src/expressions.*` 在 Markdown 解析前识别数学公式、Mermaid、显式换行和受保护的代码区。`src/preview.cpp` 和 `src/livemap.cpp` 共用换行识别结果，保留 `MarkdownNoHTML`。改动换行逻辑时需检查硬换行、软换行、代码、表格、续行映射和保存结果。`src/graphics.*` 在后台调用动态库，使用 Qt SVG 绘制图形，管理缓存和过期任务。
- `native/` 是 Rust 原生模块。`src/lib.rs` 用 C 接口封装 RaTeX 和 mermaid-rs-renderer。依赖固定在 `Cargo.lock`。`docs/graphics.md` 同时用于内置示例和回归测试。
- `src/documentfile.*` 处理 UTF-8、换行、外部修改检测和原子保存。
- `src/appearance.*` 维护颜色、字体、矢量图标和持久化外观设置。`src/preferences.*` 提供个性化面板。预览调整时使用临时副本，确认后保存。背景图应限制解码尺寸并在两栏间共享。`assets/` 保存 Windows 图标、版本资源和内置示例。
- `tests/test_inkpage.cpp` 使用 Qt Test。`scripts/build_windows.py` 编译和测试，`scripts/package_windows.py` 调用 `tools/package.ps1` 和 `scripts/windows.iss` 制作 Setup。`tools/` 还包含 Windows 资源探针和便携包流程。

## 修改原则

1. 以 C++20、Qt 6 Widgets 和 CMake 为基础。保持单进程、离线打开文档和 Qt 原生渲染。新增依赖前说明体积、内存与维护成本。
2. 保证编辑源码是保存内容的唯一来源。禁止从渲染结果反向生成源文件。按需载入时同样保留原文。切换视图、调整缩放和外观不应改变文档的修改状态或撤销历史。
3. 保留 UTF-8 校验、保存前的冲突提示和 `QSaveFile` 提交流程。打开失败时保留当前文档，取消对话框后不得丢失未保存更改。
4. 输入热路径避免全文复制、全量扫描和重复排版。仅在预览可见时生成预览，大纲关闭时不扫描标题。释放换下的预览文档。避免空闲轮询。
5. 界面用简短、直接的简体中文。图标按钮应有提示和可访问名称。检查亮色、暗色、窄窗口、系统缩放和中文长文件名。
6. 遵循现有四空格缩进、类型命名和 Qt 父子所有权约定。保留跨平台路径处理，把 Windows 特有逻辑放在相应条件中。
7. 原生模块通过绝对路径按需加载。只在工作线程做图形排版，在主线程修改预览文档。保留单线程、体积预算、任务取消、失败回退和本地资源限制。避免在 C 接口两侧混用内存分配器。
8. 即时编辑只修改定位可靠的源码片段。跨格式编辑保留选区外的成对标记，表格按行列映射，列表缩进要带上子项。跨单元格、对象和不明确的映射需要保护。图形更新、输入法预编辑和排版变化不得触发源码写回。新增语法要覆盖重复内容、保存、撤销、重做和未触及的原文。
9. 大表格输入框仅在编辑当前格时存在，输入立即写回源码。改动该路径后按 `docs/performance.md` 使用 `INKPAGE_PROBE_TYPING`，检查快速输入和确认后的内容。保持 `docs/editing.md`、`docs/editing.png` 和便携包同步。

## 验证和交付

- 依照 `docs/build.md` 配置与 Qt 套件匹配的 C++ 工具链，执行 `cmake --build build --parallel` 和 `ctest --test-dir build --output-on-failure`。测试只使用临时目录和独立设置。
- 原生模块使用 Rust 2024 和 Cargo，构建与打包使用同一个 `CARGO_HOME`。修改 Rust 代码后运行 `cargo fmt --manifest-path native/Cargo.toml --check`。更新依赖时检查锁文件、字体许可和打包清单。
- 文件格式、保存、视图切换、快捷键和渲染行为的改动应补充回归测试。改布局时设置 `INKPAGE_SNAPSHOTS` 输出截图并检查。更新示例或主要布局后同步 `docs/split.png`。
- 涉及大文档或资源占用时，按 `docs/performance.md` 在相同缩放、构建类型和样本下分别运行四种模式的 `inkpage_probe`。说明测试环境和测量口径。
- 功能或限制变化时同步中英文 README、`docs/usage.md` 和示例。构建变化写入 `docs/build.md`，更新版本时维护 `CHANGELOG.md`。新增随包文件时同步 `tools/package.ps1` 并核对文档相对链接。
- 发布 Windows 包时按 `docs/release.md` 映射 Rust 源码路径，在全新构建目录编译并使用独立的打包输出目录。检查本机路径、校验值、解压后的依赖、中文翻译、启动和离线图形。按 `THIRD_PARTY_NOTICES.md` 核对许可与源码提供要求。
- 应用、安装器和卸载项均使用 CMake 项目版本。升级时保持 AppId、ProgID 和 `src/main.cpp` 中的运行互斥量名称稳定。安装器默认使用 64 位 Program Files、公共快捷方式和机器级候选应用注册，保留每个账户的默认选择和个人设置。不得以管理员权限执行个人安装版注册表中记录的命令。验证个人版迁移、安装、同版本修复、升级、降级拦截及卸载时使用隔离环境。
- 改动 Python 构建和打包脚本时运行 `python tests/test_windows_scripts.py`，覆盖版本、构建记录和二进制文件校验。用实际安装包核对 Windows 文件版本、产品版本和 SHA-256。
- 禁止把本机 SDK 路径、构建目录、发布包、凭据或用户设置提交到 Git。截图、样本和日志要脱敏。安全报告按 `SECURITY.md` 处理。
- 任务结束前检查 `git diff --check`、`git diff --cached --check` 和 `git status --short`，保留用户已有的改动。
