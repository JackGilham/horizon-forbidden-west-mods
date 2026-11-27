"""Build the Steam 1.5.80.0 native mods and their Vortex archives."""
import argparse
from hashlib import sha256
from pathlib import Path
import subprocess
import tempfile
import zipfile
from xml.etree import ElementTree as ET

ROOT = Path(__file__).resolve().parent
MODS = {
    "UntimedHuntingGrounds": "Untimed Hunting Ground Stripes",
    "SmartStashRestock": "Smart Stash Restock",
    "RecoverDetachedMachineParts": "Recover Detached Machine Parts",
    "UpgradeShoppingList": "Upgrade Shopping List",
    "SharpshotRange": "Increased Weapon Ranges",
    "ExtendedFocus": "Extended Focus",
    "ShieldwingGlide": "Shieldwing Glide",
    "ClimbingAssist": "Climbing Assist",
    "ModSettings": "Mod Settings",
}
MINHOOK_SHA = "172708123daa0c98d20d3a980b16a50be14af243dc95dee6f79c24193ad010e4"
RELEASES = {"UntimedHuntingGrounds": "1.0.0", "RecoverDetachedMachineParts": "1.1.0",
            "SmartStashRestock": "1.0.0", "UpgradeShoppingList": "1.2.1",
            "SharpshotRange": "2.1.1", "ExtendedFocus": "1.3.3", "ShieldwingGlide": "1.1.0",
            "ClimbingAssist": "1.0.0"}
PLAYTEST_VERSIONS = {"ModSettings": "0.2.2"}


def xml(root):
    ET.indent(root)
    return b'<?xml version="1.0" encoding="utf-8"?>\n' + ET.tostring(root, encoding="utf-8") + b"\n"


def archive_path(name):
    title = MODS[name]
    version = RELEASES.get(name)
    if version:
        return ROOT / "release" / f"{title}-{version}.zip"
    return ROOT / "playtest" / f"{title}-{PLAYTEST_VERSIONS[name]}.zip"


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("zig", type=Path)
    parser.add_argument("minhook_zip", type=Path, help="upstream MinHook v1.3.4 source ZIP")
    parser.add_argument("--only", choices=MODS)
    args = parser.parse_args()
    zig = str(args.zig.resolve())
    if subprocess.check_output([zig, "version"], text=True).strip() != "0.14.1":
        raise ValueError("Expected Zig 0.14.1")
    if sha256(args.minhook_zip.read_bytes()).hexdigest() != MINHOOK_SHA:
        raise ValueError("MinHook source archive digest mismatch")
    with tempfile.TemporaryDirectory() as temporary:
        tmp = Path(temporary)
        with zipfile.ZipFile(args.minhook_zip) as source:
            source.extractall(tmp)
        dep = tmp / "minhook-1.3.4"
        for name, title in MODS.items():
            if args.only and args.only != name:
                continue
            dll = tmp / (name + ".dll")
            version = RELEASES.get(name) or PLAYTEST_VERSIONS[name]
            filename = archive_path(name)
            filename.parent.mkdir(exist_ok=True)
            flags = [zig, "cc", "-target", "x86_64-windows-gnu", "-std=c11", "-Os",
                     "-shared", "-s", "-Wall", "-Wextra", "-Werror"]
            dependency = name in {"SmartStashRestock", "RecoverDetachedMachineParts",
                                  "UpgradeShoppingList", "ExtendedFocus", "ClimbingAssist", "SharpshotRange"}
            if dependency:
                flags += ["-I", str(dep / "include")]
                for unit in ("buffer.c", "hook.c", "trampoline.c", "hde/hde64.c"):
                    flags.append(str(dep / "src" / unit))
            template = (ROOT / "version.rc.in").read_text(encoding="utf-8")
            rc = tmp / (name + ".rc")
            rc.write_text(template.replace("@TUPLE@", version.replace(".", ",") + ",0")
                          .replace("@VERSION@", version).replace("@TITLE@", title)
                          .replace("@DLL@", dll.name), encoding="ascii")
            resource = tmp / (name + ".res")
            subprocess.run([zig, "rc", "/fo", str(resource), str(rc)], check=True)
            flags.append(str(resource))
            if name == "ModSettings":
                for unit in ("Discovery", "Ini", "MenuModel"):
                    obj = tmp / (unit + ".o")
                    subprocess.run([zig, "c++", "-target", "x86_64-windows-gnu", "-std=c++17",
                                    "-Os", "-Wall", "-Wextra", "-Werror", "-c", str(ROOT / name / (unit + ".cpp")),
                                    "-o", str(obj)], check=True)
                    flags.append(str(obj))
                for unit in ("NativePane", "NativeControls", "ControlsView", "Keyboard"):
                    flags.append(str(ROOT / name / (unit + ".c")))
                flags.append("-lc++")
            if name == "SharpshotRange":
                flags.append(str(ROOT / name / "WheelRange.c"))
            if name == "ExtendedFocus":
                flags.append(str(ROOT / name / "PulseHighlights.c"))
                flags.append(str(ROOT / name / "FocusDistance.c"))
            subprocess.run(flags + [str(ROOT / name / (name + ".c")), "-lcrypt32",
                           "-lshell32", "-luser32", "-lgdi32", "-o", str(dll)], check=True)
            xsd = "http://www.w3.org/2001/XMLSchema-instance"
            ET.register_namespace("xsi", xsd)
            config = ET.Element("config", {f"{{{xsd}}}noNamespaceSchemaLocation":
                                          "http://qconsulting.ca/fo3/ModConfig5.0.xsd"})
            ET.SubElement(config, "moduleName").text = title
            files = ET.SubElement(config, "requiredInstallFiles")
            target = "plugins\\" + dll.name
            ET.SubElement(files, "file", source=target, destination=target)
            settings_stem = "WeaponRanges" if name == "SharpshotRange" else name
            settings = ROOT / name / (settings_stem + ".ini")
            if settings.is_file():
                target = "plugins\\" + settings.name
                ET.SubElement(files, "file", source=target, destination=target)
            info = ET.Element("fomod")
            ET.SubElement(info, "Name").text = title
            ET.SubElement(info, "Version").text = version
            content = {"plugins/" + dll.name: dll.read_bytes(), "fomod/info.xml": xml(info),
                       "fomod/ModuleConfig.xml": xml(config), "README.txt": (ROOT / name / "README.txt").read_bytes()}
            if dependency:
                content["MinHook-LICENSE.txt"] = (dep / "LICENSE.txt").read_bytes()
            if settings.is_file():
                content["plugins/" + settings.name] = settings.read_bytes()
            with tempfile.TemporaryDirectory(dir=filename.parent) as staging:
                candidate = Path(staging) / filename.name
                with zipfile.ZipFile(candidate, "w") as archive:
                    for item, data in content.items():
                        entry = zipfile.ZipInfo(item)
                        entry.external_attr = 0o100644 << 16
                        archive.writestr(entry, data, compress_type=zipfile.ZIP_DEFLATED)
                with zipfile.ZipFile(candidate) as archive:
                    if archive.testzip():
                        raise ValueError("Release ZIP failed its CRC check")
                candidate.replace(filename)
            print(filename, flush=True)


if __name__ == "__main__":
    main()
