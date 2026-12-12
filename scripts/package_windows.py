"""Create a machine-wide Inno Setup installer from a verified Windows build."""

import argparse
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

from build_windows import (BUILD, EXE, LIB, RECORD, ROOT, add_tools, project_version,
                           require_tool, run, sha256)


def find_iscc(requested):
    override = requested or os.getenv("ISCC")
    if override:
        compiler = Path(override).resolve()
        if compiler.is_file():
            return compiler
        raise FileNotFoundError(f"找不到 Inno Setup 编译器  {compiler}")
    candidates = [ROOT / "build/inno/ISCC.exe"]
    if found := shutil.which("ISCC.exe"):
        candidates.append(Path(found))
    for parent in ("LOCALAPPDATA", "ProgramFiles(x86)", "ProgramFiles"):
        if directory := os.getenv(parent):
            base = Path(directory) / "Programs" if parent == "LOCALAPPDATA" else Path(directory)
            candidates.extend(base / f"Inno Setup {v}/ISCC.exe" for v in (6, 7))
    for path in candidates:
        if path.is_file():
            return path
    raise FileNotFoundError("请安装 Inno Setup 6.7.4 或用 --iscc 指定 ISCC.exe")


def load_build(build, version):
    record = build / RECORD
    if not record.is_file():
        raise FileNotFoundError("缺少构建记录，请先运行 scripts/build_windows.py")
    info = json.loads(record.read_text(encoding="utf-8"))
    if not isinstance(info, dict) or not isinstance(info.get("sha256"), dict):
        raise ValueError("构建记录无效，请重新构建")
    if info["version"] != version:
        raise ValueError(f"当前项目为 {version}，构建记录为 {info['version']}，请重新构建")
    for name in (EXE, LIB):
        if sha256(build / name) != info["sha256"][name]:
            raise ValueError(f"{name} 已变化，请重新构建")
    if not info["tested"]:
        print("此构建跳过了测试。", file=sys.stderr)
    return info


def verify_version(powershell, path, version):
    # Pass the file as data so special characters in the path cannot change the command.
    script = (
        "$v = [Diagnostics.FileVersionInfo]::GetVersionInfo($env:YY_VERSION_FILE); "
        "'{0}.{1}.{2}.{3}' -f $v.FileMajorPart,$v.FileMinorPart,$v.FileBuildPart,$v.FilePrivatePart; "
        "'{0}.{1}.{2}.{3}' -f $v.ProductMajorPart,$v.ProductMinorPart,$v.ProductBuildPart,$v.ProductPrivatePart"
    )
    values = subprocess.check_output(
        [powershell, "-NoProfile", "-NonInteractive", "-Command", script],
        env={**os.environ, "YY_VERSION_FILE": str(path)}, text=True
    ).splitlines()
    if values != [version + ".0"] * 2:
        raise ValueError(f"{path.name} 的文件或产品版本与 {version} 不一致")


def main():
    version = project_version()
    parser = argparse.ArgumentParser(description=f"打包 YY Markdown Reader {version} (Windows x64)")
    parser.add_argument("--version", action="version", version=version)
    parser.add_argument("--build-dir", type=Path, default=BUILD, help="build_windows.py 的构建目录")
    parser.add_argument("--output-dir", type=Path, default=ROOT / "dist/windows", help="输出目录，默认 dist/windows")
    parser.add_argument("--iscc", type=Path, help="Inno Setup 编译器 ISCC.exe")
    parser.add_argument("--force", action="store_true", help="允许替换同版本安装包及其校验文件")
    args = parser.parse_args()
    if sys.platform != "win32":
        parser.error("请在 Windows 上运行")
    build, output = args.build_dir.resolve(), args.output_dir.resolve()
    target = output / f"YYMarkdownReader-{version}-windows-x64-setup.exe"
    checksum = target.with_suffix(".exe.sha256")
    if not args.force and (target.exists() or checksum.exists()):
        parser.error("同版本输出已存在，请指定其他 --output-dir 或使用 --force")
    info = load_build(build, version)
    compiler = find_iscc(args.iscc)
    env = os.environ.copy()
    qt_bin = Path(info["qt"]) / "bin"
    mingw = Path(info["mingw"])
    for tool in (qt_bin / "windeployqt.exe", mingw / "g++.exe"):
        if not tool.is_file():
            raise FileNotFoundError(f"原构建工具已变动，请重新构建  {tool}")
    add_tools(env, qt_bin, mingw)
    env["CARGO_HOME"] = info["cargo_home"]
    env["CARGO_NET_OFFLINE"] = "true"
    powershell = shutil.which("pwsh") or require_tool("powershell", env)
    verify_version(powershell, build / EXE, version)

    output.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=output, prefix="stage-") as temp:
        stage = Path(temp) / "YYMarkdownReader"
        run([powershell, "-NoProfile", "-NonInteractive", "-File", ROOT / "tools/package.ps1",
             "-BuildDir", build, "-OutputDir", temp, "-StageOnly"], env)
        run([compiler, "/Qp", f"/DAppVersion={version}", f"/DStageDir={stage}",
             f"/O{temp}", f"/F{target.stem}", ROOT / "scripts/windows.iss"], env)
        installer = Path(temp) / target.name
        verify_version(powershell, installer, version)
        digest = Path(temp) / checksum.name
        digest.write_text(f"{sha256(installer)}  {target.name}\n", encoding="ascii", newline="\n")
        # On Windows rename also protects against a concurrent build creating the same file.
        if args.force:
            installer.replace(target)
            digest.replace(checksum)
        else:
            installer.rename(target)
            digest.rename(checksum)
    print(f"打包完成  {version}  {target}\nSHA-256  {checksum}")


if __name__ == "__main__":
    try:
        main()
    except (OSError, ValueError, KeyError, subprocess.CalledProcessError) as error:
        sys.exit(f"打包失败  {error}")
