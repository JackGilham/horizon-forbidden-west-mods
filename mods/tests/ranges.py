"""Exercise both production asset observers in the same offline Windows host."""
import ctypes as c
from math import isclose
import os
from pathlib import Path
import struct
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[1]
NAMES = ("SharpshotRange", "ExtendedFocus")
FOCUS = "1d7e2a3687984392836672dac22513f0"
LAND = "f2126bf65cd84a7a97554ef408f06afd"
WATER = "ca81e610152146dd9a5b3ee86720772d"
ARROWS = {
    29: "b0c5da76a97d35efb49efb378411347d",
    2: "58c11f66402e303ab45d69aabe8869e8",
    53: "f6f6cd421554385eb5db7eabe08ca11c",
    10: "0316374dc0dd3c9fad0c6a94350a9947",
    44: "e2aead39a0e73834aaa1f7d851053686",
    23: "4a505a2689313ec2b3e61fdcc361381d",
    82: "cc8772c85773390daba4348134d1944b",
    16: "11e44dab01983ff5b5412390181aca76",
    14: "1bda14566f2339d9879f06065a81e1f0",
}


class Group(c.Structure):
    _fields_ = [("length", c.c_int), ("capacity", c.c_int), ("objects", c.POINTER(c.c_void_p))]


def build_adapters(zig, dest):
    for name in NAMES:
        # Only the test adapter supplies an image and replaces the game's no-op
        # with a counter. The registration, config reader and callback are production code.
        src = (ROOT / name / (name + ".c")).as_posix()
        adapter = dest / (name + ".c")
        pulse_stub = ("static int distance_starts, tag_starts, bow_starts, object_starts;\n"
                      "static int compass_starts;\n"
                      "void install_compass_waypoint(BYTE *g) { (void)g; ++compass_starts; }\n"
                      "__declspec(dllexport) int fixture_compass_starts(void) { return compass_starts; }\n"
                      "static float distance_size, pulse_land, pulse_water;\n"
                      "void enable_pulse_highlights(BYTE *g, float s, float land, float water) { (void)g; (void)s; pulse_land=land; pulse_water=water; }\n"
                      "__declspec(dllexport) float fixture_land(void) { return pulse_land; }\n"
                      "__declspec(dllexport) float fixture_water(void) { return pulse_water; }\n"
                      "void install_focus_distance(BYTE *g, float s) { (void)g; distance_size = s; ++distance_starts; }\n"
                      "void install_tag_distances(BYTE *g) { (void)g; ++tag_starts; }\n"
                      "void install_bow_ping(BYTE *g) { (void)g; ++bow_starts; }\n"
                      "void install_part_hold(BYTE *g) { (void)g; }\n"
                      "BOOL install_object_tags(BYTE *g) { (void)g; ++object_starts; return TRUE; }\n"
                      "void observe_tag_assets(int n, BYTE **o) { (void)n; (void)o; }\n"
                      "__declspec(dllexport) int fixture_object_starts(void) { return object_starts; }\n"
                      "__declspec(dllexport) int fixture_bow_starts(void) { return bow_starts; }\n"
                      "__declspec(dllexport) int fixture_tag_starts(void) { return tag_starts; }\n"
                      "__declspec(dllexport) int fixture_distance_starts(void) { return distance_starts; }\n"
                      "__declspec(dllexport) float fixture_distance_size(void) { return distance_size; }\n"
                      "__declspec(dllexport) float fixture_seconds(void) { return highlight_seconds(); }\n"
                      if name == "ExtendedFocus" else "void install_wheel_range(BYTE *g) { (void)g; }\n")
        adapter.write_text(f'#include "{src}"\n' + pulse_stub + """
static int count;
static void original(void *self, const struct AssetGroup *group) {
    (void)self; (void)group; ++count;
}
__declspec(dllexport) int fixture_count(void) { return count; }
__declspec(dllexport) void fixture_start(BYTE *image) {
    start_game(image);
    if ((void *)previous_group_loaded == image + 0x42700)
        previous_group_loaded = original;
}
""", encoding="utf-8")
        subprocess.run([zig, "cc", "-target", "x86_64-windows-gnu", "-std=c11", "-Os",
                        "-Wall", "-Wextra", "-Werror", "-shared", str(adapter), "-lcrypt32",
                        "-o", str(dest / (name + ".dll"))], check=True)


def exercise(folder, order, setting, expected, size, expected_size):
    game = c.create_string_buffer(0x1976000)
    base = c.addressof(game)
    events = (c.c_void_p * 3).from_buffer(game, 0x188a870)
    events[:] = [base + n for n in (0x6ae940, 0x6ae980, 0x42700)]
    if setting in ("120", "stock"):
        (folder / "WeaponRanges.ini").write_bytes((ROOT / "SharpshotRange/WeaponRanges.ini").read_bytes())
        personal = "[Families]\nSharpshotBow=120\n" if setting == "120" else "[Defaults]\nRangeMultiplier=1\n"
        (folder / "WeaponRanges.local.ini").write_text(personal, encoding="ascii")
    elif setting == "135.5":
        (folder / "WeaponRanges.ini").write_text(
            "[Families]\nHeavyWeapons=100\nSharpshotBow=100\n[HeavyWeapons]\nDreadwingBombLauncher=102\n[SharpshotBow]\nPlasmaPrecisionArrows=88\n"
            "AdvancedPlasmaPrecisionArrows=72\nTearPrecisionArrows=92\n[Techniques]\nBracedShot=Stock\n", encoding="ascii")
        (folder / "WeaponRanges.local.ini").write_text(
            "[Families]\nHeavyWeapons=130\nSharpshotBow=135.5\n"
            "[HeavyWeapons]\nDreadwingBombLauncher=Inherit\nPlasmaSpineLauncher=Stock\n"
            "TremortuskShockCannon=110.5\n[SharpshotBow]\nPlasmaPrecisionArrows=Inherit\n"
            "AdvancedPlasmaPrecisionArrows=Stock\nTearPrecisionArrows=82.75\n[Techniques]\nBracedShot=99.5\n", encoding="ascii")
    elif setting != "missing":
        (folder / "WeaponRanges.ini").write_text("[Families]\nSharpshotBow=" + setting, encoding="ascii")
    customised = setting == "135.5"
    stock_default = setting == "stock"
    multiplier = 1 if stock_default else 1.2
    keys = ("LandRangeMetres", "LandTravelSeconds", "UnderwaterRangeMetres", "UnderwaterTravelSeconds",
            "TagRangeMetres", "PatrolPathRangeMetres", "TagFadeDistanceMetres")
    values = (180, 1.25, 320, 2, 145, 137, 155) if customised else (126, 0.6, 250, 3, 125, 125, 126)
    if setting not in ("missing", "stock"):
        config = "[FocusPing]\nHighlightSeconds=" + setting + "\n"
        if customised:
            config += "WhileAimingBow=0\n"
        if customised or setting == "bad":
            inputs = values if customised else ("nan", -2, "1e99", 0, "x", "125xx", "inf")
            config += "\n".join(f"{key}={value}" for key, value in zip(keys, inputs, strict=True))
        enabled = "0" if customised else "invalid" if setting == "bad" else "1"
        config += f"\n[Rangefinder]\nEnabled={enabled}\n"
        if size:
            config += f"SizePercent={size}\n"
        if setting == "120":
            config += "[TagDistances]\nEnabled=0\n"
        if customised:
            config += "[ObjectTags]\nEnabled=0\n"
            config += "[CompassWaypoint]\nEnabled=0\n"
        if setting == "bad":
            config += "[TagDistances]\nEnabled=invalid\n"
            config += "[ObjectTags]\nEnabled=invalid\n"
        (folder / "ExtendedFocus.ini").write_text(config, encoding="ascii")
    libs = [c.WinDLL(str(folder / (name + ".dll"))) for name in NAMES]
    libs[1].fixture_seconds.restype = c.c_float
    assert libs[1].fixture_seconds() == (5 if setting in ("bad", "missing", "stock") else float(setting))
    for lib in libs:
        lib.fixture_start.argtypes = [c.c_void_p]
        lib.fixture_start.restype = None
    for i in order:
        libs[int(i)].fixture_start(base)
    libs[1].fixture_land.restype = libs[1].fixture_water.restype = c.c_float
    assert (libs[1].fixture_land(), libs[1].fixture_water()) == (values[0], values[2])
    assert libs[1].fixture_distance_starts() == (0 if customised else order.count("1"))
    assert libs[1].fixture_tag_starts() == (0 if setting == "120" else order.count("1"))
    assert libs[1].fixture_bow_starts() == (0 if customised else order.count("1"))
    assert libs[1].fixture_object_starts() == (0 if customised else order.count("1"))
    assert libs[1].fixture_compass_starts() == (0 if customised else order.count("1"))
    libs[1].fixture_distance_size.restype = c.c_float
    assert libs[1].fixture_distance_size() == expected_size
    array = (c.c_void_p * 23437)()
    group = Group(len(array), len(array), array)
    dispatch = c.WINFUNCTYPE(None, c.c_void_p, c.POINTER(Group))(events[2])

    def resource(vtable, uuid):
        obj = c.create_string_buffer(0x140)
        struct.pack_into("<Q16s", obj, 0, base + vtable, bytes.fromhex(uuid))
        return obj

    def run():
        dispatch(None, c.byref(group))

    focus = resource(0x193e3a8, FOCUS)
    struct.pack_into("<3f", focus, 0x120, 100, 86, 87)
    array[90] = c.addressof(focus)
    land = resource(0x188c3a8, LAND)
    points = (c.c_float * 12)(0, 0, 0, 38.93005, 1, 1, 0.6, 87, 502.2019, 0, 1, 1)
    struct.pack_into("<iiQ", land, 0x20, 2, 2, c.addressof(points))
    struct.pack_into("<f", land, 0x34, 87)
    array[22240] = c.addressof(land)
    water = resource(0x188c3a8, WATER)
    underwater = (c.c_float * 12)(0, 0, 0, 169.96057, 1, 1, 3, 250, 55.233185, 0, 1, 1)
    struct.pack_into("<iiQ", water, 0x20, 2, 2, c.addressof(underwater))
    struct.pack_into("<f", water, 0x34, 250)
    array[18927] = c.addressof(water)
    braced = resource(0x196fbe0, "05b752ca0978342faf366395ddf23492")
    struct.pack_into("<f", braced, 0x12c, 90)
    array[1] = c.addressof(braced)
    pickups = []
    for index, vtable, uuid, stock, custom in (
        (15, 0x196fbe0, "7d628ae99e3343278f1f775283863574", 60, 110.5),
        (191, 0x196fbe0, "905078ae9fd0451eb31f803e40532716", 70, 130),
        (138, 0x1970820, "93228e8593fd49e0af4798ee8d0c54d4", 60, 60),
        (129, 0x1970820, "511223006a5443f3b47d0b40e0e858fe", 80, 130),
        (135, 0x196fbe0, "cf0a2e06e78943abb166d12e84da28b1", 70, 130),
    ):
        obj = resource(vtable, uuid)
        struct.pack_into("<f", obj, 0x12c, stock)
        array[index] = c.addressof(obj)
        pickups.append((obj, custom if customised else stock * multiplier))
    held = []
    for index, uuid in ARROWS.items():
        obj = resource(0x196fbe0, uuid)
        struct.pack_into("<f", obj, 0x12c, 60 if index == 14 else 90)
        array[index] = c.addressof(obj)
        held.append(obj)
    run()
    run()
    assert isclose(struct.unpack_from("<f", braced, 0x12c)[0], 99.5 if customised else 90 * multiplier, rel_tol=1e-6)
    for obj, cap in pickups:
        assert isclose(struct.unpack_from("<f", obj, 0x12c)[0], cap, rel_tol=1e-6)
    assert sum(lib.fixture_count() for lib in libs) == 2
    overrides = {2: 82.75, 14: 60} if customised else {}
    for index, obj in zip(ARROWS, held, strict=True):
        cap = overrides.get(index, expected or (60 if index == 14 else 90) * multiplier)
        assert isclose(struct.unpack_from("<f", obj, 0x12c)[0], cap, rel_tol=1e-6)
    assert struct.unpack_from("<3f", focus, 0x120) == (values[5], values[4], values[6])
    for curve, keys, dist, duration, stock_dist, stock_time, start_slope, end_slope in (
        (land, points, *values[:2], 87, 0.6, 38.93005, 502.2019),
        (water, underwater, *values[2:4], 250, 3, 169.96057, 55.233185),
    ):
        assert struct.unpack_from("<f", curve, 0x34)[0] == keys[7] == dist
        assert abs(keys[6] - duration) < 1e-6
        scale = (dist / stock_dist) * (stock_time / duration)
        assert abs(keys[3] - start_slope * scale) < 1e-4
        assert abs(keys[8] - end_slope * scale) < 1e-3

    # Put out-of-scope content directly at otherwise valid indices.
    land[8:24] = bytes.fromhex(WATER)
    points[6], points[7] = 3, 250
    struct.pack_into("<f", land, 0x34, 250)
    untouched = resource(0x196fbe0, "00" * 16)
    struct.pack_into("<f", untouched, 0x12c, 60)
    array[29] = c.addressof(untouched)
    struct.pack_into("<f", held[-1], 0x12c, 73)  # Conflicting pre-existing mod.
    struct.pack_into("<3f", focus, 0x120, 101, 86, 87)
    run()
    assert points[7] == 250 and struct.unpack_from("<f", land, 0x34)[0] == 250
    assert struct.unpack_from("<f", untouched, 0x12c)[0] == 60
    assert struct.unpack_from("<f", held[-1], 0x12c)[0] == 73
    assert struct.unpack_from("<3f", focus, 0x120) == (101, 86, 87)
    for name in NAMES:
        assert not (folder / (name + ".log")).exists()


if __name__ == "__main__":
    assert __debug__
    if len(sys.argv) == 7:
        exercise(Path(sys.argv[1]), sys.argv[2], sys.argv[3], float(sys.argv[4]), sys.argv[5], float(sys.argv[6]))
    else:
        with tempfile.TemporaryDirectory() as temporary:
            folder = Path(temporary)
            build_adapters(sys.argv[1], folder)
            env = dict(os.environ, TEMP=temporary, TMP=temporary)
            for order, value, expected, size, expected_size in [
                ("010", "120", "120", "200", "200"), ("101", "135.5", "135.5", "100", "0"),
                ("01", "bad", "0", "invalid", "150"), ("10", "missing", "0", "", "150"),
                ("01", "stock", "0", "", "150"), ("01", "120", "120", "", "150"),
                ("01", "120", "120", "137.5", "137.5"), ("01", "120", "120", "0", "150"),
            ]:
                (folder / "WeaponRanges.ini").unlink(missing_ok=True)
                (folder / "WeaponRanges.local.ini").unlink(missing_ok=True)
                (folder / "ExtendedFocus.ini").unlink(missing_ok=True)
                subprocess.run([sys.executable, "-W", "error", __file__, temporary, order,
                                value, expected, size, expected_size], env=env, check=True)
    print("Range observer tests passed.")
