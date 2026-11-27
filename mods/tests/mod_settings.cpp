#undef NDEBUG
#include "../ModSettings/MenuModel.cpp"
#include <cassert>
#include <fstream>
#include <iostream>
#include <iterator>

static void put_file(const fs::path &p, const std::string &s)
{
    std::ofstream f(p, std::ios::binary); f.write(s.data(), static_cast<std::streamsize>(s.size())); assert(f);
}
static std::string get_file(const fs::path &p)
{
    std::ifstream f(p, std::ios::binary); assert(f); return {std::istreambuf_iterator<char>(f), {}};
}
static int row_for(const std::string &label)
{
    for (int i = 0; i < ms_count(); ++i) if (label == ms_row(i).label) return i;
    std::cerr << "Missing row " << label << " in " << ms_title() << " " << ms_status() << "\n"; std::abort();
}
static void enter(const std::string &label) { assert(ms_activate(row_for(label)) == MS_UPDATED); }
int main(int argc, char **argv)
{
    if (argc == 3 && std::string(argv[1]) == "--inspect") {
        open_root(fs::absolute(fs::u8path(argv[2])));
        size_t file_count = 0;
        for (const auto &m : model.discovery.mods)
            for (const auto &f : m.files) {
                auto file = read_ini(f.path, model.root, false);
                std::cout << utf8(m.name) << ": " << utf8(f.name) << " (" << file.keys.size() << " keys)\n";
                ++file_count;
            }
        enter("Weapon Ranges");
        enter("Families");
        std::cout << "Read-only Sharpshot preview: " << ms_row(row_for("SharpshotBow")).value << "\n";
        std::cout << file_count << " associated base INIs across " << model.discovery.mods.size() << " mods.\n";
        return 0;
    }
    assert(argc == 2);
    const auto root = fs::absolute(fs::u8path(argv[1]));
    const auto mods = root / L"plugins";
    fs::create_directories(mods);
    const auto path = mods / L"Demo.ini";
    const auto hardlink = root / L"Staging.ini";
    const std::string original = "\xef\xbb\xbf; Notes for the file\r\n\r\n[Main] ; Section help\r\n; The author's toggle\r\n"
        "Enabled = On  ; inline hint\r\nCount=1\nQuoted = \"red#blue\"  # persisted description\r\n"
        "# Some notes\r\nValue=first\r\nValue=second\r\n";
    put_file(mods/L"Demo.dll","test");
    put_file(path,original);
    fs::create_hard_link(path,hardlink);
    put_file(mods/L"SharpshotRange.dll","test");
    const std::string base = "[Families]\r\n; metres\r\nSharpshotBow=Stock\r\nHunterBow=Stock\r\n";
    put_file(mods/L"WeaponRanges.ini",base);
    open_root(root);
    enter("Weapon Ranges");
    assert(ms_activate(row_for("SharpshotBow")) == MS_EDIT);
    assert(std::string(ms_edit_value()) == "Stock");
    assert(ms_commit("120") == MS_UPDATED);
    assert(std::string(ms_status()).find("Saved") == 0);
    assert(get_file(mods/L"WeaponRanges.ini") == base);
    assert(get_file(mods/L"WeaponRanges.local.ini") == "[Families]\r\nSharpshotBow=120\r\n");
    assert(std::string(ms_row(row_for("SharpshotBow")).comment) == "metres");
    assert(ms_activate(row_for("HunterBow")) == MS_EDIT && ms_commit("65") == MS_UPDATED);
    assert(get_file(mods/L"WeaponRanges.local.ini").find("HunterBow=65") != std::string::npos);
    assert(ms_back() && !ms_back());
    enter("Demo");
    auto enabled = ms_row(row_for("Enabled"));
    assert(enabled.kind == MS_BOOLEAN && std::string(enabled.comment) == "The author's toggle\ninline hint\nNotes for the file\nSection help");
    enter("Enabled");
    std::string expected = original;
    expected.replace(expected.find("= On"), 4, "= Off");
    assert(get_file(hardlink) == expected && fs::equivalent(path, hardlink));
    int count = row_for("Count");
    assert(ms_row(count).kind == MS_VALUE && ms_activate(count) == MS_EDIT);
    ms_cancel_edit();
    assert(get_file(path) == expected);
    int q = row_for("Quoted");
    assert(ms_activate(q) == MS_EDIT && ms_commit("cr\xc3\xa8me #1") == MS_UPDATED);
    expected.replace(expected.find("red#blue"),8,"cr\xc3\xa8me #1");
    assert(get_file(path) == expected);
    int duplicate = row_for("Value") + 1;
    assert(std::string(ms_row(duplicate).value) == "second" && ms_activate(duplicate) == MS_EDIT);
    assert(ms_commit("third") == MS_UPDATED);
    expected.replace(expected.find("second"),6,"third");
    assert(get_file(path) == expected);
    assert(ms_activate(count) == MS_EDIT);
    put_file(path,expected + "; another app\n");
    assert(ms_commit("999") == MS_EDIT && std::string(ms_status()).find("changed outside") != std::string::npos);
    assert(get_file(path) == expected + "; another app\n");
    ms_cancel_edit();
    // Both BOM and existing line endings survive UTF-16 round trips.
    auto wide = mods / L"Unicode.ini";
    std::string utf16("\xff\xfe",2);
    const std::wstring wt = L"[Options]\nName=雪\n";
    utf16.append(reinterpret_cast<const char *>(wt.data()),wt.size()*sizeof(wchar_t));
    put_file(wide,utf16);
    auto ini = read_ini(wide,root,false);
    assert(ini.keys.size() == 1 && ini.keys[0].value == L"雪");
    save_ini(ini,new_value(ini,ini.keys[0],L"氷"),root);
    assert(read_ini(wide,root,false).keys[0].value == L"氷");
    // Delimiters stay literal even when an unquoted key gains a comment-like value.
    auto escaped = mods / L"Text.ini";
    put_file(escaped, "Name=old ; help\nEmpty= ; keep\n");
    for (auto input : {L"red #1", L" padded ", L"ends in \\", L"'quoted'"}) {
        auto s = read_ini(escaped, root, false);
        save_ini(s, new_value(s, s.keys[0], input), root);
        auto written = read_ini(escaped, root, false);
        assert(written.keys[0].value == input && written.keys[0].comment == L"help");
    }
    auto snapshot = read_ini(escaped, root, false);
    save_ini(snapshot, new_value(snapshot, snapshot.keys[1], L"2"), root);
    assert(read_ini(escaped, root, false).keys[1].comment == L"keep");
    // A Vortex redeployment can replace a file with identical content.
    snapshot = read_ini(escaped, root, false);
    fs::rename(escaped, mods/L"old-file");
    put_file(escaped, snapshot.bytes);
    try {
        save_ini(snapshot, new_value(snapshot, snapshot.keys[1], L"3"), root);
        assert(false);
    } catch (const std::runtime_error &e) {
        assert(std::string(e.what()).find("changed outside") != std::string::npos);
    }
    assert(get_file(escaped) == snapshot.bytes);
    // The new override is forbidden if its base changed since the menu opened.
    open_root(root);
    enter("Weapon Ranges");
    assert(ms_activate(row_for("SharpshotBow")) == MS_EDIT);
    fs::rename(mods/L"WeaponRanges.ini", mods/L"old-base");
    put_file(mods/L"WeaponRanges.ini", base);
    assert(ms_commit("190") == MS_EDIT && std::string(ms_status()).find("base INI changed") != std::string::npos);
    assert(get_file(mods/L"WeaponRanges.local.ini").find("190") == std::string::npos);
    put_file(mods/L"ExtendedFocus.dll", "test");
    put_file(mods/L"ExtendedFocus.ini", "[Rangefinder]\nEnabled=1\nCount=1\n");
    open_root(root);
    enter("Extended Focus");
    assert(ms_row(row_for("Enabled")).kind == MS_BOOLEAN && ms_row(row_for("Count")).kind == MS_VALUE);
    enter("Enabled");
    assert(get_file(mods/L"ExtendedFocus.ini") == "[Rangefinder]\nEnabled=0\nCount=1\n");
    ms_close();
    std::cout << "INI model, native navigation, comments, conflict, encoding, link and override tests passed.\n";
}
