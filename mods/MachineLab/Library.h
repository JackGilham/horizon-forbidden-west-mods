#pragma once
#include <stdio.h>
#include <stdint.h>

/* Owned solely by the panel thread. A disk entry identifies the exact setup
   and every changed piece by UUID, never by list position or game pointer. */
enum { MAX_BUILDS=64, BUILD_NAME=25, BUILD_LEGACY=0x01424c4d, BUILD_SWAPS=0x02424c4d, BUILD_VERSION=0x03424c4d };
typedef struct {
    char name[BUILD_NAME];
    int machine;
    LabBuild build;
} Design;
typedef struct { DWORD count; Design entries[MAX_BUILDS]; } Library;
static wchar_t library_folder[MAX_PATH], library_path[MAX_PATH];
static Library library;
static bool library_ready;

static bool name_char(unsigned c)
{
    return letter(c) || (c>='0' && c<='9') || c==' ' || c=='-';
}

static bool valid_name(const char name[BUILD_NAME])
{
    if (!*name || *name==' ' || name[BUILD_NAME-1]) return false;
    size_t i=0;
    while (name[i]) if (!name_char((unsigned char)name[i++])) return false;
    return name[i-1]!=' ';
}

static int design_index(const Library *list, const char *name)
{
    for (DWORD i=0;i<list->count;++i) if (!strcmp(name,list->entries[i].name)) return (int)i;
    return -1;
}

static bool transfer(HANDLE file, void *data, DWORD size, bool writing)
{
    DWORD bytes=0;
    return (writing ? WriteFile(file,data,size,&bytes,NULL) : ReadFile(file,data,size,&bytes,NULL)) && bytes==size;
}

/* v1 stores on/off. v2 adds a donor pair of setup and part UUIDs (2).
   v3 adds the same pair with its weapon disarmed (3). Reading never upgrades. */
static int saved_donor(const char source[16], const char part[16])
{
    int m=0;
    while (m<(int)MACHINE_LAB_COUNT && memcmp(source,lab_frames[m].setup,16)) ++m;
    if (m==(int)MACHINE_LAB_COUNT) return 0;
    /* Generated in machine order. Narrow the lookup to this setup. */
    int lo=0, hi=LAB_DONOR_COUNT;
    while (lo<hi) {
        int mid=lo+(hi-lo)/2;
        if (lab_donors[mid].machine<m) lo=mid+1;
        else hi=mid;
    }
    for (int i=lo;i<LAB_DONOR_COUNT && lab_donors[i].machine==m;++i)
        if (!memcmp(lab_donors[i].part,part,16)) return i+1;
    return 0;
}

static bool design_data(HANDLE file, Design *design, bool writing, DWORD version)
{
    char setup[16];
    BYTE count=0, ride=design->build.ride;
    if (writing) {
        if (design->machine<0 || (size_t)design->machine>=MACHINE_LAB_COUNT) return false;
        if (!valid_build(&lab_frames[design->machine],&design->build)) return false;
        memcpy(setup,lab_frames[design->machine].setup,16);
        count=(BYTE)lab_changes(&design->build);
    }
    if (!transfer(file,design->name,BUILD_NAME,writing) || !valid_name(design->name) ||
        !transfer(file,setup,16,writing) || !transfer(file,&count,1,writing) ||
        !transfer(file,&ride,1,writing) || ride>1) return false;
    design->build.ride=ride!=0;
    int m=0;
    while (m<(int)MACHINE_LAB_COUNT && memcmp(setup,machine_lab_catalogue[m].setup_uuid,16)) ++m;
    if (m==(int)MACHINE_LAB_COUNT || memcmp(setup,lab_frames[m].setup,16)) return false;
    const LabFrame *frame=&lab_frames[m];
    if (!frame->count || count>frame->count) return false;
    design->machine=m;
    int next=0;
    for (int i=0;i<count;++i) {
        char id[16];
        BYTE fitted=0;
        int choice=0;
        if (writing) {
            while (next<frame->count && !edited_slot(&design->build,next)) ++next;
            if (next==frame->count) return false;
            const LabPiece *piece=&lab_pieces[frame->first+next++];
            memcpy(id,piece->id,16);
            choice=design->build.donor[next-1];
            fitted=choice ? (disarmed(&design->build,next-1) ? 3 : 2) : !piece->fitted;
        }
        if (!transfer(file,id,16,writing) || !transfer(file,&fitted,1,writing)) return false;
        if (fitted==2 || (version==BUILD_VERSION && fitted==3)) {
            if (version==BUILD_LEGACY) return false;
            char source[16], part[16];
            if (writing) {
                const LabDonor *donor=&lab_donors[choice-1];
                memcpy(source,lab_frames[donor->machine].setup,16);
                memcpy(part,donor->part,16);
            }
            if (!transfer(file,source,16,writing) || !transfer(file,part,16,writing)) return false;
            if (!writing && !(choice=saved_donor(source,part))) return false;
            if (fitted==3 && !donor_weapon(choice)) return false;
        } else if (fitted>1) return false;
        if (!writing) {
            int j=0;
            while (j<frame->count && memcmp(lab_pieces[frame->first+j].id,id,16)) ++j;
            if (j==frame->count || edited_slot(&design->build,j)) return false;
            bool original=lab_pieces[frame->first+j].fitted;
            if (!choice && fitted==original) return false;
            design->build.donor[j]=(uint16_t)choice;
            set_disarmed(&design->build,j,fitted==3);
            if (!choice || !original) lab_flip(&design->build,j);
        }
    }
    return valid_build(frame,&design->build);
}

static bool library_data(HANDLE file, Library *list, bool writing)
{
    /* Keep libraries readable by 0.4.x when they use no new settings. */
    DWORD version=BUILD_SWAPS;
    if (writing && list->count<=MAX_BUILDS) for (DWORD i=0;i<list->count;++i)
        for (size_t j=0;j<ARRAYSIZE(list->entries[i].build.disarmed);++j)
            if (list->entries[i].build.disarmed[j]) version=BUILD_VERSION;
    if (!transfer(file,&version,4,writing) || (version!=BUILD_VERSION && version!=BUILD_SWAPS && version!=BUILD_LEGACY) ||
        !transfer(file,&list->count,4,writing) || list->count>MAX_BUILDS) return false;
    for (DWORD i=0;i<list->count;++i) {
        Design *entry=&list->entries[i];
        if (!design_data(file,entry,writing,version) || design_index(list,entry->name)!=(int)i) return false;
    }
    BYTE extra;
    DWORD bytes;
    return writing || (ReadFile(file,&extra,1,&bytes,NULL) && bytes==0);
}

static bool read_library(Library *out)
{
    *out=(Library){0};
    HANDLE file=CreateFileW(library_path,GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_DELETE,NULL,
                            OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,NULL);
    if (file==INVALID_HANDLE_VALUE) return GetLastError()==ERROR_FILE_NOT_FOUND;
    bool ok=library_data(file,out,false);
    CloseHandle(file);
    return ok;
}

static bool open_library(const wchar_t *folder)
{
    library_ready=false;
    library=(Library){0};
    if (!folder || !*folder || wcslen(folder)+ARRAYSIZE(L"\\builds.dat")>MAX_PATH ||
        (!CreateDirectoryW(folder,NULL) && GetLastError()!=ERROR_ALREADY_EXISTS)) return false;
    wcscpy(library_folder,folder);
    swprintf(library_path,MAX_PATH,L"%ls\\builds.dat",folder);
    Library next;
    if (!read_library(&next)) return false;
    library=next;
    library_ready=true;
    return true;
}

static void load_library(void)
{
    wchar_t root[MAX_PATH], path[MAX_PATH];
    DWORD size=GetEnvironmentVariableW(L"LOCALAPPDATA",root,MAX_PATH);
    if (!size || size+ARRAYSIZE(L"\\HFW Machine Lab")>MAX_PATH) { open_library(NULL); return; }
    swprintf(path,MAX_PATH,L"%ls\\HFW Machine Lab",root);
    open_library(path);
}

static bool replace_library(Library *next)
{
    wchar_t temp[MAX_PATH];
    if (!GetTempFileNameW(library_folder,L"mlb",0,temp)) return false;
    HANDLE file=CreateFileW(temp,GENERIC_WRITE,0,NULL,TRUNCATE_EXISTING,FILE_ATTRIBUTE_NORMAL,NULL);
    bool ok=false;
    if (file!=INVALID_HANDLE_VALUE) {
        ok=library_data(file,next,true) && FlushFileBuffers(file);
        if (!CloseHandle(file)) ok=false;
        if (ok) ok=MoveFileExW(temp,library_path,MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH);
    }
    if (!ok) DeleteFileW(temp);
    return ok;
}

static bool same_library(const Library *a, const Library *b)
{
    if (a->count!=b->count) return false;
    for (DWORD i=0;i<a->count;++i) {
        const Design *x=&a->entries[i], *y=&b->entries[i];
        if (x->machine!=y->machine || x->build.ride!=y->build.ride || strcmp(x->name,y->name) ||
            memcmp(x->build.disarmed,y->build.disarmed,sizeof x->build.disarmed) ||
            memcmp(x->build.donor,y->build.donor,sizeof x->build.donor) ||
            memcmp(x->build.changed,y->build.changed,sizeof x->build.changed)) return false;
    }
    return true;
}

/* Reject a stale edit, even if another instance replaced only the design
   being confirmed. Reopening the panel reads the new list. */
static bool save_library(const Design *design, bool remove)
{
    if (!library_ready) return false;
    HANDLE mutex=CreateMutexW(NULL,FALSE,L"Local\\HFWMachineLabBuilds");
    if (!mutex) return false;
    DWORD wait=WaitForSingleObject(mutex,200);
    bool ok=false;
    if (wait==WAIT_OBJECT_0 || wait==WAIT_ABANDONED) {
        Library next;
        if (read_library(&next) && same_library(&next,&library)) {
            int index=design_index(&next,design->name);
            if (remove && index>=0) {
                --next.count;
                memmove(next.entries+index,next.entries+index+1,(next.count-(DWORD)index)*sizeof(Design));
                ok=true;
            } else if (!remove && (index>=0 || next.count<MAX_BUILDS)) {
                if (index<0) index=(int)next.count++;
                next.entries[index]=*design;
                ok=true;
            }
            if (ok) ok=replace_library(&next);
            if (ok) library=next;
        }
        ReleaseMutex(mutex);
    }
    CloseHandle(mutex);
    return ok;
}
