#pragma once
#include "Library.h"

enum { BENCH_CLOSED, BENCH_PARTS, BENCH_SAVED, BENCH_DONORS };
enum { NO_DIALOG, NAME_BUILD, REPLACE_BUILD, REMOVE_BUILD };
enum { ALL_PIECES, CHANGED_PIECES=LAB_ARMOR+1 };
static const wchar_t *const sections[]={L"All parts",L"Weapons",L"Systems",L"Armor",L"Changes"};
static struct {
    int mode, dialog, section, row, count, slots[LAB_DONOR_COUNT];
    int target, host_section;
    bool editing, from_parts;
    wchar_t query[QUERY_SIZE];
    char name[BUILD_NAME];
    Design draft;
    const wchar_t *notice;
} bench={.draft.machine=-1};

static int bench_selected(void) { return bench.count ? bench.slots[bench.row] : -1; }

static const LabPiece *part_at(int slot)
{
    return &lab_pieces[lab_frames[bench.draft.machine].first+slot];
}

static bool installed(int slot)
{
    return part_at(slot)->fitted!=lab_changed(&bench.draft.build,slot);
}

static void set_donor(int slot, int choice)
{
    LabBuild *build=&bench.draft.build;
    if (build->donor[slot]!=choice) set_disarmed(build,slot,false);
    build->donor[slot]=(uint16_t)choice;
}

static void install_part(int slot, bool fit)
{
    int other=part_at(slot)->partner-1;
    if (fit && other>=0 && installed(other)) {
        lab_flip(&bench.draft.build,other);
        set_donor(other,0);
        bench.notice=L"Replaced the other sac on this mount.";
    }
    if (!fit) set_donor(slot,0);
    if (installed(slot)!=fit) lab_flip(&bench.draft.build,slot);
}

static bool matches_query(const char *name)
{
    if (!*bench.query) return true;
    wchar_t wide[160];
    widen(name,wide,ARRAYSIZE(wide));
    return FindStringOrdinal(FIND_FROMSTART,wide,-1,bench.query,-1,TRUE)>=0;
}

/* The catalogue is ASCII. Match words across the two displayed columns,
   in either order, without a conversion or allocation per row. */
static bool contains_word(const char *text, const wchar_t *word, size_t length)
{
    for (;*text;++text) {
        size_t i=0;
        while (i<length && text[i]) {
            unsigned char c=(unsigned char)text[i];
            if (c>='a' && c<='z') c-='a'-'A';
            if (c!=word[i]) break;
            ++i;
        }
        if (i==length) return true;
    }
    return false;
}

static bool donor_match(const LabDonor *d)
{
    const wchar_t *q=bench.query;
    while (*q) {
        if (*q==L' ') { ++q; continue; }
        size_t n=wcscspn(q,L" ");
        if (!contains_word(d->name,q,n) && !contains_word(machine_lab_catalogue[d->machine].name,q,n)) return false;
        q+=n;
    }
    return true;
}

static void bench_filter(int keep)
{
    int old=bench.row;
    bench.count=bench.row=0;
    if (bench.mode==BENCH_CLOSED) return;
    bool saved=bench.mode==BENCH_SAVED;
    bool donors=bench.mode==BENCH_DONORS;
    int total=saved ? (int)library.count : donors ? LAB_DONOR_COUNT : lab_frames[bench.draft.machine].count;
    for (int i=0;i<total;++i) {
        if (donors) {
            const LabDonor *d=&lab_donors[i];
            if ((bench.section && d->category!=bench.section) || !donor_match(d) ||
                !memcmp(d->model,part_at(bench.target)->model,16)) continue;
        } else if (saved) {
            const Design *d=&library.entries[i];
            if (!matches_query(d->name) && !matches_query(machine_lab_catalogue[d->machine].name)) continue;
        } else {
            if (bench.section==CHANGED_PIECES) {
                if (!edited_slot(&bench.draft.build,i)) continue;
            } else if (bench.section && part_at(i)->category!=bench.section) continue;
            int choice=bench.draft.build.donor[i];
            if (!matches_query(part_at(i)->name) && (!choice || !donor_match(&lab_donors[choice-1]))) continue;
        }
        if (i==keep) bench.row=bench.count;
        bench.slots[bench.count++]=i;
    }
    if (keep>=0 && bench_selected()!=keep) bench.row=max(0,min(old,bench.count-1));
}

static void bench_page(int page)
{
    bench.mode=page;
    bench.dialog=NO_DIALOG;
    bench.section=ALL_PIECES;
    bench.editing=false;
    *bench.query=0;
    bench.notice=NULL;
    bench_filter(-1);
}

static void back_to_host(void)
{
    bench.mode=BENCH_PARTS;
    bench.section=bench.host_section;
    bench.editing=false;
    *bench.query=0;
    bench_filter(bench.target);
}

static const wchar_t *swap_problem(const Design *d, const LabView *v)
{
    for (int i=0;i<lab_frames[d->machine].count;++i) {
        int choice=d->build.donor[i];
        if (!choice) continue;
        if (!v->can_swap) return L"Part swaps unavailable on this game build.";
        if (!v->custom_installed && machine_lab_catalogue[lab_donors[choice-1].machine].custom)
            return L"Enable Purgewater Snapmaw for the selected donor.";
    }
    return NULL;
}

static void bench_spawn(const Design *d, const LabView *v)
{
    const MachineLabEntry *e=&machine_lab_catalogue[d->machine];
    bench.notice=swap_problem(d,v);
    if (bench.notice) return;
    if (d->build.ride && !v->can_ride) { bench.notice=L"Mount controls unavailable on this build."; return; }
    if (!can_spawn(v,d->machine) || !v->can_build) {
        bench.notice=e->custom && !v->custom_installed ? L"Enable Purgewater Snapmaw for this base." :
                     !v->can_build ? L"Part controls unavailable on this game build." : L"Wait for gameplay before spawning.";
        return;
    }
    if (!lab_action((LabRequest){.action=LAB_SPAWN,.epoch=v->epoch,.setup=e->setup_uuid,.root=e->root_uuid,
                                 .name=e->name,.build=d->build})) bench.notice=L"Spawn unavailable. Try again.";
}

static void bench_dialog(unsigned key)
{
    if (key==VK_ESCAPE) { bench.dialog=NO_DIALOG; return; }
    bool remove=bench.dialog==REMOVE_BUILD;
    if (bench.dialog==NAME_BUILD) {
        size_t len=strlen(bench.name);
        if (key==VK_BACK && len) bench.name[len-1]=0;
        int number=digit(key);
        unsigned c=number>=0 ? '0'+(unsigned)number : key==VK_OEM_MINUS ? '-' : key;
        if (key!=VK_INSERT && name_char(c) && len+1<BUILD_NAME && (c!=' ' || len)) {
            bench.name[len]=(char)c;
            bench.name[len+1]=0;
        }
        if (key!=VK_RETURN) return;
        while (len && bench.name[len-1]==' ') bench.name[--len]=0;
        if (!valid_name(bench.name)) { bench.notice=L"Type a name first."; return; }
        if (design_index(&library,bench.name)>=0) { bench.dialog=REPLACE_BUILD; return; }
        if (library.count==MAX_BUILDS) { bench.notice=L"All 64 places are full. Remove a saved build first."; return; }
    }
    if (key!=VK_RETURN) return;
    Design design=bench.draft;
    memset(design.name,0,sizeof design.name);
    strcpy(design.name,bench.name);
    if (!save_library(&design,remove)) {
        bench.notice=L"Could not save changes. Reopen the lab and retry.";
        return;
    }
    bench.dialog=NO_DIALOG;
    if (remove) {
        if (!strcmp(bench.draft.name,bench.name)) *bench.draft.name=0;
        bench_filter(bench_selected());
        bench.notice=L"Saved build removed.";
    } else {
        bench.draft=design;
        bench.notice=L"Build saved. Press F3 to find it again.";
    }
}

static bool any_fitted(void)
{
    for (int i=0;i<bench.count;++i) if (installed(bench.slots[i])) return true;
    return false;
}

static void bench_key(unsigned key, const LabView *v)
{
    int slot=bench_selected();
    bench.notice=NULL;
    if (bench.dialog) { bench_dialog(key); return; }
    if (key==VK_ESCAPE) {
        if (*bench.query || bench.editing) {
            *bench.query=0;
            bench.editing=false;
            bench_filter(slot);
        } else if (bench.mode==BENCH_DONORS) back_to_host();
        else bench_page(bench.mode==BENCH_SAVED && bench.from_parts ? BENCH_PARTS : BENCH_CLOSED);
        return;
    }
    if (key==VK_F3) {
        if (bench.mode==BENCH_SAVED) bench_page(bench.from_parts ? BENCH_PARTS : BENCH_CLOSED);
        else {
            bench.from_parts=bench.mode==BENCH_PARTS || bench.mode==BENCH_DONORS;
            clear_filter(&picker);
            bench_page(BENCH_SAVED);
        }
        return;
    }
    if (bench.mode==BENCH_CLOSED) {
        int machine=selected(&picker);
        if (key==VK_F2 && machine>=0 && lab_frames[machine].count) {
            if (bench.draft.machine!=machine) bench.draft=(Design){.machine=machine};
            clear_filter(&picker);
            bench_page(BENCH_PARTS);
        }
        return;
    }
    if (key==VK_UP || key==VK_DOWN || key==VK_PRIOR || key==VK_NEXT) {
        int delta=key==VK_UP ? -1 : key==VK_DOWN ? 1 : key==VK_PRIOR ? -PAGE : PAGE;
        bench.row=max(0,min(bench.count-1,bench.row+delta));
        return;
    }
    if (key==VK_OEM_2) { bench.editing=true; return; }
    if (key==VK_RETURN && bench.editing && bench.mode!=BENCH_DONORS) { bench.editing=false; return; }
    if (key==VK_BACK || letter(key) || digit(key)>=0 || key==VK_OEM_MINUS || (bench.editing && key==VK_SPACE)) {
        size_t len=wcslen(bench.query);
        if (key==VK_BACK) {
            if (len) bench.query[len-1]=0;
        } else if (len+1<QUERY_SIZE) {
            int number=digit(key);
            bench.query[len]=number>=0 ? (wchar_t)('0'+number) : key==VK_OEM_MINUS ? L'-' : (wchar_t)key;
            bench.query[len+1]=0;
        }
        bench.editing=*bench.query!=0;
        bench_filter(slot);
        return;
    }
    if (bench.mode==BENCH_SAVED) {
        if (slot<0) return;
        const Design *d=&library.entries[slot];
        if (key==VK_INSERT) bench_spawn(d,v);
        else if (key==VK_RETURN || key==VK_F2) {
            bench.draft=*d;
            picker.family=1;
            filter(&picker,d->machine);
            bench_page(BENCH_PARTS);
        } else if (key==VK_F1) {
            strcpy(bench.name,d->name);
            bench.dialog=REMOVE_BUILD;
        }
        return;
    }
    if (key==VK_LEFT || key==VK_RIGHT) {
        int n=bench.mode==BENCH_DONORS ? CHANGED_PIECES : (int)ARRAYSIZE(sections);
        bench.section=(bench.section+n+(key==VK_LEFT ? -1 : 1))%n;
        bench_filter(-1);
    } else if (bench.mode==BENCH_DONORS) {
        if (key==VK_RETURN && slot>=0) {
            install_part(bench.target,true);
            set_donor(bench.target,slot+1);
            back_to_host();
        } else if (key==VK_F1) {
            set_donor(bench.target,0);
            back_to_host();
        } else if (key==VK_F5) back_to_host();
    } else if (key==VK_HOME && v->can_fire && !bench.draft.build.ride && slot>=0 && donor_weapon(bench.draft.build.donor[slot])) {
        LabBuild *build=&bench.draft.build;
        set_disarmed(build,slot,!disarmed(build,slot));
    } else if (key==VK_F5 && slot>=0) {
        bench.target=slot;
        bench.host_section=bench.section;
        bench_page(BENCH_DONORS);
        int chosen=bench.draft.build.donor[slot];
        if (chosen) bench_filter(chosen-1);
    } else if (key==VK_INSERT) bench_spawn(&bench.draft,v);
    else if (key==VK_F7) {
        if (rideable(&lab_frames[bench.draft.machine])) {
            bench.draft.build.ride=!bench.draft.build.ride;
            bench.notice=bench.draft.build.ride ? L"Press Insert, then approach on foot to mount." :
                                                 L"Normal machine behavior restored.";
        } else bench.notice=L"No compatible rider rig. Press F7 in the machine list to see mounts.";
    }
    else if (key==VK_F4) {
        if (!library_ready) { bench.notice=L"Build storage unavailable. Existing file kept."; return; }
        strcpy(bench.name,bench.draft.name);
        bench.dialog=NAME_BUILD;
    } else if (key==VK_F2) {
        bench.draft.build=(LabBuild){.ride=bench.draft.build.ride};
        bench_filter(slot);
        bench.notice=L"Factory parts restored in this draft.";
    } else if (key==VK_F1 && bench.count) {
        bool fit=!any_fitted();
        for (int i=0;i<bench.count;++i) {
            int index=bench.slots[i];
            /* When both alternatives are in the result, favor the original. */
            if (fit && part_at(index)->partner && !part_at(index)->fitted) {
                int j=0;
                while (j<bench.count && bench.slots[j]!=part_at(index)->partner-1) ++j;
                if (j<bench.count) continue;
            }
            install_part(index,fit);
        }
        bench_filter(slot);
    } else if ((key==VK_SPACE || key==VK_RETURN) && slot>=0) {
        install_part(slot,!installed(slot));
        if (bench.section==CHANGED_PIECES || *bench.query) bench_filter(slot);
    }
}
