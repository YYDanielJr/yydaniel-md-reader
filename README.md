# YY Markdown Reader

[English](README.en.md) | [使用指南](docs/usage.md) | [从源码构建](docs/build.md) | [更新记录](CHANGELOG.md)

YY Markdown阅读器是一款原生桌面 Markdown 阅读与编辑器。可以在源码和排版后的正文之间切换，也可以并排查看两者。应用使用 C++20 和 Qt 6 Widgets，公式与 Mermaid 图表可离线渲染，无需 WebView、浏览器或 Node.js。

![并排视图，左侧编辑 Markdown 源码，右侧同步显示排版结果](docs/split.png)

## 开始使用

当前版本为 **0.4.4**。已在 Windows 11 x64 上验证，界面为简体中文。

1. 在 **Releases** 中选择 Windows x64 的 `setup.exe` 安装包，或下载 `YYMarkdownReader-win64.zip` 完整解压。只有源码时，请按[构建指南](docs/build.md)编译。
2. 从开始菜单启动，或运行解压后的 `YYMarkdownReader.exe`。拖入 UTF-8 编码的 Markdown 文件，或按 `Ctrl+O` 打开。
3. 首次启动可直接编辑示例。右上角“更多”菜单提供[即时编辑练习](docs/editing.md)和[公式与图表示例](docs/graphics.md)。

| 视图 | 快捷键 | 适合的操作 |
| --- | --- | --- |
| 源码 | `Ctrl+1` | 编辑原始标记、链接地址和复杂结构 |
| 并排 | `Ctrl+2` | 边写边看，可调整分栏宽度和同步滚动 |
| 预览 | `Ctrl+3` | 只读浏览，配合大纲和查找阅读长文 |
| 即时编辑（试用） | `Ctrl+4` | 直接修改正文、表格和嵌套列表，双击公式或图表编辑内容 |

## 写作与阅读

- **即时编辑**与源码共用撤销记录。修改只写回对应的源码片段。跨段落替换、跨单元格批量粘贴和部分复杂标记请在源码中处理。
- **预览宽度**按预览栏的可用空间计算。点击查找图标左侧的宽度按钮，拖动滑条或输入 20% 到 100% 的整数。也可直接拖动正文两侧，双击边缘恢复默认的 80%。
- **个性化**可分别设置正文和源码的字体与字号，还能调整正文行高、预览宽度、主题色和本地背景图。按 `Ctrl+,` 打开设置。
- **保存**保留 UTF-8 BOM 策略和常见换行格式。覆盖已打开的文件前会检查磁盘内容是否变化。混合换行将统一处理。
- **渲染**使用 Qt 文本排版引擎。首次遇到公式或图表时按需加载 Rust 原生模块。本地图片仅从文档目录及其子目录读取。

安装版需要管理员授权，默认安装到 `C:\Program Files\YY Markdown Reader`，供所有用户使用。从旧的个人安装版迁移时，请先卸载旧版。之后可直接运行新版安装包升级。详见[安装、升级与使用指南](docs/usage.md)和[内存、CPU 测量及复现方法](docs/performance.md)。

## 开发与反馈

构建需要 CMake 3.21+、C++20、Qt 6.8+ 和支持 Rust 2024 的工具链。准备好 Python 3.11+、Qt MinGW 套件及 Inno Setup 后，可按[构建指南](docs/build.md)生成安装包。

```powershell
python scripts/build_windows.py
python scripts/package_windows.py
```

提交问题或改动前请阅读[贡献指南](CONTRIBUTING.md)。涉及安全或隐私的问题请按[安全报告说明](SECURITY.md)私下反馈。

## 许可证

项目原创代码和文档采用 [MIT 许可证](LICENSE)。Qt、原生渲染依赖及字体各自的许可见[第三方声明](THIRD_PARTY_NOTICES.md)。
