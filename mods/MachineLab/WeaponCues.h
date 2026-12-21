#pragma once

/* A fitted gun has no animation track on its new chassis. Project its live
   muzzle and locked aim point with the last game camera. Only copied screen
   coordinates cross into the click-through HUD thread. */
enum { CUE_LIMIT=8, CUE_TIMEOUT=125 };
typedef struct {
    uint64_t id;
    float x,y,u,v,progress;
    bool laser, firing;
} WeaponCue;
typedef struct {
    HWND owner;
    ULONGLONG stamp;
    int count;
    WeaponCue cues[CUE_LIMIT];
} CueFrame;

static struct {
    BYTE *(*player)(int);
    Placement *(*camera)(Placement *,BYTE *);
    float (*fov)(BYTE *);
    Placement view;
    double focus;
    RECT viewport;
    CueFrame frame;
    uint64_t serial;
    bool attempted, active;
} projection;

static struct {
    SRWLOCK lock;
    CueFrame pending, shown;
    bool running;
    ULONGLONG retry;
} display;

static void init_projection(BYTE *g)
{
    if (memcmp(g+0x9164b0,"\x40\x57\x48\x83\xec\x30\x48\x63\xf9",9) ||
        memcmp(g+0x928640,"\x40\x53\x48\x83\xec\x70\x48\x8b\xc2\x48\x8b\xd9\x48\x85",14) ||
        memcmp(g+0x9162c0,"\x40\x53\x48\x83\xec\x30\x48\x8b\xd9\x48\x85\xc9\x75\x0a",14)) return;
    projection.player=(void *)(g+0x9164b0);
    projection.camera=(void *)(g+0x928640);
    projection.fov=(void *)(g+0x9162c0);
}

static bool cue_camera(void)
{
    if (projection.attempted) return projection.frame.owner!=NULL;
    projection.attempted=true;
    if (!projection.player) return false;
    HWND owner=GetForegroundWindow();
    DWORD pid=0;
    GetWindowThreadProcessId(owner,&pid);
    if (pid!=GetCurrentProcessId() || GetWindow(owner,GW_OWNER) || IsIconic(owner)) return false;
    if (!GetClientRect(owner,&projection.viewport)) return false;
    BYTE *player=projection.player(0);
    if (!player || *(BYTE **)(player+0x48)!=lab.actor) return false;
    BYTE *camera=*(BYTE **)(player+0xc8);
    if (!camera || !*(BYTE **)(camera+0x18)) return false;
    float degrees=projection.fov(player);
    if (!(degrees>5 && degrees<175)) return false;
    projection.camera(&projection.view,player);
    projection.focus=0.5/tan(degrees*0.008726646259971648);
    projection.frame.owner=owner;
    return true;
}

/* Coordinates are offsets from screen centre in units of viewport width. */
static bool project_point(const double point[3],float *x,float *y)
{
    const Placement *view=&projection.view;
    double local[3]={0};
    for (int i=0;i<3;++i)
        for (int j=0;j<3;++j) local[i]+=(point[j]-view->position[j])*view->basis[i][j];
    if (!(local[1]>0.1)) return false;
    *x=(float)(local[0]*projection.focus/local[1]);
    *y=(float)(-local[2]*projection.focus/local[1]);
    return fabsf(*x)<0.5f && fabsf(*y)<1;
}

static int cue_scale(int height) { return max(1,min(3,(height+540)/1080)); }

static bool cue_pixels(const WeaponCue *c,int w,int h,POINT *src,POINT *dst)
{
    if (w<320 || h<240 || w>16384 || h>8640) return false;
    int pad=36*cue_scale(h);
    int x=w/2+(int)(w*c->x), y=h/2+(int)(w*c->y);
    int u=w/2+(int)(w*c->u), v=h/2+(int)(w*c->v);
    if (x<pad || x>=w-pad || y<pad || y>=h-pad || u<0 || u>=w || v<0 || v>=h) return false;
    *src=(POINT){x,y}; *dst=(POINT){u,v};
    return true;
}

static bool queue_cue(uint64_t id,const double from[3],const double to[3],float progress,bool laser,bool firing)
{
    CueFrame *f=&projection.frame;
    WeaponCue c={.id=id,.progress=progress,.laser=laser,.firing=firing};
    if (!id || f->count==CUE_LIMIT || !cue_camera() || !project_point(from,&c.x,&c.y) ||
        !project_point(to,&c.u,&c.v)) return false;
    POINT src,dst;
    if (!cue_pixels(&c,projection.viewport.right,projection.viewport.bottom,&src,&dst)) return false;
    f->cues[f->count++]=c;
    ULONGLONG now=GetTickCount64();
    bool shown=false;
    AcquireSRWLockShared(&display.lock);
    if (display.shown.owner==f->owner && now-display.shown.stamp<CUE_TIMEOUT)
        for (int i=0;i<display.shown.count;++i) {
            const WeaponCue *seen=display.shown.cues+i;
            if (seen->id==id && seen->firing==firing) { shown=true; break; }
        }
    ReleaseSRWLockShared(&display.lock);
    return shown;
}

static bool stroke(HDC dc,int x,int y,int u,int v,int width,COLORREF color)
{
    HPEN pen=CreatePen(PS_SOLID,width,color);
    if (!pen) return false;
    HGDIOBJ old=SelectObject(dc,pen);
    bool drawn=old && MoveToEx(dc,x,y,NULL) && LineTo(dc,u,v);
    if (old) SelectObject(dc,old);
    DeleteObject(pen);
    return drawn;
}

static bool draw_cue(HDC dc,const WeaponCue *c,int x,int y,int u,int v,int scale)
{
    COLORREF tint=c->laser ? RGB(193,106,255) : RGB(255,154,55);
    COLORREF hot=RGB(255,249,220);
    COLORREF edge=RGB(44,18,38);
    int r=(int)((8+17*(1-c->progress))*scale);
    if (c->firing) {
        if (!stroke(dc,x,y,u,v,scale*(c->laser ? 11 : 6),edge)) return false;
        if (!stroke(dc,x,y,u,v,scale*(c->laser ? 8 : 4),tint)) return false;
        if (!stroke(dc,x,y,u,v,scale*(c->laser ? 3 : 2),hot)) return false;
    } else if (c->progress>=0.5f) {
        /* Short converging sight marks. Leave the target unobstructed. */
        int dx=(int)((u-x)*(c->progress-0.5f)),dy=(int)((v-y)*(c->progress-0.5f));
        if (!stroke(dc,x,y,x+dx,y+dy,2*scale,edge)) return false;
        if (!stroke(dc,x,y,x+dx,y+dy,scale,tint)) return false;
    }
    for (int i=0;i<4;++i) {
        int dx=i==0 ? 1 : i==1 ? -1 : 0, dy=i==2 ? 1 : i==3 ? -1 : 0;
        int a=x+r*dx,b=y+r*dy;
        int tip=r+scale*(c->firing ? 15 : 8);
        if (!stroke(dc,a,b,x+dx*tip,y+dy*tip,5*scale,edge)) return false;
        if (!stroke(dc,a,b,x+dx*tip,y+dy*tip,3*scale,c->firing ? hot : tint)) return false;
    }
    int core=(int)((2+5*c->progress)*scale);
    if (!stroke(dc,x,y,x+1,y,core*3,edge)) return false;
    if (!stroke(dc,x,y,x+1,y,core*2,tint)) return false;
    if (!stroke(dc,x,y,x+1,y,core,hot)) return false;
    return true;
}

typedef struct { HDC dc; HBITMAP surface; HGDIOBJ old; int w,h; } CueCanvas;
static void release_canvas(CueCanvas *p)
{
    if (p->surface) {
        if (p->old) SelectObject(p->dc,p->old);
        DeleteObject(p->surface);
    }
    if (p->dc) DeleteDC(p->dc);
    *p=(CueCanvas){0};
}

static bool render_cues(HWND window,CueCanvas *p,CueFrame *f)
{
    RECT client;
    POINT origin={0};
    if (!f->owner || GetForegroundWindow()!=f->owner || IsIconic(f->owner) ||
        !GetClientRect(f->owner,&client) || !ClientToScreen(f->owner,&origin)) return false;
    int w=client.right,h=client.bottom,scale=cue_scale(h);
    if (w<320 || h<240 || w>16384 || h>8640) return false;
    /* Keep only entirely on-screen emitters. Use the bounding rectangle
       of the marks, never an unconditional desktop-sized bitmap. */
    RECT box={w,h,0,0};
    int n=0;
    POINT src[CUE_LIMIT],dst[CUE_LIMIT];
    for (int i=0;i<f->count;++i) {
        WeaponCue c=f->cues[i];
        if (!cue_pixels(&c,w,h,&src[n],&dst[n])) continue;
        int x=src[n].x, y=src[n].y;
        float fraction=c.firing ? 1.f : fmaxf(0,c.progress-0.5f);
        int u=x+(int)((dst[n].x-x)*fraction), v=y+(int)((dst[n].y-y)*fraction);
        int pad=36*scale;
        box.left=min(box.left,min(x,u)-pad); box.right=max(box.right,max(x,u)+pad);
        box.top=min(box.top,min(y,v)-pad); box.bottom=max(box.bottom,max(y,v)+pad);
        f->cues[n++]=c;
    }
    f->count=n;
    if (!n) return false;
    IntersectRect(&box,&client,&box);
    SIZE size={box.right-box.left,box.bottom-box.top};
    if (size.cx>p->w || size.cy>p->h) {
        int width=max(p->w,(size.cx+127)&~127),height=max(p->h,(size.cy+127)&~127);
        if ((uint64_t)width*height>9*1024*1024) {
            width=size.cx; height=size.cy;
            if ((uint64_t)width*height>9*1024*1024) return false;
        }
        release_canvas(p);
        HDC screen=GetDC(NULL);
        if (!screen) return false;
        p->dc=CreateCompatibleDC(screen);
        p->surface=CreateCompatibleBitmap(screen,width,height);
        ReleaseDC(NULL,screen);
        if (!p->dc || !p->surface || !(p->old=SelectObject(p->dc,p->surface))) {
            release_canvas(p);
            return false;
        }
        p->w=width; p->h=height;
    }
    if (!PatBlt(p->dc,0,0,size.cx,size.cy,BLACKNESS)) return false;
    for (int i=0;i<n;++i)
        if (!draw_cue(p->dc,f->cues+i,src[i].x-box.left,src[i].y-box.top,
                      dst[i].x-box.left,dst[i].y-box.top,scale)) return false;
    POINT zero={0},at={origin.x+box.left,origin.y+box.top};
    if (!UpdateLayeredWindow(window,NULL,&at,&size,p->dc,&zero,0,NULL,ULW_COLORKEY)) return false;
    if (!IsWindowVisible(window)) ShowWindow(window,SW_SHOWNOACTIVATE);
    return IsWindowVisible(window) && GetForegroundWindow()==f->owner;
}

static DWORD WINAPI cue_thread(void *arg)
{
    HWND owner=arg;
    HINSTANCE app=GetModuleHandleW(NULL);
    WNDCLASSW cls={.lpfnWndProc=DefWindowProcW,.hInstance=app,.lpszClassName=L"HFWMachineLabFire"};
    HWND window=NULL;
    CueCanvas canvas={0};
    if (RegisterClassW(&cls) || GetLastError()==ERROR_CLASS_ALREADY_EXISTS)
        window=CreateWindowExW(WS_EX_LAYERED|WS_EX_NOACTIVATE|WS_EX_TRANSPARENT|WS_EX_TOOLWINDOW,
                              cls.lpszClassName,L"",WS_POPUP,0,0,1,1,owner,NULL,app,NULL);
    ULONGLONG last=0;
    bool failed=window==NULL;
    while (window && IsWindow(window)) {
        MSG msg;
        while (PeekMessageW(&msg,NULL,0,0,PM_REMOVE)) DispatchMessageW(&msg);
        AcquireSRWLockShared(&display.lock);
        CueFrame f=display.pending;
        ReleaseSRWLockShared(&display.lock);
        if (!f.count || f.owner!=owner || GetTickCount64()-f.stamp>=CUE_TIMEOUT) break;
        if (last!=f.stamp) {
            last=f.stamp;
            if (!render_cues(window,&canvas,&f)) {
                failed=true;
                break;
            }
            AcquireSRWLockExclusive(&display.lock);
            display.shown=f;
            ReleaseSRWLockExclusive(&display.lock);
        }
        MsgWaitForMultipleObjects(0,NULL,FALSE,16,QS_ALLINPUT);
    }
    if (window && IsWindow(window)) DestroyWindow(window);
    release_canvas(&canvas);
    AcquireSRWLockExclusive(&display.lock);
    if (failed) display.retry=GetTickCount64()+1000;
    display.shown=(CueFrame){0};
    display.running=false;
    ReleaseSRWLockExclusive(&display.lock);
    return 0;
}

static void publish_cues(void)
{
    CueFrame *f=&projection.frame;
    if (f->count || projection.active) {
        f->stamp=GetTickCount64();
        AcquireSRWLockExclusive(&display.lock);
        bool launch=f->count && !display.running && f->stamp>=display.retry;
        if (launch) display.running=true;
        display.pending=*f;
        ReleaseSRWLockExclusive(&display.lock);
        if (launch) {
            HANDLE worker=CreateThread(NULL,0,cue_thread,f->owner,0,NULL);
            if (worker) CloseHandle(worker);
            else {
                AcquireSRWLockExclusive(&display.lock);
                display.running=false;
                display.retry=f->stamp+1000;
                ReleaseSRWLockExclusive(&display.lock);
            }
        }
        projection.active=f->count!=0;
    }
    f->count=0;
    f->owner=NULL;
    projection.attempted=false;
}
