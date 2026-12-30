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


def read_resource(module, resource_id):
    kernel = ctypes.WinDLL("kernel32")
    kernel.FindResourceW.restype = kernel.LoadResource.restype = kernel.LockResource.restype = ctypes.c_void_p
    handle = ctypes.c_void_p(module._handle)
    resource = ctypes.c_void_p(kernel.FindResourceW(handle, ctypes.c_void_p(resource_id), ctypes.c_void_p(10)))
    assert resource.value
    count = kernel.SizeofResource(handle, resource)
    loaded = ctypes.c_void_p(kernel.LoadResource(handle, resource))
    assert loaded.value
    address = kernel.LockResource(loaded)
    assert address and count
    return ctypes.string_at(address, count)


def verify_texture_stream(module, resource_id):
    recipe = read_resource(module, resource_id)
    assert len(recipe) >= 56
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
        combined_wheel = title == "Outfit and Valor Surge Wheel"
        outfit_wheel = combined_wheel or title == "Outfit Wheel"
        # The combined release replaces the old wheel in place, including its INI.
        stem = "OutfitWheel" if outfit_wheel else title.replace(" ", "")
        challenges = title == "Untimed Challenges"
        if challenges:
            stem = "UntimedArena"
        crafting = title in ("Faster Crafting", "Better Crafting")
        has_config = (weapon_ranges or outfit_wheel or crafting or title in ("Sharpshot Range", "Shieldwing Glide", "Faster Mounts", "Climbing Assist", "Second Weapon Wheel", "Fluid Melee Combat") or (title == "Extended Focus" and version_tuple >= (1, 1, 0))
                      or challenges or (title == "Valor Surge Switcher" and version_tuple >= (0, 3, 0))
                      or (title == "Upgrade Shopping List" and version_tuple >= (1, 4, 0))
                      or (title == "Recover Detached Machine Parts" and version_tuple >= (1, 1, 0)))
        assert len(files) == (2 if has_config else 1)
        if has_config:
            settings = "plugins/" + ("WeaponRanges" if weapon_ranges else stem) + ".ini"
            assert files[1].get("source") == files[1].get("destination") == settings.replace("/", chr(92))
            defaults = {"Sharpshot Range": [b"RangeMetres=120"], "Recover Detached Machine Parts": [b"RangeMetres=75"],
                        "Upgrade Shopping List": [b"[Display]", b"ShowAllParts=0"],
                        "Valor Surge Switcher": [b"PreviousSurge=T", b"NextSurge=Y",
                                                 b"PreviousSurge=DPadUp", b"NextSurge=DPadDown"],
                        "Extended Focus": [b"HighlightSeconds=5"], "Shieldwing Glide": [b"[Shieldwing]", b"Gravity=-1"],
                        "Climbing Assist": [b"[Climbing]", b"UpwardSidewaysMetres=0.40", b"CameraScoreMultiplier=0.75",
                                            b"TargetHoldSeconds=0.15"]}
            if challenges:
                ini = ConfigParser(interpolation=None)
                ini.read_string(archive.read(settings).decode("ascii"))
                assert ini.sections() == ["Arena", "HuntingGrounds", "MeleePits"]
                for section in ini.sections():
                    assert dict(ini[section]) == {"untimed": "On", "hideclock": "On"}
                assert sorted(archive.namelist()) == sorted([
                    "plugins/UntimedArena.dll", settings, "README.txt", "fomod/info.xml", "fomod/ModuleConfig.xml"])
                assert archive.read("README.txt").decode("utf-8").splitlines()[0] == f"{title} {version}"
                defaults[title] = []
            if outfit_wheel:
                defaults[title] = [b"OutfitModifier=Shift" if version_tuple >= (0, 1, 1) else b"SwitchWheel=G",
                                   b"NextPage=B", b"SwitchWheel=LeftStick", b"NextPage=RightStick"]
            if combined_wheel:
                readme = archive.read("README.txt").decode("utf-8")
                assert readme.splitlines()[0] == f"{title} {version}"
                assert "[Wheels]\nOutfits=1\nValorSurges=0" in readme.replace("\r\n", "\n")
            if outfit_wheel and version_tuple >= (1, 1, 0):
                ini = ConfigParser(interpolation=None)
                ini.read_string(archive.read(settings).decode("ascii"))
                assert ini["Display"].getfloat("ScalePercent") == 100
                if combined_wheel and version_tuple >= (1, 2, 7):
                    assert ini["Display"]["OutfitWeaves"] == "Full"
                    assert ini["Display"]["OutfitSkills"] == "Full"
                    assert ini["Display"]["ValorSurgeEffects"] == "1"
                if combined_wheel or version_tuple >= (1, 9, 1):
                    assert ini["Wheels"]["RememberCategory"] == "On"
                if combined_wheel or version_tuple >= (1, 9, 0):
                    assert ini["Wheels"].getboolean("Outfits") and ini["Wheels"].getboolean("ValorSurges")
                    assert ini["Keyboard"]["SwitchCategory"] == "T"
                    assert ini["Controller"]["SwitchCategory"] == "DPadUp"
                    assert [n for n in archive.namelist() if n.startswith("plugins/")] == [
                        "plugins/OutfitWheel.dll", "plugins/OutfitWheel.ini"]
            if title == "Fluid Melee Combat":
                ini = ConfigParser(interpolation=None)
                ini.read_string(archive.read(settings).decode("ascii"))
                assert ini["Combat"]["Preset"] == "Fluid"
                if version_tuple >= (0, 6, 0):
                    assert ini["Keyboard"]["Parry"] == ("CapsLock" if version_tuple >= (0, 8, 0) else "Mouse4")
                    assert ini["Controller"]["Parry"] == ("Auto" if version_tuple >= (0, 18, 0) else "Unbound")
                    if version_tuple >= (0, 18, 0):
                        assert ini["Controller"].getint("ComboWindowMs") == 80
                        assert ini["Controller"].getboolean("Rumble")
                        assert ini["Controller"].getint("RumblePercent") == 100
                    arc = 180 if version_tuple >= (0, 10, 0) else 120
                    window, cooldown = (220, 1000) if version_tuple >= (0, 12, 2) else (200, 600)
                    follow = 100
                    if version_tuple >= (0, 14, 0):
                        window, follow = 350, 350
                        assert ini["Parry"].getboolean("AIBreather")
                        assert ini["Parry"].getboolean("HoldGuard")
                    if version_tuple >= (0, 16, 0):
                        arc = 360
                        assert ini["Parry"].getint("GuardCostPercent") == 30
                    for key, expected in (("WindowMs", window), ("CooldownMs", cooldown), ("FrontArcDegrees", arc),
                                          ("FollowThroughMs", follow), ("StaggerSeverity", 75),
                                          ("CounterWindowMs", 1200), ("CounterBonusPercent", 50)):
                        assert ini["Parry"].getint(key) == expected
                    for key in ("InterruptSwing", "ShieldwingEffect", "ImpactFlash", "StaggerHumans",
                                "StaggerLight", "StaggerMedium"):
                        assert ini["Parry"].getboolean(key)
                    assert ini["Parry"].getint("ShieldwingMs") == 180
                    assert ini["Parry"].getint("ExitWindowMs") == 120
                    if version_tuple >= (0, 13, 0):
                        assert ini["Parry"].getboolean("CancelOnSpearAttack")
                        for key, expected in (("SuccessCooldownMs", 300), ("TraceAfterMs", 600),
                                              ("ImpactPauseMs", 45), ("DirectionalBlockPercent", 100),
                                              ("ShieldTiltDegrees", 18), ("FlashSpreadPercent", 100),
                                              ("HeavyCompressionPercent", 45)):
                            assert ini["Parry"].getint(key) == expected
                    if version_tuple >= (0, 9, 0):
                        assert ini["Parry"].getboolean("ImpactSound")
                        assert ini["Parry"].getint("CueRetryMs") == 100
                        assert ini["Parry"].getint("BlockBlendMs") == (45 if version_tuple >= (0, 11, 0) else 110)
                        assert ini["Parry"].getfloat("EffectHeight") == 1.35
                        assert ini["Parry"].getfloat("EffectForward") == .65
                        assert ini["Parry"].getfloat("EffectLeft") == .38
                    else:
                        assert ini["Parry"].getfloat("EffectHeight") == 1.15
                        assert ini["Parry"].getfloat("EffectForward") == .55
                features = (
                    "dodgereserve", "unlimiteddodges", "extendedroll", "activerecovery",
                    "attackcancels", "lightimpact", "lighthandling", "directionalswitch")
                if version_tuple >= (0, 2, 0):
                    features += ("shorterknockdowns", "windupcancels", "speardamage")
                    assert ini["Spear"].getint("BaseDamageBonusPercent") == 50
                    assert ini["Recovery"].getint("MaxKnockdownMs") == 550
                    assert ini["Recovery"].getint("FreshInputMs") == 250
                    assert ini["Recovery"].getint("StandUpCutPercent") == 70
                    assert ini["Recovery"].getint("LongStandUpCutPercent") == 70
                    if version_tuple >= (0, 3, 0):
                        features += ("grounddodge", "activehitcancels")
                        assert ini["Attack"].getint("WindupDelayMs") == 0
                        assert ini["Attack"].getint("MissRecoveryMs") == 0
                        assert ini["Attack"].getint("HeavyCutPercent") == 100
                        assert ini["Recovery"].getint("GroundedDelayMs") == 180
                        if version_tuple >= (0, 4, 0):
                            features += ("directrollcancel", "attackspeed")
                            assert ini["Attack"].getint("SpeedBonusPercent") == 15
                            if version_tuple >= (0, 5, 0):
                                assert ini["Dodge"].getint("RampMs") == 60
                                assert ini["Dodge"].getint("TaperMs") == 420
                            else:
                                assert ini["Dodge"].getint("RampMs") == 90
                            assert ini["Dodge"].getint("CatchUpPercent") == 75
                            assert ini["Dodge"].getint("CatchUpSpeed") == 6
                            assert ini["Dodge"].getint("CatchUpEaseMs") == 100
                        else:
                            assert ini["Dodge"].getint("RampMs") == 180
                        assert ini["Dodge"].getint("ExtraTravelPercent") == 50
                        assert ini["Dodge"].getint("RequestPulseMs") == 160
                    else:
                        assert ini["Attack"].getint("WindupDelayMs") == 50
                        assert ini["Attack"].getint("MissRecoveryMs") == 100
                        assert ini["Attack"].getint("HeavyCutPercent") == 70
                    assert ini["Dodge"].getint("HoldMs") == 250
                else:
                    assert ini["Recovery"].getint("FreshInputMs") == 150
                    assert ini["Attack"].getint("HeavyCutPercent") == 30
                if version_tuple >= (0, 6, 0):
                    features += ("parry",)
                if version_tuple >= (0, 7, 0):
                    features += ("airdodge", "directgroundroll")
                    assert ini["Dodge"].getint("ExtraInvulnerabilityMs") == (175 if version_tuple >= (0, 17, 1) else 100)
                    assert ini["AirDodge"].getfloat("DistanceMetres") == (2.4 if version_tuple >= (0, 8, 0) else 1.5)
                    assert ini["AirDodge"].getint("DurationMs") == 200
                    assert ini["AirDodge"].getint("DeadzonePercent") == 15
                    assert ini["Parry"].getboolean("Animation")
                    if version_tuple >= (0, 15, 0):
                        assert ini["Parry"]["ShieldMotion"] == "Blast"
                    rise, fade = (110, 180) if version_tuple >= (0, 9, 0) else (80, 120)
                    if (0, 11, 0) <= version_tuple < (0, 12, 0):
                        rise = 85
                    for key, expected in (("RaiseMs", rise), ("DeflectMs", 300 if version_tuple >= (0, 19, 0) else 230), ("LowerMs", fade),
                                          ("AnimationPercent", 90)):
                        assert ini["Parry"].getint(key) == expected
                if version_tuple >= (0, 8, 0):
                    features += ("earlygetup",)
                    assert ini["Recovery"].getint("MinimumFloorMs") == 250
                if version_tuple >= (0, 10, 0):
                    features += ("slamrecovery",)
                    assert ini["Dodge"].getint("SlamDelayMs") == 0
                    assert ini["Parry"].getboolean("ShieldwingModel")
                    assert ini["Parry"].getfloat("ShieldWidthMetres") == 2.24
                    assert ini["Parry"].getint("ShieldImpactMs") == (
                        450 if version_tuple >= (0, 20, 0) else 300 if version_tuple >= (0, 19, 0) else 190 if version_tuple >= (0, 11, 0) else 120)
                    assert ini["Parry"].getint("ShieldCollapseMs") == (100 if version_tuple >= (0, 12, 0) else 50)
                    assert ini["Parry"].getint("ImpactLifetimeMs") == 1000
                if version_tuple >= (0, 11, 0):
                    for key, expected in (("StepMetres", .25), ("StepMs", 150), ("ArmDrivePercent", 95),
                                          ("TorsoDrivePercent", 100), ("ShieldPulsePercent", 12),
                                          ("ShieldRecoilMetres", .08), ("ImpactRiseMs", 40),
                                          ("ImpactSettleMs", 120), ("FlashForwardMetres", .1)):
                        assert ini["Parry"].getfloat(key) == expected
                if version_tuple >= (0, 12, 0):
                    assert ini["Parry"].getint("FootworkPercent") == 100
                    assert ini["Parry"].getint("FloorGraceMs") == (70 if version_tuple >= (0, 12, 1) else 0)
                if version_tuple >= (0, 19, 0):
                    push = (1.4, 550) if version_tuple >= (0, 20, 0) else (.35, 280)
                    for key, expected in (("ReactionPercent", 100), ("PushbackMetres", push[0]), ("PushbackMs", push[1])):
                        assert ini["Parry"].getfloat(key) == expected
                if version_tuple >= (0, 20, 0):
                    for key, expected in (("ReactionMs", 650), ("HitStopMs", 140), ("CameraKickPercent", 100), ("ValorPoints", 8)):
                        assert ini["Parry"].getfloat(key) == expected
                    assert ini["Parry"]["ValorText"] == "Parry"
                assert dict(ini["Features"]) == dict.fromkeys(features, "Auto")
                assert ini["Combat"].getboolean("Diagnostics")
                assert ini["Dodge"].getint("Reserve") == 150
                assert ini["Spear"].getint("LightImpactMs") == 100
                assert sorted(archive.namelist()) == sorted([
                    "plugins/FluidMeleeCombat.dll", settings, "MinHook-LICENSE.txt",
                    "README.txt", "fomod/info.xml", "fomod/ModuleConfig.xml"])
                defaults[title] = []
            if crafting:
                if title == "Better Crafting":
                    readme = archive.read("README.txt").decode("utf-8")
                    assert readme.splitlines()[0] == f"{title} {version}"
                    assert "playtest" not in readme.lower() and "Faster Crafting" not in readme
                    assert sorted(archive.namelist()) == sorted([
                        "plugins/BetterCrafting.dll", "plugins/BetterCrafting.ini", "MinHook-LICENSE.txt",
                        "README.txt", "fomod/info.xml", "fomod/ModuleConfig.xml"])
                ini = ConfigParser(interpolation=None)
                ini.read_string(archive.read(settings).decode("ascii"))
                sections = ["Ammo", "Tools"]
                if version_tuple >= (0, 1, 1):
                    sections.append("Workbench")
                    assert ini["Workbench"]["Enabled"] == "On"
                assert ini.sections() == sections
                for section in ini.sections():
                    assert ini[section].getfloat("SpeedMultiplier") == 2.0
                    assert ini[section]["CraftToLimit"] == "On"
                if title == "Better Crafting" and version_tuple >= (1, 0, 2):
                    assert ini["Ammo"]["UseStash"] == ini["Workbench"]["UseStash"] == "1"
                    assert "UseStash" not in ini["Tools"]
                    assert "UseStash=0" in readme and "UseStash=1" in readme
                defaults[title] = []
            if title == "Second Weapon Wheel":
                settings_ini = ConfigParser(interpolation=None)
                settings_ini.read_string(archive.read(settings).decode("ascii"))
                key = "L" if version_tuple >= (0, 1, 1) else "K"
                assert settings_ini["Keyboard"]["Toggle"] == key and settings_ini["Controller"]["Toggle"] == "RT"
                defaults[title] = []
            if title == "Faster Mounts":
                ini = ConfigParser(interpolation=None)
                ini.read_string(archive.read(settings).decode("ascii"))
                riding = ("walk", "trot", "canter", "gallop", "dash")
                flying = ("ground", "forward", "climb", "dive", "hover")
                modes = {"Charger": riding, "Bristleback": riding, "Clawstrider": ("walk", "jog", "fastjog"),
                         "Sunwing": flying, "Waterwing": flying + ("swim", "swimup", "swimdown", "underwaterhover"),
                         "Skiff": ("forward", "reverse")}
                assert ini.sections() == ["General", *modes]
                assert dict(ini["General"]) == {"enableduringraces": "Off"}
                for mount, keys in modes.items():
                    assert dict(ini[mount]) == {key + "speedpercent": "30" for key in keys}
                assert sorted(archive.namelist()) == sorted([
                    "plugins/FasterMounts.dll", settings, "README.txt", "fomod/info.xml", "fomod/ModuleConfig.xml"])
                assert archive.read("README.txt").decode("utf-8").splitlines()[0] == f"{title} {version} | Playtest"
                defaults[title] = []
            if title == "Shieldwing Glide" and version_tuple >= (1, 3, 0):
                ini = ConfigParser(interpolation=None)
                ini.read_string(archive.read(settings).decode("ascii"))
                assert ini.sections() == ["Shieldwing"] and dict(ini["Shieldwing"]) == {"gravity": "-1"}
                assert sorted(archive.namelist()) == sorted([
                    "plugins/ShieldwingGlide.dll", settings, "README.txt", "fomod/info.xml", "fomod/ModuleConfig.xml"])
            if title == "Shieldwing Glide" and (1, 2, 0) <= version_tuple < (1, 3, 0):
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
                     "Dual Subtitles - English and French": "DualSubtitles",
                     "Weapon Techniques per Ammo Type": "WeaponTechniquesPerAmmoType"}
        stem = "SharpshotRange" if weapon_ranges else dll_stems.get(title, stem)
        assert name == "plugins/" + stem + ".dll"
        module = ctypes.WinDLL(str(Path(archive.extract(name, temp)).resolve()))
        try:
            if stem == "DualSubtitles":
                assert sorted(archive.namelist()) == sorted([
                    name, "README.txt", "MinHook-LICENSE.txt", "fomod/info.xml", "fomod/ModuleConfig.xml"])
                table = read_resource(module, 201)
                assert struct.unpack_from("<4sI", table) == (b"UDS1", 57010)
                assert sha256(table).hexdigest() == "86536aaf0be9fbcea8c478995156a3de4a6e7c2770591473a3cc6bd7c267c1e7"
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
        info = ElementTree.parse(root.parent / "native" / "package" / "fomod" / "info.xml")
        native_release = root / "release" / f"{info.findtext('Name')}-{info.findtext('Version')}.zip"
        if native_release.is_file():
            archives.append(native_release)
    assert archives and __debug__
    for archive_path in archives:
        verify(archive_path)
