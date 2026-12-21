#pragma once

/* Shared native CombatReward access and localized rank effects. The caller
   provides the game string functions and the actor-specific effect formatter. */
static Object reward_level(Object reward, int rank)
{
    /* CombatRewardResource.CombatRewardLevels, 24-byte entries. */
    if (!reward || rank < 1 || rank > *(int *)(reward + 0x38)) return NULL;
    Object levels = ref_at(reward, 0x40);
    return levels ? ref_at(levels + (size_t)(rank - 1) * 24, 8) : NULL;
}

static Object requested_reward(Object combat)
{
    return ref_at(combat, combat[0x60] ? 0x58 : 0x68);
}

static Object *reward_catalogue(Object combat, int *count)
{
    Object config = ref_at(combat, 0x30);
    *count = config ? *(int *)(config + 0x68) : 0;
    if (*count <= 0 || *count > 256) return NULL;
    return (Object *)ref_at(config, 0x70);
}

static char **localized(Object resource, char **out)
{
    typedef char **(*ReadText)(Object, char **);
    ReadText read = (ReadText)ref_at(ref_at(resource, 0), 0x20);
    return read(resource, out);
}

/* Rank text can contain several paragraphs and rich-text tags. The skill
   tree turns its delta spans into native emphasis for an acquired level. */
struct Details {
    char *data;
    size_t used, capacity;
};

static bool append(struct Details *out, const char *text, size_t size)
{
    size_t required = out->used + size + 1;
    if (required > out->capacity) {
        size_t capacity = required + 256;
        char *next = realloc(out->data, capacity);
        if (!next) return false;
        out->data = next;
        out->capacity = capacity;
    }
    memcpy(out->data + out->used, text, size);
    out->used += size;
    out->data[out->used] = 0;
    return true;
}

static bool add_effect(struct Details *out, const char *text)
{
    if (!text || !*text) return true;
    if (out->used && !append(out, "\n", 1)) return false;
    const char *start = text;
    for (const char *tag = strchr(start, '<'); tag; tag = strchr(tag + 1, '<')) {
        bool opening = !strncmp(tag, "<delta>", 7);
        if (!opening && strncmp(tag, "</delta>", 8)) continue;
        if (!append(out, start, (size_t)(tag - start)) ||
            !append(out, opening ? "<em>" : "</em>", opening ? 4 : 5)) return false;
        start = tag + (opening ? 7 : 8);
    }
    return append(out, start, strlen(start));
}

static bool collect_details(struct Details *details, Object actor, Object reward, Object level)
{
    char *value = NULL;
    Object summary = ref_at(reward, 0x30);
    bool ok = true;
    if (summary) {
        localized(summary, &value);
        ok = add_effect(details, value);
        if (value) release_string(&value);
    }
    int count = *(int *)(level + 0x20);
    Object *effects = *(Object **)(level + 0x28);
    if (count < 0 || count > 128 || (count && !effects)) ok = false;
    bool first_effect = true;
    for (int i = 0; ok && i < count; ++i) {
        if (!effects[i]) continue;
        value = NULL;
        dynamic_text(effects[i], &value, actor);
        if (value && *value) {
            if (first_effect && details->used) ok = append(details, "\n", 1);
            if (ok) ok = add_effect(details, value);
            first_effect = false;
        }
        if (value) release_string(&value);
    }
    return ok && details->used;
}

static const char *rank_numeral(int rank)
{
    static const char *const numerals[] = {"", "I", "II", "III"};
    return rank > 0 && rank < (int)ARRAYSIZE(numerals) ? numerals[rank] : "";
}

static bool append_name(struct Details *out, Object reward, int rank)
{
    Object name = ref_at(reward, 0x28);
    char *value = NULL;
    if (name) localized(name, &value);
    if (!value) return false;
    bool ok = append(out, value, strlen(value));
    release_string(&value);
    const char *numeral = rank_numeral(rank);
    return ok && (!*numeral || (append(out, " ", 1) && append(out, numeral, strlen(numeral))));
}

static const char *queue_caption(int language)
{
    /* ELanguage order, matching the localized Skills prompt. */
    static const char *const text[] = {
        "Queued", "Queued", "En attente", "En espera", "Vorgemerkt", "In attesa",
        "In wachtrij", "Em espera", "待切換", "대기 중", "В очереди", "W kolejce",
        "I kø", "Jonossa", "I kø", "I kö", "切り替え待ち", "En espera",
        "Em espera", "Sırada", "في الانتظار", "等待切换", "รอเปลี่ยน",
        "Várólistán", "Ve frontě", "Σε αναμονή", "等待切换"
    };
    return language > 0 && (unsigned)language < ARRAYSIZE(text) ? text[language] : text[0];
}
