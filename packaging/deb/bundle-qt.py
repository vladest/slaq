"""Stage a relocatable Linux Qt SDK runtime for Slaq's CPack install tree."""
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys


def copy_qml_module(source, target):
    def ignore(directory, names):
        # Nested modules are selected independently by qmlimportscanner.
        return [name for name in names if name.endswith((".debug", ".qmltypes"))
                or name == "designer" or (Path(directory) / name / "qmldir").is_file()]

    shutil.copytree(source, target, dirs_exist_ok=True, ignore=ignore)


def bundle(executable, scanner, sources, destination):
    sdk = scanner.parent.parent
    modules = json.loads(subprocess.check_output(
        [scanner, "-rootPath", sources, "-importPath", sdk / "qml"]))
    binaries = [executable]
    for module in modules:
        path = Path(module.get("path", ""))
        if module["type"] == "module" and path.is_relative_to(sdk / "qml"):
            copy_qml_module(path, destination / path.relative_to(sdk))
            binaries.extend(path.glob("*.so"))

    patterns = [
        "platforms/libqxcb.so", "platforms/libqwayland.so", "platforms/libqoffscreen.so",
        "platformthemes/*.so", "imageformats/*.so", "iconengines/*.so",
        "multimedia/*.so", "tls/*.so", "networkinformation/*.so", "xcbglintegrations/*.so",
        "wayland-decoration-client/*.so", "wayland-graphics-integration-client/*.so",
        "wayland-shell-integration/*.so",
    ]
    for pattern in patterns:
        for plugin in (sdk / "plugins").glob(pattern):
            target = destination / plugin.relative_to(sdk)
            target.parent.mkdir(parents=True, exist_ok=True)
            shutil.copy2(plugin, target)
            binaries.append(plugin)

    # ldd resolves the transitive closure. Keep system libraries under apt's
    # control and copy SDK libraries by SONAME, including SDK-supplied ICU/FFmpeg.
    libdir = destination / "lib"
    libdir.mkdir(exist_ok=True)
    env = dict(os.environ, LC_ALL="C", LD_LIBRARY_PATH=str(sdk / "lib"))
    libraries = {}
    for binary in binaries:
        output = subprocess.check_output(["ldd", binary], env=env, text=True)
        for line in output.splitlines():
            name, separator, location = line.strip().partition(" => ")
            if not separator:
                continue
            if location == "not found":
                raise RuntimeError(f"{binary}: missing {name}")
            path = Path(location.split(" (", 1)[0]).resolve()
            if path.is_relative_to(sdk / "lib"):
                libraries[name] = path
    for name, path in libraries.items():
        shutil.copy2(path, libdir / name)


if __name__ == "__main__":
    bundle(*(Path(arg).absolute() for arg in sys.argv[1:]))
