# 墨页 InkPage

墨页是一款用 C++20 和 Qt 6 Widgets 编写的桌面 Markdown 阅读与编辑器。渲染使用 Qt 自带的文本排版引擎，单进程运行，无需 WebView、Chromium 或 JavaScript 运行时。

![墨页的浅色并排视图](docs/split.png)

## 开始使用

Windows 用户解压 `InkPage-win64.zip`，在解压后的目录运行 `InkPage.exe`。请保留同目录的 DLL、插件和翻译文件。首次空启动显示一份可编辑的示例，再次查看可选择右上角的“更多”菜单。

- 把文件拖进窗口，或用“文件”菜单打开。命令行支持 `InkPage.exe "D:\笔记\计划.md"`。
- 点击顶部的“源码”“并排”“预览”切换视图。并排时可拖动中线调整宽度，右侧的同步开关控制两栏按滚动进度联动。
- 用左上角的大纲跳转到以 `#` 开头的标题。源码支持行号、语法高亮、列表续写和常用格式。选中文本后点击工具栏即可插入标记。
- 查找在源码和并排模式下搜索原文，在预览模式下搜索渲染文本。回车定位下一处，Shift+回车定位上一处。
- 选择“外观”切换浅色、深色或跟随系统。窗口大小、视图、分栏比例、缩放、外观和最近 10 个文件路径由 `QSettings` 保存在本机，最近文件可从菜单清空。

| 操作 | Windows 快捷键 |
| --- | --- |
| 源码、并排、预览 | Ctrl+1、Ctrl+2、Ctrl+3 |
| 新建、打开、保存、另存为 | Ctrl+N、Ctrl+O、Ctrl+S、Ctrl+Shift+S |
| 查找、下一处、上一处、关闭查找 | Ctrl+F、F3、Shift+F3、Esc |
| 显示或隐藏大纲 | Ctrl+Shift+O |
| 加粗、斜体、删除线 | Ctrl+B、Ctrl+I、Ctrl+Shift+X |
| 行内代码、链接 | Ctrl+E、Ctrl+K |
| 缩放、复位 | Ctrl+滚轮、Ctrl+0 |

## 文档支持

- 打开 UTF-8 文本，识别 BOM，保存时保留原 BOM 策略。按首个换行符确定 LF 或 CRLF，混合换行会被统一。无法解码或含 NUL 的文件会拒绝载入。
- 保存前对已打开的同路径文件检查 SHA-256，磁盘内容改变时提示确认。通过 `QSaveFile` 写入并提交，切换或关闭文档前询问未保存的更改。
- 预览采用 `QTextDocument::MarkdownDialectGitHub`，支持标题、强调、链接、表格、任务列表、引用和代码块。原始 HTML 按文本显示。未实现 Mermaid、数学公式排版或代码语言高亮。任务状态在源码中编辑。
- 图片只读取文档所在目录及子目录。图片按钮可插入本地图片的相对路径。远程图片和无法读取的图片显示占位图。点击 HTTP 或 HTTPS 链接会打开系统浏览器。
- 大纲按常见的井号式标题生成，跳过围栏代码。下划线式标题与复杂嵌套标题可能导致跳转位置有偏差。同步滚动按比例估算。

## 构建和验证

需要 CMake 3.21 以上、C++20 编译器、Qt 6.8 以上的 Widgets 与 Test 模块。使用与 Qt 套件匹配的编译器。已在 Windows 11 x64、Qt 6.11.1、MinGW 13.1 和 Ninja 上验证。下面以 PowerShell 为例，请将 Qt 根目录和版本替换成本机配置。

```powershell
$base = "C:\Qt"
$qt = "$base\6.11.1\mingw_64"
$env:PATH = "$qt\bin;$base\Tools\mingw1310_64\bin;$base\Tools\Ninja;$env:PATH"
cmake -S . -B build -G Ninja "-DCMAKE_PREFIX_PATH=$qt" -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
ctest --test-dir build --output-on-failure
.\build\InkPage.exe .\README.md
```

只构建应用可在配置时传入 `-DBUILD_TESTING=OFF`。测试以 Qt 的 offscreen 平台运行，使用独立的临时设置目录。需要截图时，在运行 CTest 前设置 `$env:INKPAGE_SNAPSHOTS = "$PWD\build\screens"`。

### Windows 便携包

在项目根目录使用与构建时相同的环境运行下列命令。脚本面向 Windows x64 的单配置 Release 构建，调用 `windeployqt` 复制依赖与中文翻译。输出目录若已有同名包，请用 `-OutputDir` 指定新目录。

```powershell
.\tools\package.ps1 -BuildDir build -OutputDir dist
```

程序动态链接 Qt Core、Gui、Widgets。Windows 包包含 Qt 运行库、Qt 插件和编译器运行库。随附说明位于 `licenses`，Qt 对应版本的源码可从 [Qt 源码存档](https://download.qt.io/archive/qt/) 获取。

## 资源占用

源码使用 `QPlainTextEdit`。只看源码时释放预览文档。直接以预览模式打开文件时延迟创建源码排版，已编辑的文档保留撤销历史。并排输入结束后按文档长度等待 140、330 或 650 毫秒再更新预览，空闲时没有轮询。预览更新仍在主线程全量解析，复杂长文可能有短暂延迟。

超过约 52 万个 UTF-16 代码单元或 12,000 行时暂停源码高亮。打开超过 4 MiB 的文件会提示先进入源码模式。单张图片解码前检查像素总数，目标长边最多 1,600 像素，每份预览的已接收图像数据预算为 24 MiB。Windows 默认使用 GDI 字体后端以降低内存占用。可设置 `$env:QT_QPA_PLATFORM = "windows"` 使用 Qt 的默认后端。

Windows 资源探针复用正式版窗口，使用临时设置和不显示到桌面的 1160 × 780 逻辑像素窗口。每次运行新建一个进程，首次绘制后等待 1 秒再采样，随后统计约 3 秒内的进程 CPU 时间。工作集包括驻留的共享页，私有提交量取自 `PrivateUsage`。结果会随系统缩放、字体、Qt 版本、文档结构和图片变化。

```powershell
cmake --build build --target inkpage_probe
$para = "## 标题 Markdown`n`n这里包含 **加粗**、普通文字和一段示例代码。`n`n- one`n- two`n`n"
[System.IO.File]::WriteAllText("$PWD\build\sample.md", ($para * 1000))
foreach ($mode in @("source", "split", "read")) {
    .\build\inkpage_probe.exe $mode .\build\sample.md
}
```

在上述 Windows Release 环境、125% 缩放和 97,000 字节测试文件下的单次记录如下。空闲时未观察到 CPU 时间增量，受系统计时精度限制。未与 Electron 应用做同机对照。

| 视图 | 私有提交量 | 工作集 |
| --- | ---: | ---: |
| 源码 | 21.60 MiB | 49.75 MiB |
| 并排 | 35.96 MiB | 62.53 MiB |
| 预览 | 28.95 MiB | 56.96 MiB |
