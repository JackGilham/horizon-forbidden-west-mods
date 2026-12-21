#pragma once

/* Only the representation thread can safely read its resizable draw list.
   Observe MsgInitMeshHierarchy after the game has selected meshes and
   built their draw nodes. Never modify the representation, or follow an
   entity, rig or resource pointer borrowed from another thread. */
static struct {
    SRWLOCK lock;
    struct MeshWatch *bucket[64];
    volatile LONG count;
    void (*init_hierarchy)(BYTE *,BYTE *);
} meshes;

static struct MeshWatch **mesh_bucket(BYTE *rig)
{
    return meshes.bucket+(((uintptr_t)rig>>6)%ARRAYSIZE(meshes.bucket));
}

static void record_meshes(BYTE *rep)
{
    BYTE *rig=*(BYTE **)(rep+0x20), *owner=*(BYTE **)(rep+0x28);
    int n=*(int *)(rep+0x40);
    BYTE *rows=*(BYTE **)(rep+0x48);
    AcquireSRWLockExclusive(&meshes.lock);
    for (struct MeshWatch *w=*mesh_bucket(rig);w;w=w->next) {
        if (w->rig!=rig) continue;
        w->owner=owner;
        w->draw=rep;
        w->matched=owner && rows && n>0 && n<=4096 && n<=*(int *)(rep+0x44) &&
                   w->index>=0 && w->index<n && *(BYTE **)(rows+w->index*0x1a0+0xe0)==w->mesh &&
                   *(BYTE **)(rows+w->index*0x1a0+0xf0)!=NULL;
    }
    ReleaseSRWLockExclusive(&meshes.lock);
}

static void init_and_check(BYTE *rep,BYTE *message)
{
    meshes.init_hierarchy(rep,message);
    if (InterlockedCompareExchange(&meshes.count,0,0)) record_meshes(rep);
}

/* Register before the native swap. Delivery can be synchronous. Shots
   have stable addresses even when the game thread compacts a batch. */
static void observe_mount(BYTE *rig,int index,int slot,BYTE *mesh)
{
    Shot *gun=pending_models ? pending_models->leases[slot].gun : NULL;
    if (!gun) return;
    struct MeshWatch *w=&gun->visual;
    AcquireSRWLockExclusive(&meshes.lock);
    if (!w->rig) {
        struct MeshWatch **bucket=mesh_bucket(rig);
        *w=(struct MeshWatch){.next=*bucket,.rig=rig,.mesh=mesh,.index=index};
        *bucket=w;
        InterlockedIncrement(&meshes.count);
    }
    ReleaseSRWLockExclusive(&meshes.lock);
}

static bool drawing_weapon(BYTE *entity,BYTE *rig,Shot *gun)
{
    const struct MeshWatch *w=&gun->visual;
    AcquireSRWLockShared(&meshes.lock);
    bool visible=w->matched && w->rig==rig && w->owner==*(BYTE **)(entity+0x70) &&
                 w->draw==*(BYTE **)(rig+0x40);
    ReleaseSRWLockShared(&meshes.lock);
    return visible;
}

static void free_gun(Shot *gun)
{
    if (!gun) return;
    if (gun->visual.rig) {
        AcquireSRWLockExclusive(&meshes.lock);
        struct MeshWatch **p=mesh_bucket(gun->visual.rig);
        while (*p && *p!=&gun->visual) p=&(*p)->next;
        if (*p) {
            *p=gun->visual.next;
            InterlockedDecrement(&meshes.count);
        }
        ReleaseSRWLockExclusive(&meshes.lock);
    }
    free(gun);
}

static bool init_mesh_observer(BYTE *g)
{
    BYTE *rebuild=g+0xa54480;
    if (*(BYTE **)(g+0x211b4f8)!=rebuild ||
        memcmp(rebuild,"\x40\x53\x56\x48\x83\xec\x38\x48\x8b\x41\x20\x40\x32\xf6",14) ||
        memcmp(g+0xa52b20,"\x49\x8b\x77\x48\x4c\x8b\x24\xfb\x49\x03\xf6\x4c\x39\xa6\xe0\x00",16))
        return false;
    if (MH_CreateHook(rebuild,(void *)init_and_check,(void **)&meshes.init_hierarchy)!=MH_OK) return false;
    if (MH_EnableHook(rebuild)!=MH_OK) {
        MH_RemoveHook(rebuild);
        return false;
    }
    swaps.observe=observe_mount;
    return true;
}
