# 第三方组件与许可

[项目首页](README.md) | [项目许可证](LICENSE) | [发布检查](docs/release.md)

YY Markdown Reader 的原创部分采用 MIT 许可证。以下组件及其上游依赖分别适用各自的许可。本页说明 0.4.4 的依赖来源和随包文件位置，完整文本以相应版本的许可文件为准。以下相对路径从安装目录或便携包解压目录开始。

Windows 安装程序使用 [Inno Setup](https://jrsoftware.org/) 制作，保留安装器内的上游版权信息。Python 和 Inno Setup 编译器仅在构建、打包时使用。

## Qt 与运行库

| 组件 | 在本项目中的用途 | 随 Windows 版本提供的资料 |
| --- | --- | --- |
| [Qt 6](https://www.qt.io/) | 动态链接 Core、Gui、Widgets、Svg，使用 Windows 平台插件、图像插件、样式和中文翻译。Qt Test 仅用于测试。 | `licenses/Qt.txt` 来自打包使用的 Qt 套件 |
| [MinGW-w64](https://www.mingw-w64.org/) 和 [GCC](https://gcc.gnu.org/) | Windows MinGW 版本的 C++、异常处理及线程运行库 | `licenses/gcc/`、`licenses/mingw-w64/` 和 `licenses/winpthreads/`，按实际套件复制 |

Windows 参考构建使用 Qt 6.11.1。Qt 提供多种许可选项，各模块和其中的第三方代码可能有不同条款。发布者需按所用套件核对 [Qt 许可说明](https://doc.qt.io/qt-6/licensing.html)和[开源分发要求](https://www.qt.io/development/open-source-lgpl-obligations)。可从 [Qt 源码存档](https://download.qt.io/archive/qt/)查找对应版本。

如果按 LGPLv3 分发 Qt，请随发行版提供适用的许可文本、明确的 Qt 使用声明和对应库的完整源码，或按适用条款提供有效的源码获取方式。保留用户替换兼容动态库的能力。打包脚本不会自动提供 Qt 的对应源码或代替发布者作出书面承诺。

## 公式、图表和字体

Rust 模块 `inkpage_render` 通过 C 接口与应用通信。直接依赖列在 `native/Cargo.toml`，确切解析版本见 `native/Cargo.lock`。

| 组件 | 用途 | 许可证和随包文件 |
| --- | --- | --- |
| [RaTeX](https://github.com/erweixin/RaTeX) 0.1.16 | 公式解析、排版与 SVG 输出 | MIT，`licenses/native/RaTeX-LICENSE.txt` |
| [mermaid-rs-renderer](https://github.com/1jehuang/mermaid-rs-renderer) 0.3.1 | Mermaid 解析、布局与 SVG 输出 | MIT，`licenses/native/mermaid-rs-renderer-0.3.1-LICENSE` |
| [KaTeX 字体](https://github.com/KaTeX/KaTeX) | 由 `ratex-katex-fonts` 提供公式字形 | SIL Open Font License 1.1，`licenses/native/FONT_NOTICE.txt` 和 `licenses/native/OFL.txt` |

仓库内的 `native/RaTeX-LICENSE.txt` 是上游声明。打包时会保留原文，并单独复制字体说明和许可。字体许可与 RaTeX 的代码许可不同。

## 核对具体版本

在已获取依赖的构建环境中运行以下命令，查看当前目标的依赖树及包元数据。

```powershell
cargo tree --manifest-path native/Cargo.toml --locked --offline
cargo metadata --manifest-path native/Cargo.toml --format-version 1 --locked --offline
```

随包的 `licenses/native/packages.txt` 列出打包时按 Rust 主机平台解析出的外部包、版本、声明的许可和仓库地址。打包脚本还会收集各依赖根目录的许可与版权文件。变更依赖、Qt 插件或工具链时，应按实际分发内容重新核对清单。
