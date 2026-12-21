#pragma once

/* Keep the same seven-row page and key positions as the machine picker.
   The strip above the list shows the whole machine even while filtering. */
static void paint_workshop(Panel *p, HDC dc)
{
    bool saved=bench.mode==BENCH_SAVED, donors=bench.mode==BENCH_DONORS;
    int slot=bench_selected();
    const Design *d=saved ? (slot<0 ? NULL : &library.entries[slot]) : &bench.draft;
    wchar_t text[180], base[100]=L"", name[BUILD_NAME]=L"";
    if (d) {
        widen(machine_lab_catalogue[d->machine].name,base,ARRAYSIZE(base));
        widen(d->name,name,ARRAYSIZE(name));
    }
    UINT line=DT_SINGLELINE|DT_END_ELLIPSIS;
    label(p,dc,p->title,paper,18,8,277,48,saved?L"SAVED BUILDS":donors?L"DONOR PARTS":L"MACHINE PARTS",line);
    label(p,dc,p->small,mist,253,17,390,43,bench.dialog?L"Esc   Cancel":L"Esc   Back     F6   Close",DT_RIGHT|DT_SINGLELINE);
    band(p,dc,18,50,390,51,RGB(76,112,116));
    if (saved) {
        swprintf(text,ARRAYSIZE(text),L"%lu / %d saved",library.count,MAX_BUILDS);
        label(p,dc,p->body,brass,19,59,270,86,text,line);
        if (!bench.dialog && d) label(p,dc,p->small,mist,250,63,390,86,L"F1   Remove build",DT_RIGHT|DT_SINGLELINE);
    } else {
        if (donors) widen(part_at(bench.target)->name,text,ARRAYSIZE(text));
        label(p,dc,p->body,brass,19,59,265,85,donors?text:base,line);
        swprintf(text,ARRAYSIZE(text),L"\x2190  %ls  \x2192",sections[bench.section]);
        if (!bench.dialog) label(p,dc,p->small,mist,266,63,390,85,text,DT_SINGLELINE|DT_RIGHT);
    }
    if (bench.editing || *bench.query)
        swprintf(text,ARRAYSIZE(text),L"Find   %ls%ls",bench.query,bench.editing ? L"_" : L"");
    else if (saved) wcscpy(text,L"Type a build or machine name");
    else if (donors) wcscpy(text,L"Type a machine, a part or both     e.g. Ravager cannon");
    else {
        int count=lab_frames[d->machine].count, fitted=0;
        for (int i=0;i<count;++i) fitted+=installed(i);
        swprintf(text,ARRAYSIZE(text),L"%d / %d fitted      %d changed      Type to filter",fitted,count,lab_changes(&d->build));
    }
    label(p,dc,p->small,bench.editing?brass:mist,19,91,390,115,text,line);
    int first=bench.row/PAGE*PAGE;
    for (int i=0;i<PAGE && first+i<bench.count;++i) {
        int row=first+i, y=122+i*27, index=bench.slots[row];
        bool active=bench.row==row;
        if (active) {
            band(p,dc,16,y,391,y+26,RGB(52,72,70));
            band(p,dc,16,y,19,y+26,brass);
        }
        if (donors) {
            const LabDonor *entry=&lab_donors[index];
            bool fitted=bench.draft.build.donor[bench.target]==index+1;
            if (fitted) band(p,dc,21,y+10,26,y+15,brass);
            widen(entry->name,text,ARRAYSIZE(text));
            label(p,dc,p->body,active?brass:paper,29,y+1,218,y+26,text,line);
            widen(machine_lab_catalogue[entry->machine].name,text,ARRAYSIZE(text));
            label(p,dc,p->small,mist,222,y+4,382,y+26,text,line|DT_RIGHT);
        } else if (saved) {
            const Design *entry=&library.entries[index];
            widen(entry->name,text,ARRAYSIZE(text));
            label(p,dc,p->body,active?brass:paper,26,y+1,222,y+26,text,line);
            widen(machine_lab_catalogue[entry->machine].name,text,ARRAYSIZE(text));
            label(p,dc,p->small,mist,229,y+4,382,y+26,text,line|DT_RIGHT);
        } else {
            bool on=installed(index), changed=edited_slot(&d->build,index);
            band(p,dc,27,y+8,37,y+18,changed?brass:mist);
            if (!on) band(p,dc,29,y+10,35,y+16,sea);
            widen(part_at(index)->name,text,ARRAYSIZE(text));
            label(p,dc,p->body,active?brass:on?paper:mist,46,y+1,326,y+26,text,line);
            label(p,dc,p->small,changed?brass:mist,325,y+4,382,y+26,
                  d->build.donor[index]?L"Swap":changed?(on?L"Added":L"Removed"):(on?L"Fitted":L"Empty"),DT_SINGLELINE|DT_RIGHT);
        }
    }
    if (!bench.count) {
        const wchar_t *empty=*bench.query ? L"No matches. Esc clears the filter." :
            saved ? (!library_ready ? L"Could not read builds. File left intact." :
                L"No saved builds yet.\nSelect a machine, press F2, then F4 to save.") :
            bench.section==CHANGED_PIECES ? L"This build still has its factory parts." : L"No parts in this group.";
        label(p,dc,p->body,mist,24,146,384,280,empty,DT_WORDBREAK);
    }
    swprintf(text,ARRAYSIZE(text),L"%d / %d",bench.count?bench.row+1:0,bench.count);
    label(p,dc,p->small,mist,298,319,390,342,text,DT_RIGHT|DT_SINGLELINE);
    if (bench.dialog) *text=0;
    else if (donors) wcscpy(text,L"Enter   Fit part       F1   Use original");
    else if (bench.editing) wcscpy(text,L"Enter   Keep filter      Esc   Clear");
    else if (saved) wcscpy(text,L"Enter   Edit parts      PgUp / PgDn   Page");
    else swprintf(text,ARRAYSIZE(text),L"Space   Toggle       F1   %ls all %d",any_fitted()?L"Strip":L"Fit",bench.count);
    label(p,dc,p->small,mist,18,319,298,342,text,line);
    band(p,dc,18,348,390,349,RGB(76,112,116));
    if (bench.dialog) {
        widen(bench.name,name,ARRAYSIZE(name));
        label(p,dc,p->body,brass,18,360,390,387,bench.dialog==NAME_BUILD ? L"Name this build" :
              bench.dialog==REMOVE_BUILD ? L"Remove this saved build?" : L"Replace the saved build?",line);
        swprintf(text,ARRAYSIZE(text),L"%ls%ls",name,bench.dialog==NAME_BUILD ? L"_" : L"");
        label(p,dc,p->body,paper,18,396,390,424,text,line);
        label(p,dc,p->small,mist,18,442,390,496,bench.notice ? bench.notice :
              bench.dialog==NAME_BUILD ? L"Up to 24 letters, digits, spaces or hyphens." :
              L"This changes your saved builds on this PC.",DT_WORDBREAK);
        label(p,dc,p->small,brass,18,519,390,545,L"Enter   Confirm          Esc   Cancel",line);
        return;
    }
    if (donors) {
        if (slot>=0) {
            const LabDonor *choice=&lab_donors[slot];
            widen(choice->name,text,ARRAYSIZE(text));
            label(p,dc,p->body,brass,18,357,390,384,text,line);
            widen(machine_lab_catalogue[choice->machine].name,text,ARRAYSIZE(text));
            label(p,dc,p->small,paper,18,391,390,415,text,line);
        }
        band(p,dc,18,425,390,426,RGB(76,112,116));
        swprintf(text,ARRAYSIZE(text),L"Fit to   %ls",base);
        label(p,dc,p->body,paper,18,435,390,464,text,line);
        bool custom=slot>=0 && machine_lab_catalogue[lab_donors[slot].machine].custom && !p->view.custom_installed;
        if (slot>=0) {
            const LabWeapon *gun=p->view.can_fire && !bench.draft.build.ride ? donor_weapon(slot+1) : NULL;
            bool drop=p->view.can_tear && lab_tear(part_at(bench.target)->id) && donor_drop(lab_donors[slot].part);
            swprintf(text,ARRAYSIZE(text),L"%ls   /   %ls",gun ? (gun->beam ? L"Tail laser" :
                     gun->burst==1 ? L"Single shot" : L"Burst fire") : L"No extra attack",
                     drop ? L"Donor drop" : L"Base drop");
            label(p,dc,p->small,custom?brass:mist,18,471,390,510,
                  custom ? L"This part requires Purgewater Snapmaw." : text,DT_WORDBREAK);
        }
        label(p,dc,p->small,mist,18,519,390,545,*bench.query ? L"Esc   Clear filter       F5   Cancel" :
              L"PgUp / PgDn   Page       F5   Cancel",line);
        return;
    }
    const wchar_t *problem=d ? swap_problem(d,&p->view) : NULL;
    bool ready=d && !problem && p->view.can_build && (!d->build.ride || p->view.can_ride) && can_spawn(&p->view,d->machine);
    label(p,dc,p->body,ready?brass:mist,18,358,205,386,d && d->build.ride?L"Ins   Spawn mount":L"Ins   Spawn build",line);
    label(p,dc,p->body,paper,202,358,390,386,saved?L"F2   Edit parts":L"F4   Save build",line|DT_RIGHT);
    if (!saved && slot>=0 && !d->build.ride && donor_weapon(d->build.donor[slot])) {
        bool drop=p->view.can_tear && lab_tear(part_at(slot)->id) && donor_drop(lab_donors[d->build.donor[slot]-1].part);
        swprintf(text,ARRAYSIZE(text),L"Home   Weapon %ls      /      %ls",
                 !p->view.can_fire ? L"unavailable" : disarmed(&d->build,slot) ? L"off" : L"on",
                 drop ? L"Donor drop" : L"Base drop");
    } else if (saved && d && d->build.ride) wcscpy(text,L"May replace your current callable mount.");
    else if (saved && d) swprintf(text,ARRAYSIZE(text),L"%ls    /    %d changed",base,lab_changes(&d->build));
    else if (!saved && rideable(&lab_frames[d->machine]))
        wcscpy(text,d->build.ride ? L"F7   Aloy's mount on      May replace your mount" : L"F7   Aloy's mount off");
    else if (!saved && *name) swprintf(text,ARRAYSIZE(text),L"Editing   %ls",name);
    else wcscpy(text,saved?L"Select a saved machine to edit or spawn.":L"Changes apply to the next lab spawn only.");
    label(p,dc,p->small,mist,18,394,390,420,text,line);
    band(p,dc,18,430,390,431,RGB(76,112,116));
    const wchar_t *status=p->view.status;
    if (bench.notice) status=bench.notice;
    else if (!p->view.can_build) status=L"Part controls unavailable on this game build.";
    else if (problem) status=problem;
    else if (d && d->build.ride && !p->view.can_ride) status=L"Mount controls unavailable on this game build.";
    else if (d && machine_lab_catalogue[d->machine].custom && !p->view.custom_installed)
        status=L"Enable Purgewater Snapmaw to spawn this variant.";
    if (!saved && slot>=0 && d->build.donor[slot]) {
        const LabDonor *part=&lab_donors[d->build.donor[slot]-1];
        wchar_t source[100], piece[80];
        widen(machine_lab_catalogue[part->machine].name,source,ARRAYSIZE(source));
        widen(part->name,piece,ARRAYSIZE(piece));
        swprintf(text,ARRAYSIZE(text),L"%ls   /   %ls",piece,source);
        label(p,dc,p->small,brass,19,435,391,457,text,line);
        label(p,dc,p->small,paper,19,461,391,508,status,DT_WORDBREAK);
    } else label(p,dc,p->body,paper,19,443,391,508,status,DT_WORDBREAK);
    label(p,dc,p->small,mist,18,519,392,545,saved ? L"F3   Back" :
          L"F5   Swap part       F2   Reset parts       F3   Saved builds",line);
}
