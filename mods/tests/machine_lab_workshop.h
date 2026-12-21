/* Included by the real Win32 keyboard fixture. Use a private temporary
   library so tests never open or replace a player's saved builds. */
static void type_text(HWND owner, const char *s)
{
    for (;*s;++s) key(owner,*s=='-' ? VK_OEM_MINUS : (unsigned)*s);
}

static int machine_named(const char *name)
{
    for (int i=0;i<(int)MACHINE_LAB_COUNT;++i) if (!strcmp(machine_lab_catalogue[i].name,name)) return i;
    abort();
}

static void test_donor_panel(HWND owner, HWND w, const wchar_t *folder)
{
    int base=machine_named("Thunderjaw");
    const LabFrame *frame=&lab_frames[base];
    const LabPiece *target=&lab_pieces[frame->first];
    assert(target->fitted && !strcmp(target->name,"Disc Launcher - Left"));
    /* A real v1 record with the left launcher removed. Reading alone
       must leave its version and contents untouched. */
    HANDLE old=CreateFileW(library_path,GENERIC_WRITE,0,NULL,TRUNCATE_EXISTING,FILE_ATTRIBUTE_NORMAL,NULL);
    BYTE legacy[8+25+16+2+17]={0};
    DWORD header[]={BUILD_LEGACY,1};
    memcpy(legacy,header,8);
    memcpy(legacy+8,"LEGACY",7);
    memcpy(legacy+33,frame->setup,16);
    legacy[49]=1;
    memcpy(legacy+51,target->id,16);
    assert(old!=INVALID_HANDLE_VALUE && transfer(old,legacy,sizeof legacy,true) && CloseHandle(old));
    assert(open_library(folder) && library.count==1 && lab_changed(&library.entries[0].build,0));
    assert(!has_donors(&library.entries[0].build));
    state.can_swap=true;
    filter(&picker,base);
    key(owner,VK_F2); key(owner,VK_F5);
    assert(bench.mode==BENCH_DONORS && bench.count>5900);
    check_hold(owner,w,VK_NEXT,&bench.row,PAGE);
    check_hold(owner,w,VK_PRIOR,&bench.row,-PAGE);
    key(owner,VK_RIGHT);
    assert(bench.section==LAB_WEAPONS);
    type_text(owner,"CANNON RAVAGER");
    assert(bench.count==4 && bench.editing);
    key(owner,VK_DOWN);
    int choice=bench_selected()+1;
    assert(lab_donors[choice-1].machine==machine_named("Ravager"));
    key(owner,VK_RETURN);
    assert(bench.mode==BENCH_PARTS && !*bench.query && bench_selected()==0);
    assert(!lab_changed(&bench.draft.build,0) && bench.draft.build.donor[0]==choice);
    assert(valid_build(frame,&bench.draft.build) && lab_changes(&bench.draft.build)==1);
    key(owner,VK_LEFT);
    assert(bench.section==CHANGED_PIECES && bench.count==1);
    assert(donor_weapon(choice) && !disarmed(&bench.draft.build,0));
    state.can_fire=false;
    key(owner,VK_HOME);
    assert(!disarmed(&bench.draft.build,0));
    state.can_fire=state.can_tear=true;
    key(owner,VK_HOME);
    assert(disarmed(&bench.draft.build,0));
    key(owner,VK_INSERT);
    assert(spawned==4 && last_build.donor[0]==choice && disarmed(&last_build,0));
    key(owner,VK_F4); type_text(owner,"CHIMERA"); key(owner,VK_RETURN);
    assert(open_library(folder) && library.count==2 && lab_changed(&library.entries[0].build,0));
    assert(library.entries[1].build.donor[0]==choice && disarmed(&library.entries[1].build,0));
    key(owner,VK_F5);
    assert(bench_selected()==choice-1);
    key(owner,VK_F1);
    assert(!lab_changes(&bench.draft.build) && !bench.count && last_build.donor[0]==choice);
    key(owner,VK_F3); key(owner,VK_DOWN); key(owner,VK_RETURN);
    assert(bench.draft.build.donor[0]==choice && disarmed(&bench.draft.build,0));
    key(owner,VK_SPACE);
    assert(!disarmed(&bench.draft.build,0));
    assert(!installed(0) && !bench.draft.build.donor[0]);
    key(owner,VK_F5); key(owner,VK_LEFT);
    assert(bench.section==LAB_ARMOR);
    key(owner,VK_RETURN);
    assert(installed(0) && lab_changes(&bench.draft.build)==1 && bench.draft.build.donor[0]!=choice);
    assert(lab_donors[bench.draft.build.donor[0]-1].category==LAB_ARMOR);
    Library other=library;
    other.entries[1]=bench.draft;
    assert(!same_library(&library,&other) && replace_library(&other));
    assert(!save_library(&bench.draft,false) && open_library(folder));
    state.can_swap=false;
    key(owner,VK_INSERT);
    assert(spawned==4 && bench.notice);
    state.can_swap=true;
    key(owner,VK_F5); type_text(owner,"SHOCK RAVAGER CANNON");
    assert(bench.count==1);
    key(owner,VK_RETURN); key(owner,VK_INSERT);
    assert(spawned==4 && bench.notice);
    key(owner,VK_F5); type_text(owner,"NOTHINGMATCHES"); key(owner,VK_RETURN);
    assert(!bench.count && bench.mode==BENCH_DONORS);
    key(owner,VK_ESCAPE); key(owner,VK_ESCAPE);
    assert(bench.mode==BENCH_PARTS && bench.draft.build.donor[0]);
    key(owner,VK_F2);
    assert(!has_donors(&bench.draft.build));
    key(owner,VK_ESCAPE);
    filter(&picker,machine_named("Apex Slitherfang"));
    key(owner,VK_F2); key(owner,VK_F2);
    type_text(owner,"PURGEWATER SAC 1");
    int sac=bench_selected();
    assert(sac>=0 && !installed(sac));
    int other_sac=part_at(sac)->partner-1;
    key(owner,VK_F5); type_text(owner,"RAVAGER CANNON"); key(owner,VK_RETURN);
    assert(installed(sac) && !installed(other_sac) && bench.draft.build.donor[sac]);
    assert(valid_build(&lab_frames[bench.draft.machine],&bench.draft.build));
    install_part(other_sac,true);
    assert(!installed(sac) && !bench.draft.build.donor[sac]);
    key(owner,VK_F5); type_text(owner,"DISC"); key(owner,VK_TAB);
    assert(!*bench.query && !bench.mode && active_picker==&material_picker);
    key(owner,VK_TAB);
    /* Corrupt only the final donor UUID. Do not silently drop or remap it. */
    HANDLE file=CreateFileW(library_path,GENERIC_WRITE,0,NULL,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,NULL);
    BYTE zero[16]={0};
    assert(file!=INVALID_HANDLE_VALUE && SetFilePointer(file,-16,NULL,FILE_END)!=INVALID_SET_FILE_POINTER);
    assert(transfer(file,zero,16,true) && CloseHandle(file) && !open_library(folder));
    puts("Machine Lab donor search, mixed categories, paired slots, snapshots, v1 upgrade and stale edits passed.");
}

static void test_workshop(HWND owner, HWND w, Panel *panel)
{
    wchar_t folder[MAX_PATH], root_path[MAX_PATH];
    assert(GetTempPathW(MAX_PATH,root_path) && GetTempFileNameW(root_path,L"mlf",0,folder));
    assert(DeleteFileW(folder) && open_library(folder) && !library.count);
    state.can_build=true;
    Picker old=picker;
    key(owner,VK_RIGHT);
    type_text(owner,"THUNDERJAW");
    while (selected(&picker)!=machine_named("Thunderjaw")) {
        assert(picker.row+1<picker.count);
        key(owner,VK_DOWN);
    }
    key(owner,VK_F2);
    assert(input_workshop && !input_search && bench.mode==BENCH_PARTS && !*picker.query);
    check_hold(owner,w,VK_NEXT,&bench.row,PAGE);
    check_hold(owner,w,VK_PRIOR,&bench.row,-PAGE);
    type_text(owner,"DISC LAUNCHER");
    assert(bench.count==2 && bench.editing);
    key(owner,VK_RETURN);
    key(owner,VK_SPACE);
    int left=bench_selected();
    assert(!strcmp(part_at(left)->name,"Disc Launcher - Left") && !installed(left) && installed(bench.slots[1]));
    assert(lab_changes(&bench.draft.build)==1);
    key(owner,VK_ESCAPE);
    key(owner,VK_LEFT);
    assert(bench.section==CHANGED_PIECES && bench.count==1);
    key(owner,VK_F4);
    type_text(owner,"LEFT-1");
    key(owner,VK_INSERT);
    assert(!spawned && bench.dialog==NAME_BUILD && !strcmp(bench.name,"LEFT-1"));
    key(owner,VK_RETURN);
    assert(bench.dialog==NO_DIALOG && library.count==1);
    assert(open_library(folder) && library.count==1 && lab_changed(&library.entries[0].build,left));
    key(owner,VK_INSERT);
    assert(spawned==1 && lab_changed(&last_build,left));
    key(owner,VK_DELETE);
    assert(!removed);
    key(owner,VK_F2);
    assert(!lab_changes(&bench.draft.build) && lab_changed(&last_build,left));
    key(owner,VK_F4); key(owner,VK_RETURN);
    assert(bench.dialog==REPLACE_BUILD);
    key(owner,VK_ESCAPE);
    assert(lab_changed(&library.entries[0].build,left));
    key(owner,VK_F3); key(owner,VK_INSERT);
    assert(spawned==2 && lab_changed(&last_build,left));
    type_text(owner,"LEFT");
    key(owner,VK_F1); assert(bench.dialog==REMOVE_BUILD);
    HDC dc=GetDC(w); assert(dc); paint(panel,dc); ReleaseDC(w,dc);
    key(owner,VK_ESCAPE); key(owner,VK_ESCAPE);
    key(owner,VK_RETURN);
    assert(bench.mode==BENCH_PARTS && lab_changed(&bench.draft.build,left));
    key(owner,VK_RIGHT); assert(bench.section==LAB_WEAPONS);
    key(owner,VK_F1);
    assert(!any_fitted() && lab_changes(&bench.draft.build)==bench.count);
    key(owner,VK_F4); key(owner,VK_RETURN); key(owner,VK_RETURN);
    assert(open_library(folder) && library.count==1 && lab_changes(&library.entries[0].build)==bench.count);
    key(owner,VK_F3); key(owner,VK_F1); key(owner,VK_RETURN);
    assert(open_library(folder) && !library.count && !bench.count);
    key(owner,VK_ESCAPE); key(owner,VK_ESCAPE);
    assert(!bench.mode && !input_workshop && selected(&picker)==machine_named("Thunderjaw"));
    /* The two sac resources on one mount must never be fitted together. */
    filter(&picker,machine_named("Apex Slitherfang"));
    key(owner,VK_F2); type_text(owner,"PURGEWATER SAC 1");
    assert(bench.count==1 && !installed(bench_selected()));
    key(owner,VK_RETURN); key(owner,VK_SPACE);
    const LabFrame *frame=&lab_frames[bench.draft.machine];
    assert(installed(bench_selected()) && lab_changes(&bench.draft.build)==2 && valid_build(frame,&bench.draft.build));
    LabBuild invalid={0};
    lab_flip(&invalid,bench_selected());
    assert(!valid_build(frame,&invalid));
    key(owner,VK_F4); type_text(owner,"SWAP"); key(owner,VK_RETURN);
    assert(open_library(folder) && library.count==1 && lab_changes(&library.entries[0].build)==2);
    key(owner,VK_ESCAPE);
    key(owner,VK_F1); key(owner,VK_F1);
    assert(valid_build(frame,&bench.draft.build));
    key(owner,VK_TAB);
    assert(!bench.mode && !input_workshop && active_picker==&material_picker);
    key(owner,VK_TAB);
    filter(&picker,machine_named("Horus")); key(owner,VK_F2);
    assert(!input_workshop && !bench.mode);
    key(owner,VK_F3); key(owner,VK_RETURN); key(owner,VK_ESCAPE);
    assert(selected(&picker)==machine_named("Apex Slitherfang"));
    key(owner,VK_F7);
    assert(picker.count==8);
    filter(&picker,machine_named("Charger"));
    key(owner,VK_F2);
    state.can_ride=true;
    key(owner,VK_F7);
    key(owner,VK_F2);
    assert(bench.draft.build.ride && !lab_changes(&bench.draft.build));
    key(owner,VK_F4); type_text(owner,"MOUNT"); key(owner,VK_RETURN);
    assert(open_library(folder) && library.count==2 && library.entries[1].build.ride);
    key(owner,VK_F3); key(owner,VK_DOWN); key(owner,VK_INSERT);
    assert(spawned==3 && last_build.ride && !strcmp(last_name,"Charger"));
    key(owner,VK_ESCAPE); key(owner,VK_ESCAPE);
    test_donor_panel(owner,w,folder);
    /* An incompatible/truncated file is left alone, including on stale edits. */
    HANDLE bad=CreateFileW(library_path,GENERIC_WRITE,0,NULL,TRUNCATE_EXISTING,FILE_ATTRIBUTE_NORMAL,NULL);
    assert(bad!=INVALID_HANDLE_VALUE && CloseHandle(bad));
    assert(!save_library(&bench.draft,false) && !open_library(folder) && !library_ready);
    assert(!save_library(&bench.draft,false));
    assert(DeleteFileW(library_path) && RemoveDirectoryW(folder));
    picker=old;
    spawned=0;
    bench.draft=(Design){.machine=-1};
    puts("Machine Lab workshop passed keyboard edits, paired mounts, saved names, reload, confirmations and corrupt files.");
}
