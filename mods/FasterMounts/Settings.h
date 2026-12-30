#pragma once

enum Mount { CHARGER, BRISTLEBACK, CLAWSTRIDER, SUNWING, WATERWING, MOUNT_COUNT };
static const unsigned gait_count[MOUNT_COUNT] = {5,5,3,1,1};

typedef struct {
    float forward, climb, dive, hover;
} FlightSpeeds;

typedef struct {
    bool races;
    float ground[MOUNT_COUNT][5];
    FlightSpeeds sunwing, waterwing, swim;
    float skiff_forward, skiff_reverse;
} MountSettings;

static MountSettings speeds;
static const wchar_t settings_file[] = L"FasterMounts.ini";

static float speed_factor(const wchar_t *section, const wchar_t *key)
{
    float percent = read_finite_setting(settings_file, section, key, 30);
    if (percent < 0 || percent > 200)
        percent = 30;
    return 1.0f + percent / 100.0f;
}

static FlightSpeeds flight_settings(const wchar_t *section)
{
    return (FlightSpeeds){
        speed_factor(section, L"ForwardSpeedPercent"), speed_factor(section, L"ClimbSpeedPercent"),
        speed_factor(section, L"DiveSpeedPercent"), speed_factor(section, L"HoverSpeedPercent")
    };
}

static MountSettings read_settings(void)
{
    static const wchar_t *const sections[] = {
        L"Charger", L"Bristleback", L"Clawstrider", L"Sunwing", L"Waterwing"
    };
    static const wchar_t *const riding[] = {
        L"WalkSpeedPercent", L"TrotSpeedPercent", L"CanterSpeedPercent", L"GallopSpeedPercent", L"DashSpeedPercent"
    };
    static const wchar_t *const strider[] = {L"WalkSpeedPercent", L"JogSpeedPercent", L"FastJogSpeedPercent"};
    wchar_t value[32];
    MountSettings result = {0};
    result.races = read_setting_text(settings_file, L"General", L"EnableDuringRaces", value, ARRAYSIZE(value)) &&
                   (!lstrcmpiW(value, L"On") || !lstrcmpiW(value, L"True") || !wcscmp(value, L"1"));
    for (unsigned i = 0; i < MOUNT_COUNT; ++i) {
        for (unsigned j = 0; j < gait_count[i]; ++j) {
            const wchar_t *key = i == CLAWSTRIDER ? strider[j] : i >= SUNWING ? L"GroundSpeedPercent" : riding[j];
            result.ground[i][j] = speed_factor(sections[i], key);
        }
    }
    result.sunwing = flight_settings(sections[SUNWING]);
    result.waterwing = flight_settings(sections[WATERWING]);
    result.swim = (FlightSpeeds){
        speed_factor(L"Waterwing", L"SwimSpeedPercent"), speed_factor(L"Waterwing", L"SwimUpSpeedPercent"),
        speed_factor(L"Waterwing", L"SwimDownSpeedPercent"), speed_factor(L"Waterwing", L"UnderwaterHoverSpeedPercent")
    };
    result.skiff_forward = speed_factor(L"Skiff", L"ForwardSpeedPercent");
    result.skiff_reverse = speed_factor(L"Skiff", L"ReverseSpeedPercent");
    return result;
}
