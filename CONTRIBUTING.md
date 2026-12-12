# 参与 YY Markdown Reader

[项目首页](README.md) | [构建与测试](docs/build.md) | [安全问题](SECURITY.md)

欢迎提交可复现的问题、文档修正和代码改动。提交前可以先搜索已有的 Issue 和拉取请求。

## 反馈问题

请写明程序版本、系统版本、当前视图、复现步骤、预期和实际结果。文档相关问题请尽量提供能复现的最短 Markdown 片段。涉及即时编辑时，请附上编辑前、期望保存和实际保存的源码，并说明光标或选区位置。

分享前请移除真实姓名、文件路径、私密正文和内部链接。可能涉及安全漏洞时，请按[安全问题报告](SECURITY.md)私下联系维护者。

## 提交改动

1. 从当前开发分支创建独立分支。一次改动聚焦一个问题，并说明会影响哪些视图。
2. 参照[构建指南](docs/build.md)准备环境。C++ 与 Qt 界面位于 `src/`，原生渲染库位于 `native/`，回归测试位于 `tests/test_inkpage.cpp`。
3. 沿用四空格缩进和现有命名方式。保留 Qt 原生渲染和离线能力。引入依赖前说明用途、体积、资源开销和许可。
4. 文件保存以 Markdown 源码为准。即时编辑只修改能可靠定位的部分。涉及读写、选区或视图切换时，补充撤销、重做、保存后重开以及未改动文字的测试。
5. 功能、快捷键或限制有变化时，同步[使用指南](docs/usage.md)和相应示例。新增随包文档时，检查 `tools/package.ps1` 中的文件清单。

## 验证

完成首次配置后，在仓库根目录执行适用于本次改动的检查。

```powershell
cmake --build build --parallel
ctest --test-dir build --output-on-failure
cargo fmt --manifest-path native/Cargo.toml --check
git diff --check
git diff --cached --check
```

- 仅改文档时，检查本地链接、图片和示例。内置示例也会编入应用，改动后需要重新构建。
- 涉及界面时，请附脱敏截图并注明系统缩放比例。涉及性能时，请提供[测量条件和前后结果](docs/performance.md)。
- 更新 Rust 依赖时提交对应的 `native/Cargo.lock`，核对[第三方声明](THIRD_PARTY_NOTICES.md)和打包结果。
- 拉取请求中简述改动、验证结果和未覆盖的场景。请确认有权贡献所提交的内容，并保留适用的许可与署名。项目原创部分使用 [MIT 许可证](LICENSE)。
