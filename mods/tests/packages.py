"""Check the packaged loader entry points in a disposable non-game Windows host."""
import ctypes
import sys
import tempfile
from pathlib import Path
from xml.etree import ElementTree
from zipfile import ZipFile


def verify(archive_path):
    from _ctypes import FreeLibrary

    with ZipFile(archive_path) as archive, tempfile.TemporaryDirectory() as temp:
        assert archive.testzip() is None
        config = ElementTree.fromstring(archive.read("fomod/ModuleConfig.xml"))
        info = ElementTree.fromstring(archive.read("fomod/info.xml"))
        title = info.findtext("Name")
        version = info.findtext("Version")
        assert title and version and config.findtext("moduleName") == title
        assert archive_path.stem in (title, f"{title}-{version}")
        files = config.findall("requiredInstallFiles/file")
        version_tuple = tuple(map(int, version.split(".")))
        weapon_ranges = title in ("Weapon Ranges", "Increased Weapon Ranges")
        has_config = (weapon_ranges or title in ("Sharpshot Range", "Shieldwing Glide", "Climbing Assist") or (title == "Extended Focus" and version_tuple >= (1, 1, 0))
                      or (title == "Recover Detached Machine Parts" and version_tuple >= (1, 1, 0)))
        assert len(files) == (2 if has_config else 1)
        if has_config:
            settings = "plugins/" + ("WeaponRanges" if weapon_ranges else title.replace(" ", "")) + ".ini"
            assert files[1].get("source") == files[1].get("destination") == settings.replace("/", chr(92))
            defaults = {"Sharpshot Range": [b"RangeMetres=120"], "Recover Detached Machine Parts": [b"RangeMetres=75"],
                        "Extended Focus": [b"HighlightSeconds=5"], "Shieldwing Glide": [b"[Shieldwing]", b"Gravity=-1"],
                        "Climbing Assist": [b"[Climbing]", b"UpwardSidewaysMetres=0.40", b"CameraScoreMultiplier=0.75",
                                            b"TargetHoldSeconds=0.15"]}
            if weapon_ranges:
                defaults[title] = [b"SharpshotBow=Stock", b"AdvancedPlasmaPrecisionArrows=Inherit",
                                   b"BracedShot=Stock", b"HighVolley=Stock"]
            if weapon_ranges and version_tuple >= (2, 0, 1):
                defaults[title] += [b"HeavyWeapons=Stock", b"[HeavyWeapons]", b"TremortuskShockCannon=Inherit",
                                    b"SlitherfangCoilBlaster=Inherit", b"PlasmaSpineLauncher=Inherit",
                                    b"DreadwingBombLauncher=Inherit", b"TremortuskPlasmaCannon=Inherit"]
                assert "plugins/WeaponRanges.local.ini" not in archive.namelist()
            if weapon_ranges and version_tuple >= (2, 1, 0):
                defaults[title] = [line.replace(b"=Stock", b"=Inherit") for line in defaults[title]]
                defaults[title] += [b"[Defaults]", b"RangeMultiplier=1.2"]
            if title == "Extended Focus" and version_tuple >= (1, 3, 0):
                defaults[title] += [b"LandRangeMetres=126", b"LandTravelSeconds=0.6", b"UnderwaterRangeMetres=250",
                                    b"UnderwaterTravelSeconds=3", b"TagRangeMetres=125", b"PatrolPathRangeMetres=125",
                                    b"TagFadeDistanceMetres=126"]
            if title == "Extended Focus" and version_tuple >= (1, 3, 3):
                defaults[title] += [b"[Rangefinder]", b"Enabled=1"]
            assert set(defaults[title]) <= set(archive.read(settings).splitlines())
        entry = files[0]
        assert entry.get("source") == entry.get("destination")
        name = entry.get("source").replace(chr(92), "/")
        legacy_stems = {"Untimed Hunting Ground Stripes": "UntimedHuntingGrounds",
                        "Untimed Arena Medals": "UntimedArena"}
        stem = "SharpshotRange" if weapon_ranges else legacy_stems.get(title, title.replace(" ", ""))
        assert name == "plugins/" + stem + ".dll"
        module = ctypes.WinDLL(str(Path(archive.extract(name, temp)).resolve()))
        try:
            slots = (ctypes.c_void_p * 5)(0, 1, 2, 3, 4)
            module.plugin_initialize.argtypes = [ctypes.POINTER(ctypes.c_void_p)]
            module.plugin_initialize.restype = None
            module.plugin_initialize(slots)
            assert slots[0] and slots[1:] == [1, 2, 3, 4]
            ctypes.WINFUNCTYPE(None)(slots[0])()
        finally:
            FreeLibrary(module._handle)
    print(f"{archive_path.name}: archive, FOMOD and loader callback passed")


if __name__ == "__main__":
    root = Path(__file__).resolve().parents[1]
    archives = [Path(path) for path in sys.argv[1:]]
    if not archives:
        sys.path.insert(0, str(root))
        from package import MODS, archive_path
        archives = [archive_path(name) for name in MODS]
    assert archives and __debug__
    for archive_path in archives:
        verify(archive_path)
