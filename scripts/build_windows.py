"""Build and test the 64-bit Windows Release with the Qt MinGW kit."""

import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]
BUILD = ROOT / "build" / "windows-x64"
RECORD = "windows-build.json"
EXE = "YYMarkdownReader.exe"
LIB = "inkpage_render.dll"


def project_version():
    cmake = (ROOT / "CMakeLists.txt").read_text(encoding="utf-8")
    match = re.search(r"(?im)^\s*project\s*\(\s*YYMarkdownReader\s+VERSION\s+(\d+\.\d+\.\d+)\s", cmake)
    if not match or any(int(n) > 65535 for n in match[1].split(".")):
        raise ValueError("CMake 项目版本应为 major.minor.patch，每段在 0 到 65535 之间")
    return match[1]


def sha256(path):
    with path.open("rb") as stream:
        return hashlib.file_digest(stream, "sha256").hexdigest()


def run(args, env):
    # On Windows CreateProcess searches the parent's PATH before applying env.
    args = [require_tool(str(args[0]), env), *args[1:]]
    print("+", subprocess.list2cmdline(args), flush=True)
    subprocess.run(args, cwd=ROOT, env=env, check=True)


def add_tools(env, *dirs):
    env["PATH"] = os.pathsep.join([*(str(d) for d in dirs), env.get("PATH", "")])


def require_tool(name, env):
    path = shutil.which(name, path=env["PATH"])
    if not path:
        raise FileNotFoundError(f"找不到 {name}，请检查 PATH 和 docs/build.md")
    return path


def find_qt(requested, build):
    qt = requested or os.getenv("QTDIR")
    if not qt:
        deploy = shutil.which("windeployqt")
        if deploy:
            qt = Path(deploy).parents[1]
    if not qt:
        for directory in (build, ROOT / "build", ROOT / "build-release"):
            cache = directory / "CMakeCache.txt"
            if cache.is_file():
                match = re.search(r"(?m)^Qt6_DIR:PATH=(.+)$", cache.read_text(encoding="utf-8"))
                if match and Path(match[1]).is_dir():
                    qt = Path(match[1]).parents[2]
                    break
    if not qt or not (Path(qt) / "bin/windeployqt.exe").is_file():
        raise FileNotFoundError("请用 --qt-dir 指定 Qt 6 MinGW 套件目录，例如 C:\\Qt\\6.11.1\\mingw_64")
    return Path(qt).resolve()


def find_mingw(qt, requested):
    if requested:
        result = requested.resolve()
        if result.name.lower() != "bin":
            result /= "bin"
    else:
        config = (qt / "mkspecs/qconfig.pri").read_text(encoding="utf-8")
        gcc = dict(re.findall(r"QT_GCC_(MAJOR|MINOR|PATCH)_VERSION\s*=\s*(\d+)", config))
        if "MAJOR" not in gcc:
            raise ValueError("请选择 MinGW 64 位 Qt 套件")
        version = "".join(gcc.get(k, "0") for k in ("MAJOR", "MINOR", "PATCH"))
        result = qt.parent.parent / "Tools" / f"mingw{version}_64" / "bin"
        if not result.is_dir() and shutil.which("g++"):
            result = Path(shutil.which("g++")).parent
    if not (result / "g++.exe").is_file():
        raise FileNotFoundError("请用 --mingw-dir 指定与 Qt 匹配的 MinGW 目录")
    return result


def build_environment(qt, mingw, build, offline):
    env = os.environ.copy()
    add_tools(env, qt / "bin", mingw, qt.parent.parent / "Tools/Ninja")
    for name in ("cmake", "ninja", "cargo", "rustc"):
        require_tool(name, env)
    cache = ROOT / "build/cargo-home"
    home = Path(env.get("CARGO_HOME") or (cache if cache.is_dir() else Path.home() / ".cargo")).resolve()
    env["CARGO_HOME"] = str(home)
    if offline:
        env["CARGO_NET_OFFLINE"] = "true"

    # Remap paths in all dependencies, including Rust panic messages.
    rust = subprocess.check_output(["rustc", "--print", "sysroot"], env=env, text=True).strip()
    flags = env.get("CARGO_ENCODED_RUSTFLAGS", "\x1f".join(env.get("RUSTFLAGS", "").split()))
    maps = [(Path.home(), "/home"), (ROOT, "/project"), (build, "/build"),
            (home, "/cargo"), (rust, "/rust")]
    env["CARGO_ENCODED_RUSTFLAGS"] = "\x1f".join(filter(None, [
        flags, *(f"--remap-path-prefix={path}={alias}" for path, alias in maps)
    ]))
    return env


def main():
    version = project_version()
    parser = argparse.ArgumentParser(description=f"构建 YY Markdown Reader {version} (Windows x64)")
    parser.add_argument("--version", action="version", version=version)
    parser.add_argument("--build-dir", type=Path, default=BUILD, help="构建目录，默认 build/windows-x64")
    parser.add_argument("--qt-dir", type=Path, help="Qt 6 MinGW 套件目录，默认读取 QTDIR、PATH 或 CMake 缓存")
    parser.add_argument("--mingw-dir", type=Path, help="MinGW 套件或 bin 目录")
    parser.add_argument("--jobs", "-j", type=int, default=min(8, os.cpu_count() or 1), help="并行编译任务数")
    parser.add_argument("--offline", action="store_true", help="仅使用本地 Cargo 缓存")
    parser.add_argument("--skip-tests", action="store_true", help="只构建程序，跳过测试")
    args = parser.parse_args()
    if sys.platform != "win32" or args.jobs < 1:
        parser.error("请在 Windows 上运行，并指定正整数并行任务数")
    build = args.build_dir.resolve()
    if build == ROOT:
        parser.error("请使用独立构建目录")
    qt = find_qt(args.qt_dir, build)
    mingw = find_mingw(qt, args.mingw_dir)
    env = build_environment(qt, mingw, build, args.offline)
    if not subprocess.check_output([mingw / "g++.exe", "-dumpmachine"], text=True).startswith("x86_64-"):
        raise ValueError("需要 x64 MinGW 编译器")

    print(f"YY Markdown Reader {version} (Windows x64 Release)", flush=True)
    record = build / RECORD
    record.unlink(missing_ok=True)
    run(["cmake", "-S", ROOT, "-B", build, "-G", "Ninja", "-DCMAKE_BUILD_TYPE=Release",
         f"-DCMAKE_PREFIX_PATH={qt.as_posix()}", f"-DQt6_DIR={qt.as_posix()}/lib/cmake/Qt6",
         f"-DCMAKE_CXX_COMPILER={mingw.as_posix()}/g++.exe",
         f"-DBUILD_TESTING={'OFF' if args.skip_tests else 'ON'}"], env)
    run(["cmake", "--build", build, "--parallel", str(args.jobs)], env)
    if not args.skip_tests:
        run(["ctest", "--test-dir", build, "--output-on-failure"], env)
    info = {"version": version, "qt": str(qt), "mingw": str(mingw),
            "cargo_home": env["CARGO_HOME"], "tested": not args.skip_tests,
            "sha256": {name: sha256(build / name) for name in (EXE, LIB)}}
    record.write_text(json.dumps(info, indent=2) + "\n", encoding="utf-8")
    print(f"构建完成  {version}  {build / EXE}")


if __name__ == "__main__":
    try:
        main()
    except (OSError, ValueError, subprocess.CalledProcessError) as error:
        sys.exit(f"构建失败  {error}")
