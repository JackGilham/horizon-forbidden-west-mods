"""Build the Windows x64 mod and its manual/Vortex release ZIP with Zig 0.14.1."""

import argparse
from pathlib import Path
import subprocess
import tempfile
import zipfile


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("zig", help="path to zig.exe")
    args = parser.parse_args()
    root = Path(__file__).resolve().parent
    release = root.parent / "Untimed Arena Medals.zip"
    with tempfile.TemporaryDirectory(prefix="untimed-arena-build-") as temp:
        dll = Path(temp) / "UntimedArena.dll"
        subprocess.run([
            args.zig, "cc", "-target", "x86_64-windows-gnu", "-std=c11",
            "-Wall", "-Wextra", "-Werror", "-Os", "-shared", "-s",
            str(root / "UntimedArena.c"),
            "-lbcrypt", "-o", str(dll),
        ], check=True)
        files = {"plugins/UntimedArena.dll": dll}
        for name in ("fomod/ModuleConfig.xml", "fomod/info.xml", "README.txt"):
            files[name] = root / "package" / name
        with tempfile.TemporaryDirectory(prefix="arena-zip-", dir=release.parent) as output:
            candidate = Path(output) / release.name
            with zipfile.ZipFile(candidate, "w") as archive:
                for name, path in files.items():
                    entry = zipfile.ZipInfo(name)
                    entry.external_attr = 0o100644 << 16
                    archive.writestr(entry, path.read_bytes(), compress_type=zipfile.ZIP_DEFLATED)
            candidate.replace(release)
    print(release)


if __name__ == "__main__":
    main()
