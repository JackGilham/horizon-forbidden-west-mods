"""Build Untimed Challenges and optionally the legacy Arena-only installer."""

import argparse
from pathlib import Path
import subprocess
import tempfile
import zipfile
from xml.etree import ElementTree


def archive(release, files):
    # On Windows a move from a private temp directory retains its restrictive
    # permissions. Stage directly beside the final ZIP to inherit the release ACL.
    with tempfile.NamedTemporaryFile(dir=release.parent, prefix="arena-", suffix=".tmp", delete=False) as output:
        candidate = Path(output.name)
    try:
        with zipfile.ZipFile(candidate, "w") as zipped:
            for name, path in files.items():
                entry = zipfile.ZipInfo(name)
                entry.external_attr = 0o100644 << 16
                zipped.writestr(entry, path.read_bytes(), compress_type=zipfile.ZIP_DEFLATED)
        with zipfile.ZipFile(candidate) as zipped:
            if zipped.testzip():
                raise ValueError(f"{release.name} failed its CRC check")
        candidate.replace(release)
    finally:
        candidate.unlink(missing_ok=True)
    print(release)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("zig", help="path to Zig 0.14.1 zig.exe")
    parser.add_argument("--standalone-csc", type=Path, help="optional path to the .NET SDK Roslyn csc.dll")
    parser.add_argument("--framework-refs", type=Path, help=".NET Framework reference assembly directory for the standalone build")
    args = parser.parse_args()
    if bool(args.standalone_csc) != bool(args.framework_refs):
        parser.error("provide both --standalone-csc and --framework-refs to build the standalone ZIP")
    if subprocess.check_output([args.zig, "version"], text=True).strip() != "0.14.1":
        raise ValueError("Expected Zig 0.14.1")
    root = Path(__file__).resolve().parent
    release_folder = root.parent / "mods" / "release"
    release_folder.mkdir(exist_ok=True)
    info = ElementTree.parse(root / "package" / "fomod" / "info.xml")
    title = info.findtext("Name")
    version = info.findtext("Version")
    with tempfile.TemporaryDirectory(prefix="untimed-arena-build-") as temp:
        dll = Path(temp) / "UntimedArena.dll"
        rc = dll.with_suffix(".rc")
        res = dll.with_suffix(".res")
        template = (root.parent / "mods" / "version.rc.in").read_text(encoding="utf-8")
        rc.write_text(template.replace("@TUPLE@", version.replace(".", ",") + ",0")
                      .replace("@VERSION@", version).replace("@TITLE@", title)
                      .replace("@DLL@", dll.name), encoding="ascii")
        subprocess.run([args.zig, "rc", "/fo", res, rc], check=True)
        subprocess.run([
            args.zig, "cc", "-target", "x86_64-windows-gnu", "-std=c11",
            "-Wall", "-Wextra", "-Werror", "-Os", "-shared", "-s",
            str(root / "UntimedArena.c"), str(res),
            "-lbcrypt", "-o", str(dll),
        ], check=True)
        files = {"plugins/UntimedArena.dll": dll,
                 "plugins/UntimedArena.ini": root / "package" / "plugins" / "UntimedArena.ini"}
        for name in ("fomod/ModuleConfig.xml", "fomod/info.xml", "README.txt"):
            files[name] = root / "package" / name
        archive(release_folder / f"{title}-{version}.zip", files)
        if args.standalone_csc:
            exe = dll.with_suffix(".exe")
            references = ("mscorlib", "System", "System.Windows.Forms")
            subprocess.run(["dotnet", args.standalone_csc, "/nologo", "/noconfig", "/nostdlib+",
                            "/warn:4", "/warnaserror+", "/deterministic+", "/optimize+", "/target:winexe",
                            "/platform:x64", f"/out:{exe}",
                            *(f"/reference:{args.framework_refs / (name + '.dll')}" for name in references),
                            root.parent / "UntimedArena.cs"], check=True)
            archive(release_folder / "Untimed Arena Medals-1.0.2-Standalone.zip",
                    {exe.name: exe, "README.txt": root / "standalone-readme.txt"})


if __name__ == "__main__":
    main()
