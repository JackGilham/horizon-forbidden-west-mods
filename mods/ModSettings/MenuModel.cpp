#include "MenuModel.h"
#include "Discovery.h"
#include "Ini.h"
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <algorithm>
#include <cctype>
#include <climits>
#include <limits>
#include <set>
#include <stdexcept>

namespace {
using namespace mod_settings;
namespace fs = std::filesystem;
constexpr size_t none = std::numeric_limits<size_t>::max();
enum class View { Mods, Files, Sections, Keys };
struct Row {
    std::string label, value, comment;
    MsKind kind;
    size_t id;
};
struct BoundKey { size_t base, personal; };
struct Model {
    fs::path root;
    Discovery discovery;
    size_t mod = none, file = none, section = none, editing = none;
    bool loose_files = false;
    IniFile base, personal;
    std::vector<std::wstring> sections;
    std::vector<BoundKey> keys;
    View view = View::Mods;
    std::vector<View> history;
    std::vector<Row> rows;
    std::string title, status;
};
Model model;

bool equal_name(const std::wstring &a, const std::wstring &b)
{
    return CompareStringOrdinal(a.c_str(), -1, b.c_str(), -1, TRUE) == CSTR_EQUAL;
}
const std::vector<ConfigFile> &files()
{
    return model.loose_files ? model.discovery.unassigned : model.discovery.mods.at(model.mod).files;
}
const ConfigFile &file() { return files().at(model.file); }
std::string mod_title()
{
    return model.loose_files ? "Other INI files" : utf8(model.discovery.mods.at(model.mod).name);
}
const IniKey &definition(const BoundKey &k)
{
    return k.base == none ? model.personal.keys.at(k.personal) : model.base.keys.at(k.base);
}
const IniKey &effective(const BoundKey &k)
{
    return k.personal == none ? model.base.keys.at(k.base) : model.personal.keys.at(k.personal);
}

std::string flip_boolean(const std::string &value, bool numeric)
{
    if (numeric && value == "1") return "0";
    if (numeric && value == "0") return "1";
    std::string lower = value;
    for (char &c : lower)
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c + ('a' - 'A'));
    const char *opposite = nullptr;
    static const char *const pairs[][2] = {{"true","false"},{"on","off"},{"yes","no"},{"enabled","disabled"}};
    for (const auto &pair : pairs) {
        if (lower == pair[0]) opposite = pair[1];
        if (lower == pair[1]) opposite = pair[0];
    }
    if (!opposite) return {};
    std::string result = opposite;
    if (value == lower) return result;
    bool upper = std::all_of(value.begin(), value.end(), [](char c) { return c >= 'A' && c <= 'Z'; });
    if (upper) {
        for (char &c : result) c = static_cast<char>(c - ('a' - 'A'));
    } else if (value.front() >= 'A' && value.front() <= 'Z') {
        result.front() = static_cast<char>(result.front() - ('a' - 'A'));
    }
    return result;
}

void load_file()
{
    const ConfigFile &config = file();
    IniFile main = read_ini(config.path, model.root, false);
    IniFile local;
    if (!config.override_path.empty()) local = read_ini(config.override_path, model.root, true);
    // Only the known personal-file convention merges keys case-insensitively.
    // Ordinary third-party files retain case and repeated entries by position.
    std::vector<BoundKey> entries;
    std::vector<bool> used(local.keys.size(), false);
    for (size_t i = 0; i < main.keys.size(); ++i) {
        size_t override_idx = none;
        const auto &k = main.keys[i];
        for (size_t j = 0; j < local.keys.size(); ++j) {
            const auto &l = local.keys[j];
            if (equal_name(k.section, l.section) && equal_name(k.name, l.name)) {
                override_idx = j;
                used[j] = true;
                break;
            }
        }
        entries.push_back({i, override_idx});
    }
    for (size_t i = 0; i < used.size(); ++i)
        if (!used[i]) entries.push_back({none, i});
    std::vector<std::wstring> sections;
    std::set<std::wstring> seen;
    for (const auto &entry : entries) {
        const auto &name = entry.base == none ? local.keys[entry.personal].section : main.keys[entry.base].section;
        if (seen.insert(name).second) sections.push_back(name);
    }
    for (const IniFile *doc : {&main, &local}) {
        for (const auto &s : doc->sections)
            if (seen.insert(s.first).second) sections.push_back(s.first);
    }
    model.base = std::move(main);
    model.personal = std::move(local);
    model.keys = std::move(entries);
    model.sections = std::move(sections);
}

std::string section_help(const std::wstring &name)
{
    std::wstring notes;
    for (const IniFile *doc : {&model.base, &model.personal}) {
        auto found = doc->section_notes.find(name);
        for (const std::wstring *part : {&doc->notes, found == doc->section_notes.end() ? nullptr : &found->second}) {
            if (part && !part->empty()) {
                if (!notes.empty()) notes += L"\n";
                notes += *part;
            }
        }
    }
    return utf8(notes);
}
void render()
{
    model.rows.clear();
    switch (model.view) {
    case View::Mods:
        model.title = "Mods";
        for (size_t i = 0; i < model.discovery.mods.size(); ++i) {
            const auto &m = model.discovery.mods[i];
            bool configurable = !m.files.empty();
            model.rows.push_back({utf8(m.name), configurable ? "" : "No settings",
                                  configurable ? "" : "This mod has no INI settings.",
                                  configurable ? MS_GROUP : MS_INFO, i});
        }
        if (!model.discovery.unassigned.empty())
            model.rows.push_back({"Other INI files", {}, "Configuration files in a shared mod folder.", MS_GROUP, none});
        if (model.rows.empty()) model.rows.push_back({"No native mods found", {}, {}, MS_INFO, none});
        break;
    case View::Files:
        model.title = mod_title();
        for (size_t i = 0; i < files().size(); ++i)
            model.rows.push_back({utf8(files()[i].name), {}, utf8(files()[i].path.filename().wstring()), MS_GROUP, i});
        if (model.rows.empty()) model.rows.push_back({"No INI found", {}, {}, MS_INFO, none});
        break;
    case View::Sections:
        model.title = mod_title();
        if (files().size() > 1) model.title += " / " + utf8(file().name);
        for (size_t i = 0; i < model.sections.size(); ++i) {
            model.rows.push_back({model.sections[i].empty() ? "File settings" : utf8(model.sections[i]), {},
                                  section_help(model.sections[i]), MS_GROUP, i});
        }
        if (model.rows.empty()) model.rows.push_back({"No editable keys", {}, utf8(model.base.notes), MS_INFO, none});
        break;
    case View::Keys:
        model.title = mod_title();
        if (files().size() > 1) model.title += " / " + utf8(file().name);
        if (model.sections.size() > 1 && !model.sections.at(model.section).empty())
            model.title += " / " + utf8(model.sections[model.section]);
        for (size_t i = 0; i < model.keys.size(); ++i) {
            const auto &entry = model.keys[i];
            const auto &key = definition(entry);
            if (key.section != model.sections[model.section]) continue;
            const auto &actual = effective(entry);
            std::string value = utf8(actual.value), comment = utf8(key.comment);
            if (entry.base != none && entry.personal != none && !actual.comment.empty() && actual.comment != key.comment) {
                if (!comment.empty()) comment += "\n";
                comment += utf8(actual.comment);
            }
            {
                const std::string common = section_help(key.section);
                if (!common.empty()) {
                    if (!comment.empty()) comment += "\n";
                    comment += common;
                }
            }
            // Extended Focus explicitly documents and consumes this 0/1 switch.
            // For arbitrary third-party numbers only the author knows the domain.
            bool rangefinder = !model.loose_files && equal_name(model.discovery.mods.at(model.mod).dll.filename().wstring(), L"ExtendedFocus.dll")
                && equal_name(file().path.filename().wstring(), L"ExtendedFocus.ini")
                && equal_name(key.section, L"Rangefinder") && equal_name(key.name, L"Enabled");
            model.rows.push_back({utf8(key.name), value, comment,
                                  flip_boolean(value, rangefinder).empty() ? MS_VALUE : MS_BOOLEAN, i});
        }
        if (model.rows.empty()) model.rows.push_back({"No editable keys", {}, {}, MS_INFO, none});
        break;
    }
}

void open_root(const fs::path &path)
{
    model = Model{};
    model.root = path;
    model.discovery = discover(path);
    render();
}

MsResult store_edit(const std::string &value)
{
    const BoundKey binding = model.keys.at(model.editing);
    if (value == utf8(effective(binding).value)) {
        model.editing = none;
        model.status.clear();
        return MS_UPDATED;
    }
    const auto wide = from_utf8(value);
    const bool use_personal = !file().override_path.empty();
    const IniFile &out = use_personal ? model.personal : model.base;
    size_t idx = use_personal ? binding.personal : binding.base;
    if (use_personal) {
        const auto current = read_ini(model.base.path, model.root, false);
        if (current.bytes != model.base.bytes || current.volume != model.base.volume || current.file_id != model.base.file_id)
            throw std::runtime_error("The base INI changed. Reopen it before saving.");
    }
    auto updated = idx == none ? add_value(out, definition(binding), wide) : new_value(out, out.keys.at(idx), wide);
    save_ini(out, updated, model.root);
    // The persisted edit is complete even if a subsequent read is denied.
    model.editing = none;
    load_file();
    render();
    model.status = "Saved. Restart Horizon to use the new value.";
    return MS_UPDATED;
}
} // namespace

extern "C" void ms_open(void)
{
    try {
        std::wstring path(32768, 0);
        DWORD n = GetModuleFileNameW(nullptr, path.data(), static_cast<DWORD>(path.size()));
        if (!n || n >= path.size()) throw std::runtime_error("Could not find the game folder.");
        path.resize(n);
        open_root(std::filesystem::path(path).parent_path());
    } catch (const std::exception &e) { model.title = "Mods"; model.status = e.what(); }
}
extern "C" void ms_close(void) { model = Model{}; }
extern "C" int ms_count(void) { return static_cast<int>(std::min<size_t>(model.rows.size(), INT_MAX)); }
extern "C" MsRow ms_row(int index)
{
    if (index < 0 || index >= ms_count()) return {"","","",MS_INFO};
    const auto &r = model.rows[index];
    return {r.label.c_str(), r.value.c_str(), r.comment.c_str(), r.kind};
}
extern "C" const char *ms_title(void) { return model.title.c_str(); }
extern "C" const char *ms_status(void) { return model.status.c_str(); }

extern "C" MsResult ms_activate(int index)
{
    if (index < 0 || index >= ms_count() || model.editing != none) return MS_NOOP;
    const View previous = model.view;
    try {
        const auto &r = model.rows[index];
        if (r.kind == MS_INFO) return MS_NOOP;
        model.status.clear();
        switch (model.view) {
        case View::Mods:
            model.loose_files = r.id == none;
            model.mod = r.id;
            model.view = View::Files;
            if (files().size() != 1) break;
            model.file = 0;
            load_file();
            model.view = View::Sections;
            if (model.sections.size() == 1) { model.section = 0; model.view = View::Keys; }
            break;
        case View::Files:
            model.file = r.id;
            load_file();
            model.view = View::Sections;
            if (model.sections.size() == 1) { model.section = 0; model.view = View::Keys; }
            break;
        case View::Sections:
            model.section = r.id;
            model.view = View::Keys;
            break;
        case View::Keys:
            model.editing = r.id;
            if (r.kind != MS_BOOLEAN) return MS_EDIT;
            return store_edit(flip_boolean(r.value, true));
        }
        render();
        model.history.push_back(previous);
        return MS_UPDATED;
    } catch (const std::exception &e) {
        model.view = previous;
        model.editing = none;
        model.status = e.what();
        return MS_NOOP;
    }
}
extern "C" const char *ms_edit_value(void)
{
    if (model.editing != none)
        for (const auto &r : model.rows) if (r.id == model.editing) return r.value.c_str();
    return "";
}
extern "C" MsResult ms_commit(const char *value)
{
    if (model.editing == none || !value) return MS_NOOP;
    try { return store_edit(value); }
    catch (const std::exception &e) { model.status = e.what(); return model.editing == none ? MS_UPDATED : MS_EDIT; }
}
extern "C" void ms_cancel_edit(void) { model.editing = none; model.status.clear(); }
extern "C" int ms_back(void)
{
    try {
        if (model.editing != none) { ms_cancel_edit(); return 1; }
        if (model.history.empty()) return 0;
        model.view = model.history.back();
        model.history.pop_back();
        model.status.clear();
        render();
    } catch (const std::exception &e) { model.status = e.what(); }
    return 1;
}
