# YY Markdown Reader

YY Markdown阅读器是一款用 C++20 和 Qt 6 Widgets 编写的桌面 Markdown 阅读与编辑器。渲染使用 Qt 自带的文本排版引擎，单进程运行，无需 WebView、Chromium 或 JavaScript 运行时。

![YY Markdown阅读器的浅色并排视图](docs/split.png)

## 开始使用

Windows 用户解压 `YYMarkdownReader-win64.zip`，在解压后的目录运行 `YYMarkdownReader.exe`。请保留同目录的 DLL、插件和翻译文件。首次空启动显示一份可编辑的示例，再次查看可选择右上角的“更多”菜单。

- 把文件拖进窗口，或用“文件”菜单打开。命令行支持 `YYMarkdownReader.exe "D:\笔记\计划.md"`。
- 点击顶部的“源码”“并排”“预览”“即时编辑”切换视图。并排时可拖动中线调整宽度，右侧的同步开关控制两栏按滚动进度联动。
- 用左上角的大纲跳转到以 `#` 开头的标题。源码支持行号、语法高亮、列表续写和常用格式。选中文本后点击工具栏即可插入标记。
- 查找在源码和并排模式下搜索原文，在预览和即时编辑模式下搜索渲染文本。回车定位下一处，Shift+回车定位上一处。
- 选择“外观”切换浅色、深色或跟随系统。窗口大小、视图、分栏比例、缩放、外观和最近 10 个文件路径由 `QSettings` 保存在本机，最近文件可从菜单清空。

| 操作 | Windows 快捷键 |
| --- | --- |
| 源码、并排、预览、即时编辑 | Ctrl+1、Ctrl+2、Ctrl+3、Ctrl+4 |
| 个性化 | Ctrl+, |
| 撤销、重做 | Ctrl+Z、Ctrl+Y |
| 新建、打开、保存、另存为 | Ctrl+N、Ctrl+O、Ctrl+S、Ctrl+Shift+S |
| 查找、下一处、上一处、关闭查找 | Ctrl+F、F3、Shift+F3、Esc |
| 显示或隐藏大纲 | Ctrl+Shift+O |
| 加粗、斜体、删除线 | Ctrl+B、Ctrl+I、Ctrl+Shift+X |
| 行内代码、链接 | Ctrl+E、Ctrl+K |
| 缩放、复位 | Ctrl+滚轮、Ctrl+0 |

## 个性化

打开右上角“外观 → 个性化”或按 `Ctrl+,`。上方的样例会预览字体、主题色和背景图。点击“确定”后应用到当前窗口并保存在本机。点击“取消”放弃本次调整。

- 正文和源码可分别选择系统字体及 11 到 36 像素的基础字号。还可调整正文行高、阅读宽度和源码行号。状态栏的缩放独立生效。
- 主题色可以选预设色或打开自定义颜色选择器，影响图标、链接、标题高亮和选区。明暗模式下会调整过亮或过暗的颜色以保持可读性。
- 背景支持本地图片，可选填充、适应、平铺和不透明度。只保存文件路径。文件不可用时显示纯色背景。两栏共用一张解码后的图片，长边最多 1,920 像素。
- “恢复默认”还原原有蓝色方案、字体、17 像素正文、16 像素源码、132% 行高、890 像素阅读宽度、行号和纯色背景，保留独立的明暗模式和缩放。首次启动新版会导入旧版 InkPage 的本机设置。

## 即时编辑（试用）

按 `Ctrl+4`，直接在排版后的标题、正文、引用、列表项、表格和常见代码块中输入。也可以从“更多 → 即时编辑示例”打开[练习文档](docs/editing.md)。按 `Ctrl+3` 可返回只读预览。

![即时编辑表格和嵌套任务列表](docs/editing.png)

| 位置 | 操作 |
| --- | --- |
| 表格单元格 | 点击输入。Tab 和 Shift+Tab 前后换格，回车和 Shift+回车上下移动。最后一格按 Tab 或最后一行按回车会新增一行。 |
| 表格行列 | Ctrl+回车在下方插入行。右键可以增删行列、调整列对齐。表头和最后一列不能删除。 |
| 嵌套列表 | Tab 将当前项及其子项缩进到上一项下，Shift+Tab 减少一级缩进。可选中多个同级项一起操作。 |
| 列表续写 | 回车延续当前符号或编号，新任务默认为未完成。父项末尾回车在子项之后新增同级项。在空子项按回车可退出一级。 |
| 任务列表 | 点击复选框或使用 Ctrl+回车切换状态。 |
| 同一段或同一格内 | 可以跨粗体、斜体、删除线、行内代码和链接文字选取、替换或删除。用工具栏或 Ctrl+B 等快捷键调整样式。 |
| 公式和 Mermaid | 双击已渲染的内容修改正文，保留原来的分隔符和围栏。 |

即时编辑与源码共用保存、撤销和重做。程序只改动选区涉及的 Markdown 片段，尽量保留缩进、对齐分隔行、单元格内边距及未选中的格式。输入的表格竖线会自动转义。部分选中链接时仍保留剩余文字的目标地址，整条链接与其他文字一起被替换时会移除该链接。包含 Markdown 标记的输入会在停顿后重新排版。

每次文字编辑限于一个可定位的段落或单元格。跨单元格批量粘贴、跨段落替换、包含图形的选区和部分复杂的混合标记仍需要使用源码。图片、链接地址、解析失败的图形也请按 `Ctrl+1` 编辑。粘贴按纯文本处理。

## 文档支持

- 打开 UTF-8 文本，识别 BOM，保存时保留原 BOM 策略。按首个换行符确定 LF 或 CRLF，混合换行会被统一。无法解码或含 NUL 的文件会拒绝载入。
- 保存前对已打开的同路径文件检查 SHA-256，磁盘内容改变时提示确认。通过 `QSaveFile` 写入并提交，切换或关闭文档前询问未保存的更改。
- 预览采用 `QTextDocument::MarkdownDialectGitHub`，支持标题、强调、链接、表格、任务列表、引用和代码块。原始 HTML 按文本显示。
- 图片只读取文档所在目录及子目录。图片按钮可插入本地图片的相对路径。远程图片和无法读取的图片显示占位图。点击 HTTP 或 HTTPS 链接会打开系统浏览器。
- 大纲按常见的井号式标题生成，跳过围栏代码。下划线式标题与复杂嵌套标题可能导致跳转位置有偏差。同步滚动按比例估算。

## 数学公式与 Mermaid

选择「更多 → 公式与图表示例」即可在应用里试用，也可打开 [示例文件](docs/graphics.md)。在并排、预览和即时编辑模式下自动排版，离线可用，无需安装 TeX、Node.js 或浏览器。

| 内容 | Markdown 写法 |
| --- | --- |
| 行内公式 | `$E=mc^2$` 或 `\(a^2+b^2=c^2\)` |
| 独立公式 | `$$\frac{1}{2}$$` 或 `\[\sqrt{x}\]`，可跨行 |
| 公式代码块 | 以 `math`、`latex` 或 `tex` 标记的围栏代码块 |
| Mermaid | 以 `mermaid` 标记的围栏代码块 |

```mermaid
flowchart LR
    A[编辑] --> B[排版] --> C[预览]
```

公式使用 [RaTeX](https://github.com/erweixin/RaTeX) 与内嵌的 KaTeX 字体。图表使用 [mermaid-rs-renderer](https://github.com/1jehuang/mermaid-rs-renderer)。示例覆盖了积分、求和、矩阵、分段函数、流程图、时序图和饼图。两者支持常用语法，复杂宏、交互链接或特定样式可能与完整 LaTeX 和 Mermaid.js 有差异。请用顶层围栏书写图表。在公式中输入字面美元符号时请使用 `\$`。

图形由原生动态库生成 SVG，再由 Qt SVG 绘制成透明或带背景的图像。首次排版时短暂显示省略号。无法解析的内容回退为原文，围栏内的内容以文本显示。预览中的图形无法直接全文检索，查找公式或图表源码请切到源码或并排模式。

## 构建和验证

需要 CMake 3.21 以上、C++20 编译器、Qt 6.8 以上的 Widgets、Svg 与 Test 模块，以及支持 Rust 2024 的稳定版 Rust 和 Cargo。使用与 Qt 套件匹配的 C++ 编译器。已在 Windows 11 x64、Qt 6.11.1、MinGW 13.1、Ninja 与 Rust 1.99 MSVC x64 上验证。Rust 的 MSVC 工具链还需要 Visual Studio 的 C++ 生成工具和 Windows SDK。两个工具链通过 C 接口通信。

首次构建时 Cargo 根据 `native/Cargo.lock` 下载依赖，后续可离线构建。下面以 PowerShell 为例，请将 Qt 根目录和版本替换成本机配置。

```powershell
$base = "C:\Qt"
$qt = "$base\6.11.1\mingw_64"
$env:PATH = "$qt\bin;$base\Tools\mingw1310_64\bin;$base\Tools\Ninja;$env:PATH"
cmake -S . -B build -G Ninja "-DCMAKE_PREFIX_PATH=$qt" -DCMAKE_BUILD_TYPE=Release
$env:CARGO_HOME = "$PWD\build\cargo-home"
cargo fetch --manifest-path native/Cargo.toml --locked
$env:CARGO_NET_OFFLINE = "true"
cmake --build build --parallel
ctest --test-dir build --output-on-failure
.\build\YYMarkdownReader.exe .\README.md
```

只构建应用可在配置时传入 `-DBUILD_TESTING=OFF`。测试以 Qt 的 offscreen 平台运行，使用独立的临时设置目录。需要截图时，在运行 CTest 前设置 `$env:INKPAGE_SNAPSHOTS = "$PWD\build\screens"`。

### Windows 便携包

在项目根目录使用与构建时相同的环境运行下列命令。脚本面向 Windows x64 的单配置 Release 构建，调用 `windeployqt` 复制依赖与中文翻译。输出目录若已有同名包，请用 `-OutputDir` 指定新目录。

```powershell
.\tools\package.ps1 -BuildDir build -OutputDir dist\0.4.0
```

程序动态链接 Qt Core、Gui、Widgets 和 Svg。请随应用保留 `inkpage_render.dll`。打包脚本通过同一个 `CARGO_HOME` 离线读取依赖和许可文件。Qt、原生渲染库、字体和运行库的说明位于 `licenses`，Qt 对应版本的源码可从 [Qt 源码存档](https://download.qt.io/archive/qt/) 获取。

## 资源占用

源码使用 `QPlainTextEdit`。只看源码时释放预览文档和图形缓存。直接以预览模式打开文件时延迟创建源码排版，已编辑的文档保留撤销历史。并排输入结束后按文档长度等待 140、330 或 650 毫秒再更新预览，空闲时没有轮询。Markdown 本身仍在主线程全量解析，复杂长文可能有短暂延迟。

首次遇到公式或图表才加载原生渲染库。单个低优先级工作线程处理缺失项，相同内容和主题共用结果。过期任务的结果会丢弃。缩放和调整分栏宽度时直接缩放已有图像。图形缓存预算为 12 MiB，一份预览中的图形像素数据预算为 16 MiB，两者共享图像数据。这些数值不包括解析过程中的临时分配。

即时编辑只为当前预览建立源码映射。普通输入在当前段内调整文字位置，表格额外更新同一行的后续单元格。至少 120 个单元格的表格中，常规文字输入会临时使用一个 Qt 单行输入框。每次输入更新源码，换格、按 Esc 或失焦时更新表格排版。大表格换格、调整列、切换视图或改变文档结构时仍可能短暂延迟。

每份文档最多排版 1,024 个公式和图表。单个公式上限为 4 KiB UTF-8，单个图表上限为 16 KiB、256 行、160 个节点和 320 条边。超限时保留文本。局部图片和图形使用独立预算。

超过约 52 万个 UTF-16 代码单元或 12,000 行时暂停源码高亮。打开超过 4 MiB 的文件会提示先进入源码模式。单张图片解码前检查像素总数，目标长边最多 1,600 像素，每份预览的已接收图像数据预算为 24 MiB。Windows 默认使用 GDI 字体后端以降低内存占用。可设置 `$env:QT_QPA_PLATFORM = "windows"` 使用 Qt 的默认后端。

Windows 资源探针复用正式版窗口，使用临时设置和不显示到桌面的 1160 × 780 逻辑像素窗口。每次运行新建一个进程，首次绘制后等待 1 秒再采样，随后统计约 3 秒内的进程 CPU 时间。工作集包括驻留的共享页，私有提交量取自 `PrivateUsage`。结果会随系统缩放、字体、Qt 版本、文档结构和图片变化。

```powershell
cmake --build build --target inkpage_probe
$para = "## 标题 Markdown`n`n这里包含 **加粗**、普通文字和一段示例代码。`n`n- one`n- two`n`n"
[System.IO.File]::WriteAllText("$PWD\build\sample.md", ($para * 1000))
foreach ($mode in @("source", "split", "read", "visual")) {
    .\build\inkpage_probe.exe $mode .\build\sample.md
    .\build\inkpage_probe.exe $mode .\docs\graphics.md
}
```

下表是 0.4.0 在上述 Windows Release 环境、默认外观、125% 缩放下的单次记录。普通文件有 97,000 字节，图文示例有 882 字节，含 5 个公式和 3 张图表。探针等待后台排版完成后再采样。8 次空闲采样均未观察到 CPU 时间增量，受系统计时精度限制。结果未计入打开个性化面板、使用背景图或连续输入时的开销，未与 Electron 应用做同机对照。

| 视图 | 普通文件私有提交量 | 普通文件工作集 | 图文示例私有提交量 | 图文示例工作集 |
| --- | ---: | ---: | ---: | ---: |
| 源码 | 21.48 MiB | 50.18 MiB | 17.03 MiB | 46.32 MiB |
| 并排 | 33.98 MiB | 62.26 MiB | 36.54 MiB | 61.62 MiB |
| 预览 | 29.12 MiB | 57.48 MiB | 36.33 MiB | 60.65 MiB |
| 即时编辑 | 33.44 MiB | 62.37 MiB | 36.03 MiB | 60.94 MiB |

### 大表格输入测试

下面的探针在 1,000 行、3 列的表格中部连续输入 200 个字符，按 Esc 确认，再删除这 200 个字符并再次确认。它检查中途排版结果和最终源码，确认没有替换整份预览文档。

```powershell
$header = "| Key | 值 | 备注 |`n| :--- | ---: | :---: |`n"
$line = "| Text | 123 | **文字** |`n"
[System.IO.File]::WriteAllText("$PWD\build\cells.md", $header + ($line * 1000))
$env:INKPAGE_PROBE_TYPING = "1"
.\build\inkpage_probe.exe visual .\build\cells.md
$env:INKPAGE_PROBE_TYPING = $null
```

在同一环境下，输入前的私有提交量为 25.74 MiB，工作集为 54.57 MiB。400 次编辑和两次确认共用时 402 毫秒，进程 CPU 时间为 296.88 毫秒。这是连续发送按键事件的单次测试，不含打开文件和逐帧显示到屏幕的时间。
