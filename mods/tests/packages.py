"""Check the packaged loader entry points in a disposable non-game Windows host."""
import ctypes
from configparser import ConfigParser
from hashlib import sha256
import struct
import sys
import tempfile
from pathlib import Path
from xml.etree import ElementTree
from zipfile import ZipFile


def verify_texture_stream(module, resource_id):
    kernel = ctypes.WinDLL("kernel32")
    kernel.FindResourceW.restype = kernel.LoadResource.restype = kernel.LockResource.restype = ctypes.c_void_p
    handle = ctypes.c_void_p(module._handle)
    resource = ctypes.c_void_p(kernel.FindResourceW(handle, ctypes.c_void_p(resource_id), ctypes.c_void_p(10)))
    assert resource.value
    count = kernel.SizeofResource(handle, resource)
    loaded = ctypes.c_void_p(kernel.LoadResource(handle, resource))
    assert loaded.value
    address = kernel.LockResource(loaded)
    assert address and count >= 56
    recipe = ctypes.string_at(address, count)
    magic, length, commands, digest, literal, offset, size = struct.unpack_from("<4sII32sIII", recipe)
    dsar = recipe[56:]
    assert (magic, commands, literal, offset) == (b"PWR1", 1, 0xffffffff, 0)
    assert length == size == len(dsar) and sha256(dsar).digest() == digest
    assert struct.unpack_from("<4sI", dsar) == (b"DSAR", 0x10003)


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
        has_config = (weapon_ranges or title in ("Sharpshot Range", "Shieldwing Glide", "Climbing Assist", "Outfit Wheel", "Second Weapon Wheel") or (title == "Extended Focus" and version_tuple >= (1, 1, 0))
                      or (title == "Valor Surge Switcher" and version_tuple >= (0, 3, 0))
                      or (title == "Upgrade Shopping List" and version_tuple >= (1, 4, 0))
                      or (title == "Recover Detached Machine Parts" and version_tuple >= (1, 1, 0)))
        assert len(files) == (2 if has_config else 1)
        if has_config:
            settings = "plugins/" + ("WeaponRanges" if weapon_ranges else title.replace(" ", "")) + ".ini"
            assert files[1].get("source") == files[1].get("destination") == settings.replace("/", chr(92))
            defaults = {"Sharpshot Range": [b"RangeMetres=120"], "Recover Detached Machine Parts": [b"RangeMetres=75"],
                        "Upgrade Shopping List": [b"[Display]", b"ShowAllParts=0"],
                        "Outfit Wheel": [b"OutfitModifier=Shift" if version_tuple >= (0, 1, 1) else b"SwitchWheel=G",
                                         b"NextPage=B", b"SwitchWheel=LeftStick", b"NextPage=RightStick"],
                        "Valor Surge Switcher": [b"PreviousSurge=T", b"NextSurge=Y",
                                                 b"PreviousSurge=DPadUp", b"NextSurge=DPadDown"],
                        "Extended Focus": [b"HighlightSeconds=5"], "Shieldwing Glide": [b"[Shieldwing]", b"Gravity=-1"],
                        "Climbing Assist": [b"[Climbing]", b"UpwardSidewaysMetres=0.40", b"CameraScoreMultiplier=0.75",
                                            b"TargetHoldSeconds=0.15"]}
            if title == "Outfit Wheel" and version_tuple >= (1, 1, 0):
                ini = ConfigParser(interpolation=None)
                ini.read_string(archive.read(settings).decode("ascii"))
                assert ini["Display"].getfloat("ScalePercent") == 100
            if title == "Second Weapon Wheel":
                settings_ini = ConfigParser(interpolation=None)
                settings_ini.read_string(archive.read(settings).decode("ascii"))
                key = "L" if version_tuple >= (0, 1, 1) else "K"
                assert settings_ini["Keyboard"]["Toggle"] == key and settings_ini["Controller"]["Toggle"] == "RT"
                defaults[title] = []
            if title == "Shieldwing Glide" and version_tuple >= (1, 2, 0):
                ini = ConfigParser(interpolation=None)
                ini.read_string(archive.read(settings).decode("ascii"))
                assert dict(ini["FlyingMounts"]) == {
                    "forwardspeedpercent": "25", "divespeedpercent": "25", "hoverspeedpercent": "25"}
            if title == "Valor Surge Switcher":
                ini = ConfigParser(interpolation=None)
                ini.read_string(archive.read(settings).decode("ascii"))
                assert dict(ini["Keyboard"]) == {"previoussurge": "T", "nextsurge": "Y"}
                assert dict(ini["Controller"]) == {"previoussurge": "DPadUp", "nextsurge": "DPadDown"}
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
            if title == "Extended Focus" and version_tuple >= (1, 3, 5):
                defaults[title] += [b"SizePercent=150"]
            if title == "Extended Focus" and version_tuple >= (1, 4, 0):
                ini = ConfigParser(interpolation=None)
                ini.read_string(archive.read(settings).decode("ascii"))
                assert ini["TagDistances"].getboolean("Enabled") and ini["Rangefinder"].getboolean("Enabled")
                assert ini["FocusPing"].getboolean("WhileAimingBow")
                if version_tuple >= (1, 5, 0):
                    assert ini["ObjectTags"].getboolean("Enabled")
                if version_tuple >= (1, 7, 0):
                    assert ini["CompassWaypoint"].getboolean("Enabled")
                assert [n for n in archive.namelist() if n.endswith(".dll")] == ["plugins/ExtendedFocus.dll"]
            assert set(defaults[title]) <= set(archive.read(settings).splitlines())
        entry = files[0]
        assert entry.get("source") == entry.get("destination")
        name = entry.get("source").replace(chr(92), "/")
        dll_stems = {"Untimed Hunting Ground Stripes": "UntimedHuntingGrounds",
                     "Untimed Arena Medals": "UntimedArena",
                     "Weapon Techniques per Ammo Type": "WeaponTechniquesPerAmmoType"}
        stem = "SharpshotRange" if weapon_ranges else dll_stems.get(title, title.replace(" ", ""))
        assert name == "plugins/" + stem + ".dll"
        module = ctypes.WinDLL(str(Path(archive.extract(name, temp)).resolve()))
        try:
            if title == "Purgewater Snapmaw" and version_tuple >= (0, 2, 3):
                verify_texture_stream(module, 204)
                if version_tuple >= (0, 2, 6):
                    verify_texture_stream(module, 205)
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
