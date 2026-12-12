# YY Markdown Reader

[简体中文](README.md) | [Build instructions in Chinese](docs/build.md) | [License](LICENSE)

A native Markdown reader and editor built with C++20 and Qt 6 Widgets. It renders math and Mermaid diagrams offline through a Rust library loaded on demand. It does not embed a browser or require Node.js.

![Source and rendered Markdown side by side](docs/split.png)

## Run on Windows

Version 0.4.4 targets Windows 11 x64. The interface is in Simplified Chinese.

The x64 installer requires administrator approval and installs for all users in `C:\Program Files\YY Markdown Reader` by default. Each account keeps its own preferences and choice of default Markdown app.

If you have the older per-user installation, uninstall it in Windows Settings first. Your documents and preferences are preserved. For subsequent upgrades, save your work, close the reader and run the newer installer. For portable use, extract the entire `YYMarkdownReader-win64.zip` archive and run `YYMarkdownReader.exe`. Open a UTF-8 Markdown file with `Ctrl+O` or drag it into the window.

| Shortcut | Mode | What you can do |
| --- | --- | --- |
| Ctrl+1 | Source | Edit Markdown syntax directly. |
| Ctrl+2 | Split | Edit source alongside the rendered preview. |
| Ctrl+3 | Preview | Read without editing. |
| Ctrl+4 | Live editing, experimental | Edit paragraphs, table cells and nested lists in place. Double-click rendered math or diagrams to edit their source. |

Click the width button to the left of Search to move the slider or enter a percentage from 20% to 100%. The column follows the available preview space when you resize the window, open the outline or move the split divider. You can also drag either edge of the column and double-click to restore the 80% default. Preview, split and live editing share this preference.

Try the [editing sample](docs/editing.md) or [math and diagram sample](docs/graphics.md). Press `Ctrl+,` to change fonts, colors and the background. Live editing updates the underlying Markdown and shares its undo history. Switch to source mode for edits across paragraphs or table cells, link destinations and unsupported markup.

## Build from source

Use CMake 3.21+, Ninja, a C++20 compiler matching your Qt 6.8+ kit, Qt Widgets, Svg and Test, plus Rust and Cargo with 2024 edition support. The tested Windows configuration uses MinGW for Qt and the MSVC Rust toolchain with Visual Studio C++ Build Tools and the Windows SDK.

With Python 3.11+ and the Qt MinGW kit, set `QTDIR` to your kit directory. Run `python scripts/build_windows.py` to build and test. With Inno Setup 6.7.4 available, run `python scripts/package_windows.py` for a versioned installer and SHA-256 file under `dist/windows`.

For a manual build, run these commands from the project root in PowerShell with the toolchain on your PATH. Adjust the Qt path first.

```powershell
$qt = "C:\Qt\6.11.1\mingw_64"
$env:PATH = "$qt\bin;$env:PATH"
cmake -S . -B build -G Ninja "-DCMAKE_PREFIX_PATH=$qt" -DCMAKE_BUILD_TYPE=Release
cargo fetch --manifest-path native/Cargo.toml --locked
cmake --build build --parallel
ctest --test-dir build --output-on-failure
```

See the [performance measurements](docs/performance.md), [contribution guide](CONTRIBUTING.md) and [security reporting policy](SECURITY.md). Original project code and documentation are distributed under the [MIT License](LICENSE). Dependencies and fonts have [separate terms](THIRD_PARTY_NOTICES.md).
