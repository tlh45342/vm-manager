#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <windows.h>
#include <commdlg.h>
#include <commctrl.h>

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "machine_config.h"

#define APP_NAME "VM Manager"
#include "build_version.h"

#define IDC_MACHINE_LIST 1001
#define IDC_NEW 1002
#define IDC_SETTINGS 1003
#define IDC_DELETE 1004
#define IDC_START 1005

#define IDC_NAME 2001
#define IDC_MEMORY 2002
#define IDC_ARCH 2006
#define IDC_MACHINE_ICON 2003
#define IDC_BIOS 2004
#define IDC_BIOS_BROWSE 2005
#define IDC_I0M 2010
#define IDC_I0M_BROWSE 2011
#define IDC_I0S 2012
#define IDC_I0S_BROWSE 2013
#define IDC_I1M 2014
#define IDC_I1M_BROWSE 2015
#define IDC_I1S 2016
#define IDC_I1S_BROWSE 2017
#define IDC_SWITCH_HOST 2020
#define IDC_SWITCH_PORT 2021
#define IDC_MAC 2022
#define IDC_NETWORK_NAME 2023
#define IDC_NETWORK_VNI 2024
#define IDC_NETWORK_ENABLED 2025
#define IDC_IDE_ENABLED 2026
#define IDC_FDC_ENABLED 2027
#define IDC_VIDEO_TYPE 2028
#define IDC_STORAGE_TYPE0 2040
#define IDC_STORAGE_BROWSE0 2050
#define IDC_FD0 2060
#define IDC_FD1 2061
#define IDC_FD0_BROWSE 2062
#define IDC_FD1_BROWSE 2063
#define IDC_SAVE 2090
#define IDC_CANCEL 2091

#define MAX_MACHINES 256

typedef struct machine_item {
    char path[VM_MACHINE_PATH_MAX];
    vm_machine_config_t cfg;
    int status;
} machine_item_t;

static HINSTANCE g_instance;
static HWND g_main;
static HWND g_list;
static machine_item_t g_items[MAX_MACHINES];
static unsigned g_item_count;
static char g_machine_dir[VM_MACHINE_PATH_MAX];
static HBRUSH g_main_brush;
static HBRUSH g_content_brush;

/* Worker owns a snapshot; only the UI thread touches g_items. */
#define WM_STATUS_READY (WM_APP+41)
typedef struct status_probe {
    char path[VM_MACHINE_PATH_MAX], name[VM_MACHINE_NAME_MAX];
    unsigned port;
    int running;
} status_probe_t;
typedef struct status_batch {
    HWND wnd;
    unsigned generation, count;
    status_probe_t probes[MAX_MACHINES];
} status_batch_t;
static unsigned status_generation;
static int status_busy;
static int management_request(const status_probe_t *p, int stop)
{
    SOCKET s; struct sockaddr_in a; fd_set f; struct timeval tv;
    u_long nonblocking=1; int err=0, len=sizeof(err), n, used=0;
    char buf[512], name[VM_MACHINE_NAME_MAX]; unsigned long pid;
    DWORD timeout=350;
    s=socket(AF_INET,SOCK_STREAM,IPPROTO_TCP);
    if(s==INVALID_SOCKET)return 0;
    memset(&a,0,sizeof(a)); a.sin_family=AF_INET;
    a.sin_addr.s_addr=htonl(INADDR_LOOPBACK); a.sin_port=htons((u_short)p->port);
    if(ioctlsocket(s,FIONBIO,&nonblocking))goto fail;
    if(connect(s,(struct sockaddr*)&a,sizeof(a))==SOCKET_ERROR){
        if(WSAGetLastError()!=WSAEWOULDBLOCK)goto fail;
        FD_ZERO(&f); FD_SET(s,&f); tv.tv_sec=0; tv.tv_usec=350000;
        if(select(0,NULL,&f,NULL,&tv)<=0 || getsockopt(s,SOL_SOCKET,SO_ERROR,(char*)&err,&len)||err)goto fail;
    }
    nonblocking=0; if(ioctlsocket(s,FIONBIO,&nonblocking))goto fail;
    setsockopt(s,SOL_SOCKET,SO_RCVTIMEO,(char*)&timeout,sizeof(timeout));
    setsockopt(s,SOL_SOCKET,SO_SNDTIMEO,(char*)&timeout,sizeof(timeout));
    {char cmd[256]; int count=stop?snprintf(cmd,sizeof(cmd),"STOP %s\n",p->name):snprintf(cmd,sizeof(cmd),"STATUS\n");
     if(count<=0||count>=(int)sizeof(cmd)||send(s,cmd,count,0)!=count)goto fail;}
    { ULONGLONG deadline=GetTickCount64()+350;
      while(used<(int)sizeof(buf)-1 && GetTickCount64()<deadline){
        n=recv(s,buf+used,1,0); if(n!=1)goto fail;
        if(buf[used++]=='\n')break;
      }}
    if(!used||buf[used-1]!='\n')goto fail;
    buf[used]=0; buf[strcspn(buf,"\r\n")]=0;
    closesocket(s);
    if(stop)return !strcmp(buf,"OK STOPPING");
    return sscanf(buf,"OK RUNNING %lu %127[^\n]",&pid,name)==2 && pid>0 && pid<=0x7fffffffUL && !strcmp(name,p->name)?(int)pid:0;
fail:
    closesocket(s); return 0;
}
static DWORD WINAPI status_worker(LPVOID arg)
{
    status_batch_t *b=arg; WSADATA ws; unsigned i;
    if(!WSAStartup(MAKEWORD(2,2),&ws)){
        for(i=0;i<b->count;i++)b->probes[i].running=management_request(&b->probes[i],0);
        WSACleanup();
    }
    if(!PostMessageA(b->wnd,WM_STATUS_READY,0,(LPARAM)b))free(b);
    return 0;
}
static void poll_status(HWND wnd)
{
    status_batch_t *b; HANDLE thread; unsigned i;
    if(status_busy)return;
    b=calloc(1,sizeof(*b)); if(!b)return;
    b->wnd=wnd; b->generation=status_generation;
    for(i=0;i<g_item_count;i++){
        vm_machine_config_t *c=&g_items[i].cfg; status_probe_t *p;
        if(strcmp(c->emulator,"native")&&strcmp(c->emulator,"smelter"))continue;
        if(strcmp(c->host_mode,"local")||!c->management_enabled||strcmp(c->management_bind,"127.0.0.1")||!c->management_port||c->management_port>65535)continue;
        p=&b->probes[b->count++];
        memcpy(p->path,g_items[i].path,sizeof(p->path)); p->path[sizeof(p->path)-1]=0;
        snprintf(p->name,sizeof(p->name),"%s",c->name); p->port=c->management_port;
    }
    if(!b->count){free(b);return;}
    status_busy=1; thread=CreateThread(NULL,0,status_worker,b,0,NULL);
    if(thread)CloseHandle(thread); else {status_busy=0;free(b);}
}

#define UI_SURFACE_COLOR RGB(218, 222, 226)
#define UI_CONTENT_COLOR RGB(255, 255, 255)

typedef struct editor_state {
    HWND wnd;
    HWND name, arch, icon, bios, bios_browse;
    HWND hw_list, page_box;
    HWND engine_label, engine, snapshot, no_reboot, no_shutdown, xcp, esxi, tcg, host_label, host_mode, host_address, host_address_label, vnc_enable, vnc_port, vnc_port_label, vnc_bind, vnc_bind_label;
    HWND management_enable, management_bind, management_bind_label, management_port, management_port_label;
    HWND cpu_label, cpu_count, cpu_note;
    HWND mem_label, memory, mem_note;
    HWND storage_title, i0m_label, i0m, i0m_browse, i0s_label, i0s, i0s_browse;
    HWND i1m_label, i1m, i1m_browse, i1s_label, i1s, i1s_browse, add_storage;
    HWND ide_enabled, fdc_enabled, video_label, video_type;
    HWND types[4], floppy[2], floppy_labels[2], floppy_browse[2];
    HWND network_title, nic0_label, network_enabled, switch_host_label, switch_host, switch_port_label, switch_port;
    HWND mac_label, mac, network_note, add_nic;
    HWND network_name_label, network_name, network_vni_label, network_vni;
    int editing_index;
    int accepted;
    vm_machine_config_t cfg;
} editor_state_t;



static const char *g_icon_names[] = { "linux", "windows", "debian", "unix", "server", "arm7", "t32", "x86", "freebsd", "router", "database", "workstation", "aarch64" };
#define ICON_NAME_COUNT (sizeof(g_icon_names) / sizeof(g_icon_names[0]))

static void center_window_on_monitor(HWND wnd)
{
    RECT wr, work;
    MONITORINFO mi;
    HMONITOR mon;
    int w, h, x, y;
    if (!GetWindowRect(wnd, &wr)) return;
    mon = MonitorFromWindow(wnd, MONITOR_DEFAULTTONEAREST);
    memset(&mi, 0, sizeof(mi));
    mi.cbSize = sizeof(mi);
    if (!GetMonitorInfoA(mon, &mi)) return;
    work = mi.rcWork;
    w = wr.right - wr.left;
    h = wr.bottom - wr.top;
    x = work.left + ((work.right - work.left) - w) / 2;
    y = work.top + ((work.bottom - work.top) - h) / 2;
    SetWindowPos(wnd, NULL, x, y, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
}

static int icon_index(const char *name)
{
    size_t i;
    for (i = 0; i < ICON_NAME_COUNT; ++i)
        if (name && _stricmp(name, g_icon_names[i]) == 0) return (int)i;
    return 6;
}

static void fill_rect_color(HDC dc, int l, int t, int r, int b, COLORREF c)
{
    RECT rc = { l, t, r, b };
    HBRUSH br = CreateSolidBrush(c);
    FillRect(dc, &rc, br);
    DeleteObject(br);
}

static void draw_machine_icon(HDC dc, int x, int y, int size, const char *name)
{
    int k = icon_index(name);
    int m = size / 8;
    HPEN oldpen, pen;
    HBRUSH oldbrush, br;
    SetBkMode(dc, TRANSPARENT);
    if (k == 0) { /* Linux-ish penguin */
        br = CreateSolidBrush(RGB(35,35,38)); oldbrush = SelectObject(dc, br);
        Ellipse(dc, x+m, y, x+size-m, y+size-m/2); SelectObject(dc, oldbrush); DeleteObject(br);
        br = CreateSolidBrush(RGB(245,245,240)); oldbrush = SelectObject(dc, br);
        Ellipse(dc, x+size/3, y+size/3, x+size*2/3, y+size*7/8); SelectObject(dc, oldbrush); DeleteObject(br);
        br = CreateSolidBrush(RGB(245,170,25)); oldbrush = SelectObject(dc, br);
        POINT beak[3]={{x+size/2,y+size/3},{x+size/3,y+size/2},{x+size*2/3,y+size/2}};
        Polygon(dc, beak, 3);
        Ellipse(dc,x+m,y+size*3/4,x+size/2,y+size); Ellipse(dc,x+size/2,y+size*3/4,x+size-m,y+size);
        SelectObject(dc, oldbrush); DeleteObject(br);
    } else if (k == 1) { /* four-pane desktop */
        int gap=2, q=(size-gap*3)/2;
        fill_rect_color(dc,x+gap,y+gap,x+gap+q,y+gap+q,RGB(40,145,235));
        fill_rect_color(dc,x+gap*2+q,y+gap,x+size-gap,y+gap+q,RGB(40,145,235));
        fill_rect_color(dc,x+gap,y+gap*2+q,x+gap+q,y+size-gap,RGB(40,145,235));
        fill_rect_color(dc,x+gap*2+q,y+gap*2+q,x+size-gap,y+size-gap,RGB(40,145,235));
    } else if (k == 2) { /* Debian-inspired swirl */
        pen=CreatePen(PS_SOLID,size>=40?4:3,RGB(205,25,70)); oldpen=SelectObject(dc,pen);
        Arc(dc,x+m,y+m,x+size-m,y+size-m,x+size-m,y+size/2,x+size/2,y+m);
        Arc(dc,x+size/4,y+size/4,x+size*3/4,y+size*3/4,x+size*3/4,y+size/2,x+size/2,y+size/4);
        Arc(dc,x+size*3/8,y+size*3/8,x+size*5/8,y+size*5/8,x+size*5/8,y+size/2,x+size/2,y+size*3/8);
        SelectObject(dc,oldpen); DeleteObject(pen);
    } else if (k == 3) { /* Unix terminal */
        fill_rect_color(dc,x+m,y+m,x+size-m,y+size-m,RGB(28,30,32));
        pen=CreatePen(PS_SOLID,2,RGB(60,220,80)); oldpen=SelectObject(dc,pen);
        MoveToEx(dc,x+size/4,y+size/3,NULL); LineTo(dc,x+size/2,y+size/2); LineTo(dc,x+size/4,y+size*2/3);
        MoveToEx(dc,x+size/2,y+size*2/3,NULL); LineTo(dc,x+size*3/4,y+size*2/3);
        SelectObject(dc,oldpen); DeleteObject(pen);
    } else if (k == 4) { /* server */
        int i;
        fill_rect_color(dc,x+m,y,x+size-m,y+size,RGB(55,58,62));
        for(i=0;i<3;i++) { int yy=y+3+i*(size-4)/3; fill_rect_color(dc,x+m+3,yy,x+size-m-3,yy+(size-8)/4,RGB(25,27,29)); fill_rect_color(dc,x+size-m-7,yy+2,x+size-m-4,yy+5,RGB(35,170,235)); }
    } else if(k==8) { /* FreeBSD-inspired red daemon silhouette */
        HBRUSH b=CreateSolidBrush(RGB(190,40,48)); HBRUSH old=(HBRUSH)SelectObject(dc,b);
        Ellipse(dc,x+m,y+m,x+size-m,y+size-m);
        POINT horns[3]={{x+size/4,y+size/3},{x+m,y},{x+size/2,y+size/4}};
        Polygon(dc,horns,3);
        POINT horns2[3]={{x+size*3/4,y+size/3},{x+size-m,y},{x+size/2,y+size/4}};
        Polygon(dc,horns2,3);
        SelectObject(dc,old);DeleteObject(b);
    } else if(k==9) { /* router */
        fill_rect_color(dc,x+m,y+size/3,x+size-m,y+size*3/4,RGB(54,104,172));
        pen=CreatePen(PS_SOLID,2,RGB(220,235,250));oldpen=SelectObject(dc,pen);
        MoveToEx(dc,x+size/4,y+size/2,NULL);LineTo(dc,x+size*3/4,y+size/2);
        MoveToEx(dc,x+size/2,y+size/3,NULL);LineTo(dc,x+size/2,y+size/5);
        SelectObject(dc,oldpen);DeleteObject(pen);
    } else if(k==10) { /* database cylinder */
        HBRUSH b=CreateSolidBrush(RGB(87,123,175));HBRUSH old=(HBRUSH)SelectObject(dc,b);
        Rectangle(dc,x+m,y+size/4,x+size-m,y+size*3/4);
        Ellipse(dc,x+m,y+size/8,x+size-m,y+size*3/8);
        Ellipse(dc,x+m,y+size*5/8,x+size-m,y+size*7/8);
        SelectObject(dc,old);DeleteObject(b);
    } else if(k==11) { /* workstation monitor */
        fill_rect_color(dc,x+m,y+m,x+size-m,y+size*2/3,RGB(47,75,105));
        fill_rect_color(dc,x+m+3,y+m+3,x+size-m-3,y+size*2/3-3,RGB(91,172,213));
        fill_rect_color(dc,x+size/2-2,y+size*2/3,x+size/2+2,y+size*7/8,RGB(70,75,83));
        fill_rect_color(dc,x+size/4,y+size*7/8,x+size*3/4,y+size*7/8+2,RGB(70,75,83));
    } else { /* architecture chips */
        int i;
        COLORREF body = (k == 5) ? RGB(214,72,52) :
                        (k == 6) ? RGB(24,166,181) :
                        (k == 12) ? RGB(93,72,173) :
                                   RGB(38,142,96);
        COLORREF edge = (k == 5) ? RGB(125,38,28) :
                        (k == 6) ? RGB(12,92,102) :
                        (k == 12) ? RGB(51,35,106) :
                                   RGB(20,86,58);
        COLORREF pins = (k == 7 || k == 12) ? RGB(224,178,64) : RGB(205,210,218);

        fill_rect_color(dc,x+m,y+m,x+size-m,y+size-m,body);
        pen=CreatePen(PS_SOLID,1,edge); oldpen=SelectObject(dc,pen);
        Rectangle(dc,x+m,y+m,x+size-m,y+size-m);
        SelectObject(dc,oldpen); DeleteObject(pen);

        pen=CreatePen(PS_SOLID,2,pins); oldpen=SelectObject(dc,pen);
        for(i=0;i<4;i++) {
            int p=y+m+3+i*(size-2*m-6)/3;
            int hp=x+m+3+i*(size-2*m-6)/3;
            MoveToEx(dc,x,p,NULL); LineTo(dc,x+m,p);
            MoveToEx(dc,x+size-m,p,NULL); LineTo(dc,x+size,p);
            MoveToEx(dc,hp,y,NULL); LineTo(dc,hp,y+m);
            MoveToEx(dc,hp,y+size-m,NULL); LineTo(dc,hp,y+size);
        }
        SelectObject(dc,oldpen); DeleteObject(pen);

        /* T32 stays an unadorned colored chip; ARM/x86 carry a small mark. */
        if (k != 6) {
            const char *mark = (k == 5) ? "ARM" : "x86";
            SetTextColor(dc,RGB(255,255,255));
            { HFONT f=CreateFontA(-(size/4),0,0,0,FW_BOLD,FALSE,FALSE,FALSE,ANSI_CHARSET,
                                  OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,DEFAULT_QUALITY,
                                  DEFAULT_PITCH|FF_DONTCARE,"Segoe UI");
              HFONT of=(HFONT)SelectObject(dc,f);
              RECT r={x+m,y+m,x+size-m,y+size-m};
              DrawTextA(dc,mark,-1,&r,DT_CENTER|DT_VCENTER|DT_SINGLELINE);
              SelectObject(dc,of); DeleteObject(f); }
        }
    }
}

static void message(HWND owner, const char *text, UINT flags)
{
    MessageBoxA(owner, text, APP_NAME, flags);
}

static int path_copy(char *dst, size_t dst_size, const char *src)
{
    size_t n;
    if (!dst || dst_size == 0 || !src) return 0;
    n = strlen(src);
    if (n >= dst_size) return 0;
    memcpy(dst, src, n + 1);
    return 1;
}

static int path_join(char *dst, size_t dst_size,
                     const char *dir, const char *name)
{
    size_t dlen, nlen;
    int need_sep;
    if (!dst || dst_size == 0 || !dir || !name) return 0;
    dlen = strlen(dir);
    nlen = strlen(name);
    need_sep = dlen != 0 && dir[dlen - 1] != '\\' && dir[dlen - 1] != '/';
    if (dlen + (size_t)need_sep + nlen + 1 > dst_size) return 0;
    memcpy(dst, dir, dlen);
    if (need_sep) dst[dlen++] = '\\';
    memcpy(dst + dlen, name, nlen + 1);
    return 1;
}

static int ensure_directory(const char *path)
{
    char tmp[VM_MACHINE_PATH_MAX];
    char *p;
    if (!path_copy(tmp, sizeof(tmp), path)) return 0;
    for (p = tmp + 3; *p; ++p) {
        if (*p == '\\' || *p == '/') {
            char save = *p;
            *p = '\0';
            CreateDirectoryA(tmp, NULL);
            *p = save;
        }
    }
    if (CreateDirectoryA(tmp, NULL) || GetLastError() == ERROR_ALREADY_EXISTS) return 1;
    return 0;
}

static int init_machine_dir(void)
{
    const char *home = getenv("USERPROFILE");
    if (!home || !*home) return 0;
    if (!path_join(g_machine_dir, sizeof(g_machine_dir), home, ".vmmanager\\machines")) return 0;
    return ensure_directory(g_machine_dir);
}

static int has_ini_suffix(const char *name)
{
    size_t n = strlen(name);
    return n >= 4 && _stricmp(name + n - 4, ".ini") == 0;
}

static void swap_items(unsigned a,unsigned b)
{
    machine_item_t tmp=g_items[a];g_items[a]=g_items[b];g_items[b]=tmp;
}
static void load_order(void)
{
    char path[VM_MACHINE_PATH_MAX],line[VM_MACHINE_PATH_MAX+4];
    unsigned pos=0,j;FILE *fp;
    if(!path_join(path,sizeof(path),g_machine_dir,"order.txt"))return;
    fp=fopen(path,"r");if(!fp)return;
    while(pos<g_item_count&&fgets(line,sizeof(line),fp)){
        line[strcspn(line,"\r\n")]=0;
        for(j=pos;j<g_item_count;j++)if(!_stricmp(line,g_items[j].path)){
            for(;j>pos;j--)swap_items(j,j-1);
            pos++;break;
        }
    }
    fclose(fp);
}
static int save_order(void)
{
    char path[VM_MACHINE_PATH_MAX],tmp[VM_MACHINE_PATH_MAX];unsigned i;FILE *fp;
    if(!path_join(path,sizeof(path),g_machine_dir,"order.txt")||!path_join(tmp,sizeof(tmp),g_machine_dir,"order.tmp"))return 0;
    fp=fopen(tmp,"w");if(!fp)return 0;
    for(i=0;i<g_item_count;i++)if(fprintf(fp,"%s\n",g_items[i].path)<0){fclose(fp);DeleteFileA(tmp);return 0;}
    if(fclose(fp)!=0){DeleteFileA(tmp);return 0;}
    return MoveFileExA(tmp,path,MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)!=0;
}
static void render_items(int selected)
{
    unsigned i;
    SendMessageA(g_list,LB_RESETCONTENT,0,0);
    for(i=0;i<g_item_count;i++)SendMessageA(g_list,LB_ADDSTRING,0,(LPARAM)g_items[i].cfg.name);
    SendMessageA(g_list,LB_SETCURSEL,selected,0);
}
static void move_item(int from,int to)
{
    int i;
    if(from<0||to<0||(unsigned)from>=g_item_count||(unsigned)to>=g_item_count||from==to)return;
    for(i=from;i!=to;){int next=i+(to>i?1:-1);swap_items(i,next);i=next;}
    if(!save_order()){for(i=to;i!=from;){int next=i+(from>i?1:-1);swap_items(i,next);i=next;}message(g_main,"Could not save machine order.",MB_OK|MB_ICONERROR);return;}
    render_items(to);
}
static void refresh_list(void)
{
    WIN32_FIND_DATAA fd;
    HANDLE h;
    char pattern[VM_MACHINE_PATH_MAX];
    int keep = (int)SendMessageA(g_list, LB_GETCURSEL, 0, 0);
    ++status_generation;
    g_item_count = 0;
    SendMessageA(g_list, LB_RESETCONTENT, 0, 0);
    if (!path_join(pattern, sizeof(pattern), g_machine_dir, "*.ini")) {
        message(g_main, "Machine directory path is too long.", MB_OK | MB_ICONERROR);
        return;
    }
    h = FindFirstFileA(pattern, &fd);
    if (h != INVALID_HANDLE_VALUE) {
        do {
            char err[256];
            machine_item_t *item;
            if ((fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || !has_ini_suffix(fd.cFileName)) continue;
            if (g_item_count >= MAX_MACHINES) break;
            item = &g_items[g_item_count];
            item->status=0;
            if (!path_join(item->path, sizeof(item->path), g_machine_dir, fd.cFileName)) continue;
            if (!vm_machine_config_load(item->path, &item->cfg, err, sizeof(err))) continue;
            ++g_item_count;
        } while (FindNextFileA(h, &fd));
        FindClose(h);
    }
    load_order();
    render_items(-1);
    if (g_item_count) {
        if (keep < 0 || (unsigned)keep >= g_item_count) keep = 0;
        SendMessageA(g_list, LB_SETCURSEL, (WPARAM)keep, 0);
    }
}

static int selected_index(void)
{
    LRESULT i = SendMessageA(g_list, LB_GETCURSEL, 0, 0);
    return i == LB_ERR ? -1 : (int)i;
}

static void slugify(const char *name, char *out, size_t n)
{
    size_t j = 0;
    int dash = 0;
    while (*name && j + 1 < n) {
        unsigned char c = (unsigned char)*name++;
        if (isalnum(c)) {
            out[j++] = (char)tolower(c);
            dash = 0;
        } else if (!dash && j && j + 1 < n) {
            out[j++] = '-';
            dash = 1;
        }
    }
    while (j && out[j - 1] == '-') --j;
    if (!j) snprintf(out, n, "machine"); else out[j] = '\0';
}

static void browse_file(HWND owner, HWND edit, const char *filter)
{
    OPENFILENAMEA ofn;
    char path[MAX_PATH * 4] = "";
    GetWindowTextA(edit, path, sizeof(path));
    memset(&ofn, 0, sizeof(ofn));
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = owner;
    ofn.lpstrFile = path;
    ofn.nMaxFile = sizeof(path);
    ofn.lpstrFilter = filter;
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST;
    if (GetOpenFileNameA(&ofn)) SetWindowTextA(edit, path);
}

static HWND add_label(HWND w, const char *text, int x, int y, int width)
{
    return CreateWindowExA(0, "STATIC", text, WS_CHILD | WS_VISIBLE,
                           x, y + 3, width, 20, w, NULL, g_instance, NULL);
}
static HWND add_edit(HWND w, const char *text, int id, int x, int y, int width)
{
    return CreateWindowExA(WS_EX_CLIENTEDGE, "EDIT", text,
                           WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL,
                           x, y, width, 24, w, (HMENU)(INT_PTR)id, g_instance, NULL);
}
static HWND add_button(HWND w, const char *text, int id, int x, int y, int width)
{
    return CreateWindowExA(0, "BUTTON", text, WS_CHILD | WS_VISIBLE | WS_TABSTOP,
                           x, y, width, 25, w, (HMENU)(INT_PTR)id, g_instance, NULL);
}

static const char *g_hw_names[] = { "Emulator", "CPU", "Memory", "Storage", "Network", "Graphics", "Console", "Management" };
#define HW_COUNT 8
#define IDC_HW_LIST 2100
#define IDC_CPU_COUNT 2101
#define IDC_ADD_STORAGE 2102
#define IDC_ADD_NIC 2103

typedef enum hw_icon_kind { HW_CPU, HW_MEMORY, HW_STORAGE, HW_NETWORK, HW_DISK, HW_CDROM, HW_NIC, HW_VIDEO, HW_EMULATOR, HW_CONSOLE } hw_icon_kind_t;

static void draw_hw_icon(HDC dc, int x, int y, int size, hw_icon_kind_t kind)
{
    HPEN pen, oldpen;
    HBRUSH br, oldbrush;
    int m = size / 6, i;
    COLORREF ink = RGB(65, 72, 80), fill = RGB(220, 226, 232), accent = RGB(64, 132, 196);
    pen = CreatePen(PS_SOLID, 2, ink); oldpen = (HPEN)SelectObject(dc, pen);
    br = CreateSolidBrush(fill); oldbrush = (HBRUSH)SelectObject(dc, br);
    if (kind == HW_EMULATOR) {
        fill_rect_color(dc,x+2,y+3,x+size-2,y+size/2,RGB(150,112,197));
        Rectangle(dc,x+2,y+size/2,x+size/2,y+size-3);
        Rectangle(dc,x+size/2+2,y+size/2,x+size-2,y+size-3);
        MoveToEx(dc,x+size/2,y+5,NULL); LineTo(dc,x+size/2,y+size/2-2);
    } else if (kind == HW_CONSOLE) {
        Rectangle(dc,x+2,y+3,x+size-2,y+size-3);
        fill_rect_color(dc,x+4,y+5,x+size-4,y+size-5,RGB(65,72,80));
        {HPEN gold=CreatePen(PS_SOLID,2,RGB(235,178,80)); HPEN prev=(HPEN)SelectObject(dc,gold);
        MoveToEx(dc,x+6,y+8,NULL); LineTo(dc,x+11,y+13); LineTo(dc,x+6,y+18);
        MoveToEx(dc,x+13,y+18,NULL); LineTo(dc,x+20,y+18);
        SelectObject(dc,prev); DeleteObject(gold);}
    } else if (kind == HW_CPU) {
        Rectangle(dc, x+m, y+m, x+size-m, y+size-m);
        for (i=0;i<4;i++) { int p=y+m+3+i*(size-2*m-6)/3; MoveToEx(dc,x,p,NULL); LineTo(dc,x+m,p); MoveToEx(dc,x+size-m,p,NULL); LineTo(dc,x+size,p); }
        for (i=0;i<4;i++) { int p=x+m+3+i*(size-2*m-6)/3; MoveToEx(dc,p,y,NULL); LineTo(dc,p,y+m); MoveToEx(dc,p,y+size-m,NULL); LineTo(dc,p,y+size); }
        fill_rect_color(dc,x+size/3,y+size/3,x+size*2/3,y+size*2/3,accent);
    } else if (kind == HW_MEMORY) {
        Rectangle(dc,x+2,y+size/4,x+size-2,y+size*3/4);
        for(i=0;i<4;i++) fill_rect_color(dc,x+5+i*(size-10)/4,y+size/3,x+10+i*(size-10)/4,y+size*2/3,accent);
        for(i=0;i<5;i++){ int p=x+4+i*(size-8)/4; MoveToEx(dc,p,y+size*3/4,NULL); LineTo(dc,p,y+size-2); }
    } else if (kind == HW_STORAGE || kind == HW_DISK) {
        RoundRect(dc,x+2,y+3,x+size-2,y+size-3,5,5);
        Ellipse(dc,x+size/5,y+size/5,x+size*4/5,y+size*4/5);
        Ellipse(dc,x+size*2/5,y+size*2/5,x+size*3/5,y+size*3/5);
    } else if (kind == HW_CDROM) {
        Ellipse(dc,x+2,y+2,x+size-2,y+size-2); Ellipse(dc,x+size*2/5,y+size*2/5,x+size*3/5,y+size*3/5);
    } else if (kind == HW_VIDEO) {
        Rectangle(dc,x+2,y+3,x+size-2,y+size*3/4);
        fill_rect_color(dc,x+6,y+7,x+size-6,y+size*3/4-4,accent);
        MoveToEx(dc,x+size/2,y+size*3/4,NULL);LineTo(dc,x+size/2,y+size-3);
        MoveToEx(dc,x+size/4,y+size-3,NULL);LineTo(dc,x+size*3/4,y+size-3);
    } else if (kind == HW_NETWORK) {
        Ellipse(dc,x+size/2-4,y+2,x+size/2+4,y+10); Ellipse(dc,x+2,y+size-10,x+10,y+size-2); Ellipse(dc,x+size-10,y+size-10,x+size-2,y+size-2);
        MoveToEx(dc,x+size/2,y+10,NULL); LineTo(dc,x+6,y+size-10); MoveToEx(dc,x+size/2,y+10,NULL); LineTo(dc,x+size-6,y+size-10); MoveToEx(dc,x+10,y+size-6,NULL); LineTo(dc,x+size-10,y+size-6);
    } else {
        Rectangle(dc,x+3,y+size/4,x+size-3,y+size*3/4); fill_rect_color(dc,x+size/3,y+size/3,x+size*2/3,y+size*2/3,accent);
        MoveToEx(dc,x+size/2,y+size*3/4,NULL); LineTo(dc,x+size/2,y+size-2);
    }
    SelectObject(dc, oldbrush); DeleteObject(br); SelectObject(dc, oldpen); DeleteObject(pen);
}

static void show_control(HWND h, int show) { if (h) ShowWindow(h, show ? SW_SHOW : SW_HIDE); }

static void editor_show_page(editor_state_t *s, int page)
{
    HWND cpu[] = { s->cpu_label, s->cpu_count, s->cpu_note };
    HWND mem[] = { s->mem_label, s->memory, s->mem_note };
    HWND sto[] = { s->storage_title, s->i0m_label, s->i0m, s->i0m_browse, s->i0s_label, s->i0s, s->i0s_browse,
                   s->i1m_label, s->i1m, s->i1m_browse, s->i1s_label, s->i1s, s->i1s_browse, s->add_storage, s->types[0],s->types[1],s->types[2],s->types[3],
                   s->floppy[0],s->floppy[1],s->floppy_labels[0],s->floppy_labels[1],s->floppy_browse[0],s->floppy_browse[1],s->ide_enabled,s->fdc_enabled };
    HWND net[] = { s->network_title, s->nic0_label, s->switch_host_label, s->switch_host, s->switch_port_label, s->switch_port,
                   s->mac_label, s->mac, s->network_note, s->add_nic, s->network_enabled, s->network_name_label, s->network_name, s->network_vni_label, s->network_vni };
    HWND video[]={s->video_label,s->video_type};
    HWND em[]={s->engine_label,s->engine,s->snapshot,s->no_reboot,s->no_shutdown,s->xcp,s->esxi,s->tcg,s->host_label,s->host_mode,s->host_address,s->host_address_label};
    HWND mg[]={s->management_enable,s->management_bind,s->management_bind_label,s->management_port,s->management_port_label};
    HWND con[]={s->vnc_enable,s->vnc_port,s->vnc_port_label,s->vnc_bind,s->vnc_bind_label};
    size_t i;
    for(i=0;i<sizeof(mg)/sizeof(mg[0]);i++)show_control(mg[i],page==7);
    for(i=0;i<sizeof(con)/sizeof(con[0]);i++)show_control(con[i],page==6);
    for(i=0;i<sizeof(em)/sizeof(em[0]);i++)show_control(em[i],page==0);
    for(i=0;i<sizeof(video)/sizeof(video[0]);i++)show_control(video[i],page==5);
    for(i=0;i<sizeof(cpu)/sizeof(cpu[0]);i++) show_control(cpu[i], page==1);
    for(i=0;i<sizeof(mem)/sizeof(mem[0]);i++) show_control(mem[i], page==2);
    for(i=0;i<sizeof(sto)/sizeof(sto[0]);i++) show_control(sto[i], page==3);
    for(i=0;i<sizeof(net)/sizeof(net[0]);i++) show_control(net[i], page==4);
}

static LRESULT CALLBACK editor_proc(HWND wnd, UINT msg, WPARAM wp, LPARAM lp)
{
    editor_state_t *s = (editor_state_t *)GetWindowLongPtrA(wnd, GWLP_USERDATA);
    switch (msg) {
    case WM_CREATE: {
        CREATESTRUCTA *cs = (CREATESTRUCTA *)lp;
        char mem[32], cpu[16], port[16], vni[24];
        s = (editor_state_t *)cs->lpCreateParams; s->wnd = wnd; SetWindowLongPtrA(wnd, GWLP_USERDATA, (LONG_PTR)s);
        add_label(wnd,"Machine name:",18,18,100); s->name=add_edit(wnd,s->cfg.name,IDC_NAME,120,15,300);
        add_label(wnd,"Architecture:",440,18,85); s->arch=CreateWindowExA(0,"COMBOBOX","",WS_CHILD|WS_VISIBLE|WS_TABSTOP|CBS_DROPDOWNLIST,525,15,180,120,wnd,(HMENU)(INT_PTR)IDC_ARCH,g_instance,NULL);
        SendMessageA(s->arch,CB_ADDSTRING,0,(LPARAM)"t32"); SendMessageA(s->arch,CB_ADDSTRING,0,(LPARAM)"arm7"); SendMessageA(s->arch,CB_ADDSTRING,0,(LPARAM)"x86"); SendMessageA(s->arch,CB_ADDSTRING,0,(LPARAM)"aarch64");
        SendMessageA(s->arch,CB_ADDSTRING,0,(LPARAM)"x86-64");
        SendMessageA(s->arch,CB_SETCURSEL,(WPARAM)(_stricmp(s->cfg.architecture,"x86-64")==0?4:(_stricmp(s->cfg.architecture,"arm7")==0?1:(_stricmp(s->cfg.architecture,"x86")==0?2:(_stricmp(s->cfg.architecture,"aarch64")==0?3:0)))),0);
        add_label(wnd,"Machine icon:",18,55,100); s->icon=CreateWindowExA(0,"COMBOBOX","",WS_CHILD|WS_VISIBLE|WS_TABSTOP|CBS_DROPDOWNLIST|CBS_OWNERDRAWFIXED|CBS_HASSTRINGS,120,52,180,252,wnd,(HMENU)(INT_PTR)IDC_MACHINE_ICON,g_instance,NULL);
        { size_t i; for(i=0;i<ICON_NAME_COUNT;i++) SendMessageA(s->icon,CB_ADDSTRING,0,(LPARAM)g_icon_names[i]); }
        SendMessageA(s->icon,CB_SETMINVISIBLE,8,0);
        SendMessageA(s->icon,CB_SETCURSEL,(WPARAM)icon_index(s->cfg.icon),0);
        add_label(wnd,"BIOS:",320,55,45); s->bios=add_edit(wnd,s->cfg.bios,IDC_BIOS,365,52,260); s->bios_browse=add_button(wnd,"Browse...",IDC_BIOS_BROWSE,633,51,72);

        s->hw_list=CreateWindowExA(WS_EX_CLIENTEDGE,"LISTBOX","",WS_CHILD|WS_VISIBLE|WS_TABSTOP|LBS_NOTIFY|LBS_OWNERDRAWFIXED|LBS_HASSTRINGS,18,100,170,330,wnd,(HMENU)(INT_PTR)IDC_HW_LIST,g_instance,NULL);
        { int i; for(i=0;i<HW_COUNT;i++) SendMessageA(s->hw_list,LB_ADDSTRING,0,(LPARAM)g_hw_names[i]); } SendMessageA(s->hw_list,LB_SETCURSEL,0,0);
        s->page_box=CreateWindowExA(WS_EX_CLIENTEDGE,"STATIC","",WS_CHILD|WS_VISIBLE,205,100,500,330,wnd,NULL,g_instance,NULL);

        snprintf(cpu,sizeof(cpu),"%u",s->cfg.cpu_count?s->cfg.cpu_count:1u); s->cpu_label=add_label(wnd,"Processors:",230,135,100); s->cpu_count=add_edit(wnd,cpu,IDC_CPU_COUNT,335,132,80); s->cpu_note=NULL;
        snprintf(mem,sizeof(mem),"%u",s->cfg.memory_mb); s->mem_label=add_label(wnd,"Memory (MB):",230,135,100); s->memory=add_edit(wnd,mem,IDC_MEMORY,335,132,100); s->mem_note=add_label(wnd,"Guest physical memory assigned to this machine.",230,175,350);

        s->storage_title=add_label(wnd,"IDE attachments (position / guest device / image)",230,116,430);
        s->ide_enabled=CreateWindowExA(0,"BUTTON","Enable IDE controller",WS_CHILD|WS_VISIBLE|WS_TABSTOP|BS_AUTOCHECKBOX,220,385,220,24,wnd,(HMENU)(INT_PTR)IDC_IDE_ENABLED,g_instance,NULL);
        SendMessageA(s->ide_enabled,BM_SETCHECK,s->cfg.ide_enabled?BST_CHECKED:BST_UNCHECKED,0);
        s->fdc_enabled=CreateWindowExA(0,"BUTTON","Enable FDC controller",WS_CHILD|WS_VISIBLE|WS_TABSTOP|BS_AUTOCHECKBOX,450,385,220,24,wnd,(HMENU)(INT_PTR)IDC_FDC_ENABLED,g_instance,NULL);
        SendMessageA(s->fdc_enabled,BM_SETCHECK,s->cfg.fdc_enabled?BST_CHECKED:BST_UNCHECKED,0);
        {
            const char *labels[4]={"IDE0 Master","IDE0 Slave","IDE1 Master","IDE1 Slave"};
            HWND *edits[4]={&s->i0m,&s->i0s,&s->i1m,&s->i1s};
            HWND *browses[4]={&s->i0m_browse,&s->i0s_browse,&s->i1m_browse,&s->i1s_browse};
            HWND *lab[4]={&s->i0m_label,&s->i0s_label,&s->i1m_label,&s->i1s_label};
            char *paths[4]={s->cfg.ide0_master,s->cfg.ide0_slave,s->cfg.ide1_master,s->cfg.ide1_slave};
            int i,j;
            for(i=0;i<4;i++){
                int y=145+i*35, kind=0;
                *lab[i]=add_label(wnd,labels[i],220,y,88);
                s->types[i]=CreateWindowExA(0,"COMBOBOX","",WS_CHILD|WS_VISIBLE|WS_TABSTOP|CBS_DROPDOWNLIST,
                    309,y,83,120,wnd,(HMENU)(INT_PTR)(IDC_STORAGE_TYPE0+i),g_instance,NULL);
                SendMessageA(s->types[i],CB_ADDSTRING,0,(LPARAM)"Disk");
                SendMessageA(s->types[i],CB_ADDSTRING,0,(LPARAM)"CD-ROM");
                for(j=0;j<(int)s->cfg.storage_count;j++){
                    vm_storage_device_t *d=&s->cfg.storage[j];
                    if(!strcmp(d->bus,"ide") && d->controller==(unsigned)(i/2) &&
                       !strcmp(d->unit,(i%2)?"slave":"master")){
                        kind=!strcmp(d->type,"cdrom")?1:0;
                        snprintf(paths[i],VM_MACHINE_PATH_MAX,"%s",d->image);break;
                    }
                }
                SendMessageA(s->types[i],CB_SETCURSEL,kind,0);
                *edits[i]=add_edit(wnd,paths[i],IDC_I0M+i*2,397,y,211);
                *browses[i]=add_button(wnd,"Browse",IDC_I0M_BROWSE+i*2,612,y,77);
            }
        }
        s->floppy_labels[0]=add_label(wnd,"FD0 (A:)",220,292,88);
        s->floppy_labels[1]=add_label(wnd,"FD1 (B:)",220,324,88);
        {
            int i,j;
            for(i=0;i<2;i++){
                char path[VM_MACHINE_PATH_MAX]="";
                for(j=0;j<(int)s->cfg.storage_count;j++){
                    vm_storage_device_t *d=&s->cfg.storage[j];
                    if(!strcmp(d->bus,"floppy") && (!strcmp(d->unit,i?"1":"0") ||
                        !strcmp(d->unit,i?"b":"a"))){snprintf(path,sizeof(path),"%s",d->image);break;}
                }
                s->floppy[i]=add_edit(wnd,path,IDC_FD0+i,309,289+i*32,299);
                s->floppy_browse[i]=add_button(wnd,"Browse",IDC_FD0_BROWSE+i,612,289+i*32,77);
            }
        }
        s->add_storage=add_label(wnd,"Choose Disk or CD-ROM per IDE slot. Empty path = no device.",220,368,475);
        s->network_title=add_label(wnd,"Network adapter 0",230,117,290);
        s->network_enabled=CreateWindowExA(0,"BUTTON","Enable network adapter",WS_CHILD|WS_VISIBLE|WS_TABSTOP|BS_AUTOCHECKBOX,485,115,210,24,wnd,(HMENU)(INT_PTR)IDC_NETWORK_ENABLED,g_instance,NULL);
        SendMessageA(s->network_enabled,BM_SETCHECK,(!s->cfg.nic_count || s->cfg.nics[0].connected)?BST_CHECKED:BST_UNCHECKED,0);
        s->nic0_label=add_label(wnd,"Network identity and transport",230,145,290);
        s->network_name_label=add_label(wnd,"Network:",230,176,80);
        s->network_name=add_edit(wnd,s->cfg.nic_count?s->cfg.nics[0].network:"",IDC_NETWORK_NAME,320,173,210);
        s->network_vni_label=add_label(wnd,"VNI:",540,176,40);
        snprintf(vni,sizeof(vni),"%u",s->cfg.nic_count?s->cfg.nics[0].vni:0u);
        s->network_vni=add_edit(wnd,vni,IDC_NETWORK_VNI,578,173,105);
        s->switch_host_label=add_label(wnd,"Remote:",230,215,85);
        s->switch_host=add_edit(wnd,s->cfg.switch_host,IDC_SWITCH_HOST,320,212,210);
        snprintf(port,sizeof(port),"%u",s->cfg.switch_port?s->cfg.switch_port:9999u);
        s->switch_port_label=add_label(wnd,"Port:",540,215,40);
        s->switch_port=add_edit(wnd,port,IDC_SWITCH_PORT,578,212,105);
        s->mac_label=add_label(wnd,"MAC:",230,254,85);
        s->mac=add_edit(wnd,s->cfg.mac,IDC_MAC,320,251,210);
        s->network_note=add_label(wnd,"Name is descriptive; VNI separates logical networks (1-16777215).",230,294,465);
        s->add_nic=add_label(wnd,"VNI 0 retains legacy unsegmented network behavior.",230,326,455);

        s->video_label=add_label(wnd,"Video controller:",230,145,120);
        s->video_type=CreateWindowExA(0,"COMBOBOX","",WS_CHILD|WS_VISIBLE|WS_TABSTOP|CBS_DROPDOWNLIST,350,142,280,140,wnd,(HMENU)(INT_PTR)IDC_VIDEO_TYPE,g_instance,NULL);
        {const char *choices[]={"None","PL111","VirtIO-GPU","Motorola MC6845","Framebuffer"};int k,selected=0;for(k=0;k<5;k++){SendMessageA(s->video_type,CB_ADDSTRING,0,(LPARAM)choices[k]);if(s->cfg.video_controller[0]&&!_stricmp(s->cfg.video_controller,choices[k]))selected=k;}SendMessageA(s->video_type,CB_SETCURSEL,selected,0);}
        s->engine_label=add_label(wnd,"Emulator:",230,145,110);
        s->engine=CreateWindowExA(0,"COMBOBOX","",WS_CHILD|WS_VISIBLE|WS_TABSTOP|CBS_DROPDOWNLIST,350,142,220,100,wnd,(HMENU)2110,g_instance,NULL);
        SendMessageA(s->engine,CB_ADDSTRING,0,(LPARAM)"Smelter");SendMessageA(s->engine,CB_ADDSTRING,0,(LPARAM)"QEMU");SendMessageA(s->engine,CB_ADDSTRING,0,(LPARAM)"None");SendMessageA(s->engine,CB_SETCURSEL,!strcmp(s->cfg.emulator,"none")?2:!strcmp(s->cfg.emulator,"qemu"),0);
        s->snapshot=CreateWindowExA(0,"BUTTON","Snapshot mode (temporary writes)",WS_CHILD|WS_VISIBLE|WS_TABSTOP|BS_AUTOCHECKBOX,230,190,350,24,wnd,NULL,g_instance,NULL);
        s->no_reboot=CreateWindowExA(0,"BUTTON","Prevent automatic reboot",WS_CHILD|WS_VISIBLE|WS_TABSTOP|BS_AUTOCHECKBOX,230,225,350,24,wnd,NULL,g_instance,NULL);
        s->no_shutdown=CreateWindowExA(0,"BUTTON","Prevent automatic shutdown",WS_CHILD|WS_VISIBLE|WS_TABSTOP|BS_AUTOCHECKBOX,230,260,350,24,wnd,NULL,g_instance,NULL);
        s->xcp=add_label(wnd,"XCP-ng (future)",230,300,180); EnableWindow(s->xcp,FALSE);
        s->esxi=add_label(wnd,"VMware ESXi (future)",420,300,200); EnableWindow(s->esxi,FALSE);
        s->tcg=CreateWindowExA(0,"BUTTON","Enable dynamic translation (TCG)",WS_CHILD|WS_VISIBLE|BS_AUTOCHECKBOX,230,335,350,24,wnd,NULL,g_instance,NULL); EnableWindow(s->tcg,FALSE);
        SendMessageA(s->snapshot,BM_SETCHECK,s->cfg.snapshot?BST_CHECKED:BST_UNCHECKED,0);SendMessageA(s->no_reboot,BM_SETCHECK,s->cfg.no_reboot?BST_CHECKED:BST_UNCHECKED,0);SendMessageA(s->no_shutdown,BM_SETCHECK,s->cfg.no_shutdown?BST_CHECKED:BST_UNCHECKED,0);
        add_button(wnd,"Cancel",IDC_CANCEL,535,455,80); add_button(wnd,"Save",IDC_SAVE,625,455,80);
        s->host_label=add_label(wnd,"Host mode:",230,365,100);
        s->host_mode=CreateWindowExA(0,"COMBOBOX","",WS_CHILD|WS_VISIBLE|WS_TABSTOP|CBS_DROPDOWNLIST,335,362,140,100,wnd,NULL,g_instance,NULL);
        SendMessageA(s->host_mode,CB_ADDSTRING,0,(LPARAM)"Local"); SendMessageA(s->host_mode,CB_ADDSTRING,0,(LPARAM)"Remote"); SendMessageA(s->host_mode,CB_SETCURSEL,!strcmp(s->cfg.host_mode,"remote"),0);
        s->host_address_label=add_label(wnd,"Host / IP:",230,397,100); s->host_address=add_edit(wnd,s->cfg.host_address,2150,335,394,340);
        s->vnc_enable=CreateWindowExA(0,"BUTTON","Enable VNC",WS_CHILD|WS_VISIBLE|WS_TABSTOP|BS_AUTOCHECKBOX,230,135,220,24,wnd,NULL,g_instance,NULL);
        SendMessageA(s->vnc_enable,BM_SETCHECK,s->cfg.vnc_enabled?BST_CHECKED:BST_UNCHECKED,0);
        s->vnc_bind_label=add_label(wnd,"Bind address:",230,175,100); s->vnc_bind=add_edit(wnd,s->cfg.vnc_bind,2151,335,172,300);
        snprintf(port,sizeof(port),"%u",s->cfg.vnc_port); s->vnc_port_label=add_label(wnd,"TCP port:",230,210,100); s->vnc_port=add_edit(wnd,port,2152,335,207,100);
        s->management_enable=CreateWindowExA(0,"BUTTON","Enable management API",WS_CHILD|WS_VISIBLE|WS_TABSTOP|BS_AUTOCHECKBOX,230,135,250,24,wnd,NULL,g_instance,NULL);
        SendMessageA(s->management_enable,BM_SETCHECK,s->cfg.management_enabled?BST_CHECKED:BST_UNCHECKED,0);
        s->management_bind_label=add_label(wnd,"Bind address:",230,175,100); s->management_bind=add_edit(wnd,s->cfg.management_bind,2153,335,172,300);
        snprintf(port,sizeof(port),"%u",s->cfg.management_port); s->management_port_label=add_label(wnd,"Command port:",230,210,100); s->management_port=add_edit(wnd,port,2154,335,207,100);
        editor_show_page(s,0); return 0;
    }
    case WM_COMMAND:
        if(!s) break;
        if(LOWORD(wp)==IDC_HW_LIST && HIWORD(wp)==LBN_SELCHANGE){ int p=(int)SendMessageA(s->hw_list,LB_GETCURSEL,0,0); if(p>=0) editor_show_page(s,p); return 0; }
        switch(LOWORD(wp)){
        case IDC_BIOS_BROWSE: browse_file(wnd,s->bios,"BIOS files\0*.bin;*.rom\0All files\0*.*\0\0"); return 0;
        case IDC_I0M_BROWSE: case IDC_I0S_BROWSE: case IDC_I1M_BROWSE: case IDC_I1S_BROWSE: {
            int i=(LOWORD(wp)-IDC_I0M_BROWSE)/2;
            HWND edits[]={s->i0m,s->i0s,s->i1m,s->i1s};
            const char *filter=(SendMessageA(s->types[i],CB_GETCURSEL,0,0)==1)
                ?"ISO images\0*.iso\0All files\0*.*\0\0"
                :"Disk images\0*.img;*.vdi;*.vhd;*.vmdk;*.bin;*.hdd\0All files\0*.*\0\0";
            browse_file(wnd,edits[i],filter); return 0;
        }
        case IDC_FD0_BROWSE: case IDC_FD1_BROWSE:
            browse_file(wnd,s->floppy[LOWORD(wp)-IDC_FD0_BROWSE],
                        "Floppy images\0*.img;*.ima;*.vfd;*.flp\0All files\0*.*\0\0");return 0;
        case IDC_ADD_NIC: message(wnd,"The collection model is active. Adding a second virtual NIC is enabled in the next network phase.",MB_OK|MB_ICONINFORMATION); return 0;
        case IDC_CANCEL: DestroyWindow(wnd); return 0;
        case IDC_SAVE:{
            char mem[32],cpu[16],port[16],vni_text[24],*end; unsigned long mb,cpus,net_port,network_vni;
            GetWindowTextA(s->name,s->cfg.name,sizeof(s->cfg.name)); GetWindowTextA(s->memory,mem,sizeof(mem)); GetWindowTextA(s->cpu_count,cpu,sizeof(cpu));
            GetWindowTextA(s->arch,s->cfg.architecture,sizeof(s->cfg.architecture)); GetWindowTextA(s->icon,s->cfg.icon,sizeof(s->cfg.icon)); GetWindowTextA(s->bios,s->cfg.bios,sizeof(s->cfg.bios));
            GetWindowTextA(s->i0m,s->cfg.ide0_master,sizeof(s->cfg.ide0_master)); GetWindowTextA(s->i0s,s->cfg.ide0_slave,sizeof(s->cfg.ide0_slave)); GetWindowTextA(s->i1m,s->cfg.ide1_master,sizeof(s->cfg.ide1_master)); GetWindowTextA(s->i1s,s->cfg.ide1_slave,sizeof(s->cfg.ide1_slave));
            GetWindowTextA(s->switch_host,s->cfg.switch_host,sizeof(s->cfg.switch_host)); GetWindowTextA(s->switch_port,port,sizeof(port)); GetWindowTextA(s->mac,s->cfg.mac,sizeof(s->cfg.mac));
            snprintf(s->cfg.emulator,sizeof(s->cfg.emulator),"%s",SendMessageA(s->engine,CB_GETCURSEL,0,0)==2?"none":SendMessageA(s->engine,CB_GETCURSEL,0,0)==1?"qemu":"native");
            s->cfg.snapshot=SendMessageA(s->snapshot,BM_GETCHECK,0,0)==BST_CHECKED;
            s->cfg.no_reboot=SendMessageA(s->no_reboot,BM_GETCHECK,0,0)==BST_CHECKED;
            s->cfg.no_shutdown=SendMessageA(s->no_shutdown,BM_GETCHECK,0,0)==BST_CHECKED;
            if(!s->cfg.name[0]){message(wnd,"Machine name is required.",MB_OK|MB_ICONWARNING);return 0;}
            if(!strcmp(s->cfg.emulator,"none")){
                char vp[32]; unsigned long v;
                GetWindowTextA(s->vnc_port,vp,sizeof(vp)); v=strtoul(vp,&end,10);
                if(!vp[0]||*end||v<1||v>65535){message(wnd,"VNC port must be 1-65535.",MB_OK|MB_ICONERROR);return 0;}
                s->cfg.vnc_port=(unsigned)v;
                s->cfg.vnc_enabled=SendMessageA(s->vnc_enable,BM_GETCHECK,0,0)==BST_CHECKED;
                snprintf(s->cfg.host_mode,sizeof(s->cfg.host_mode),"%s",SendMessageA(s->host_mode,CB_GETCURSEL,0,0)==1?"remote":"local");
                GetWindowTextA(s->host_address,s->cfg.host_address,sizeof(s->cfg.host_address));
                if(!strcmp(s->cfg.host_mode,"remote")&&!s->cfg.host_address[0]){message(wnd,"Remote host address is required.",MB_OK|MB_ICONERROR);return 0;}
                s->accepted=1; DestroyWindow(wnd); return 0;
            }
            mb=strtoul(mem,&end,10); if(end==mem||*end||mb<1||mb>65536ul){message(wnd,"Memory must be between 1 and 65536 MB.",MB_OK|MB_ICONWARNING);return 0;} s->cfg.memory_mb=(unsigned)mb;
            cpus=strtoul(cpu,&end,10); if(end==cpu||*end||cpus<1||cpus>256ul){message(wnd,"CPU count must be between 1 and 256.",MB_OK|MB_ICONWARNING);return 0;} if(_stricmp(s->cfg.architecture,"t32")==0 && cpus!=1){message(wnd,"T32 currently supports exactly one CPU.",MB_OK|MB_ICONWARNING);return 0;} s->cfg.cpu_count=(unsigned)cpus;
            net_port=strtoul(port,&end,10); if(end==port||*end||net_port<1||net_port>65535ul){message(wnd,"Switch port must be between 1 and 65535.",MB_OK|MB_ICONWARNING);return 0;} s->cfg.switch_port=(unsigned)net_port;
            if (!s->cfg.bios[0]) {
                snprintf(s->cfg.bios, sizeof(s->cfg.bios), "default");
            }
            {
                HWND edits[]={s->i0m,s->i0s,s->i1m,s->i1s};
                int i;
                s->cfg.storage_count=0;
                memset(s->cfg.storage,0,sizeof(s->cfg.storage));
                for(i=0;i<4;i++){
                    vm_storage_device_t *d;
                    char path[VM_MACHINE_PATH_MAX];
                    GetWindowTextA(edits[i],path,sizeof(path));
                    if(!path[0])continue;
                    d=&s->cfg.storage[s->cfg.storage_count++];
                    snprintf(d->type,sizeof(d->type),"%s",
                             SendMessageA(s->types[i],CB_GETCURSEL,0,0)==1?"cdrom":"disk");
                    snprintf(d->bus,sizeof(d->bus),"ide");
                    d->controller=(unsigned)i/2;
                    snprintf(d->unit,sizeof(d->unit),"%s",i%2?"slave":"master");
                    snprintf(d->image,sizeof(d->image),"%s",path);
                }
                for(i=0;i<2;i++){
                    vm_storage_device_t *d;
                    char path[VM_MACHINE_PATH_MAX];
                    GetWindowTextA(s->floppy[i],path,sizeof(path));
                    if(!path[0])continue;
                    d=&s->cfg.storage[s->cfg.storage_count++];
                    snprintf(d->type,sizeof(d->type),"floppy");
                    snprintf(d->bus,sizeof(d->bus),"floppy");
                    d->controller=0;
                    snprintf(d->unit,sizeof(d->unit),"%d",i);
                    snprintf(d->image,sizeof(d->image),"%s",path);
                }
            }
            GetWindowTextA(s->network_vni,vni_text,sizeof(vni_text));
            network_vni=strtoul(vni_text,&end,10);
            if(end==vni_text||*end||network_vni>16777215ul){
                message(wnd,"VNI must be between 0 and 16777215.",MB_OK|MB_ICONWARNING);return 0;
            }
            s->cfg.ide_enabled=(SendMessageA(s->ide_enabled,BM_GETCHECK,0,0)==BST_CHECKED);
            s->cfg.fdc_enabled=(SendMessageA(s->fdc_enabled,BM_GETCHECK,0,0)==BST_CHECKED);
            {char vp[32], *end; unsigned long v;
             GetWindowTextA(s->vnc_port,vp,sizeof(vp)); v=strtoul(vp,&end,10);
             if(!vp[0]||*end||v<1||v>65535){message(wnd,"VNC port must be 1-65535.",MB_OK|MB_ICONERROR);return 0;}
             s->cfg.vnc_port=(unsigned)v; s->cfg.vnc_enabled=SendMessageA(s->vnc_enable,BM_GETCHECK,0,0)==BST_CHECKED;
             GetWindowTextA(s->vnc_bind,s->cfg.vnc_bind,sizeof(s->cfg.vnc_bind));
             if(s->cfg.vnc_enabled&&strcmp(s->cfg.vnc_bind,"127.0.0.1")&&strcmp(s->cfg.vnc_bind,"::1")&&MessageBoxA(wnd,"Non-loopback VNC may expose an unauthenticated console. Continue?",APP_NAME,MB_YESNO|MB_ICONWARNING)!=IDYES)return 0;
             snprintf(s->cfg.host_mode,sizeof(s->cfg.host_mode),"%s",SendMessageA(s->host_mode,CB_GETCURSEL,0,0)==1?"remote":"local");
             GetWindowTextA(s->host_address,s->cfg.host_address,sizeof(s->cfg.host_address));
             if(!strcmp(s->cfg.host_mode,"remote")&&!s->cfg.host_address[0]){message(wnd,"Remote host address is required.",MB_OK|MB_ICONERROR);return 0;}}
             {int k=(int)SendMessageA(s->video_type,CB_GETCURSEL,0,0);if(k<=0)s->cfg.video_controller[0]=0;else if(k==4)snprintf(s->cfg.video_controller,sizeof(s->cfg.video_controller),"framebuffer");else GetWindowTextA(s->video_type,s->cfg.video_controller,sizeof(s->cfg.video_controller));}
            {char mp[32], *end; unsigned long v;
             GetWindowTextA(s->management_port,mp,sizeof(mp)); v=strtoul(mp,&end,10);
             if(!mp[0]||*end||v<1||v>65535){message(wnd,"Management port must be 1-65535.",MB_OK|MB_ICONERROR);return 0;}
             s->cfg.management_port=(unsigned)v;
             s->cfg.management_enabled=SendMessageA(s->management_enable,BM_GETCHECK,0,0)==BST_CHECKED;
             GetWindowTextA(s->management_bind,s->cfg.management_bind,sizeof(s->cfg.management_bind));
             if(s->cfg.management_enabled&&strcmp(s->cfg.management_bind,"127.0.0.1")){message(wnd,"Management currently supports 127.0.0.1 only.",MB_OK|MB_ICONERROR);return 0;}
             if(s->cfg.management_enabled&&s->cfg.vnc_enabled&&s->cfg.management_port==s->cfg.vnc_port){message(wnd,"Management and VNC ports must differ.",MB_OK|MB_ICONERROR);return 0;}}
            vm_machine_config_sync_devices(&s->cfg);
            if(s->cfg.nic_count==0)s->cfg.nic_count=1;
            snprintf(s->cfg.nics[0].model,sizeof(s->cfg.nics[0].model),"t3n1");
            snprintf(s->cfg.nics[0].transport,sizeof(s->cfg.nics[0].transport),"switchyard");
            snprintf(s->cfg.nics[0].mac,sizeof(s->cfg.nics[0].mac),"%s",s->cfg.mac);
            snprintf(s->cfg.nics[0].remote,sizeof(s->cfg.nics[0].remote),"%s",s->cfg.switch_host);
            s->cfg.nics[0].dstport=s->cfg.switch_port;
            s->cfg.nics[0].vni=(unsigned)network_vni;
            GetWindowTextA(s->network_name,s->cfg.nics[0].network,sizeof(s->cfg.nics[0].network));
            s->cfg.nics[0].connected=(SendMessageA(s->network_enabled,BM_GETCHECK,0,0)==BST_CHECKED);
            s->accepted = 1;
            DestroyWindow(wnd);
            return 0;
        }
        } break;
    case WM_DRAWITEM:{ DRAWITEMSTRUCT *di=(DRAWITEMSTRUCT *)lp;
        if(di->CtlID==IDC_MACHINE_ICON && di->itemID!=(UINT)-1 && di->itemID<ICON_NAME_COUNT){ RECT rc=di->rcItem; COLORREF bg=(di->itemState&ODS_SELECTED)?GetSysColor(COLOR_HIGHLIGHT):GetSysColor(COLOR_WINDOW); COLORREF fg=(di->itemState&ODS_SELECTED)?GetSysColor(COLOR_HIGHLIGHTTEXT):GetSysColor(COLOR_WINDOWTEXT); HBRUSH br=CreateSolidBrush(bg); FillRect(di->hDC,&rc,br);DeleteObject(br); draw_machine_icon(di->hDC,rc.left+3,rc.top+2,20,g_icon_names[di->itemID]); SetBkMode(di->hDC,TRANSPARENT);SetTextColor(di->hDC,fg);{RECT tr={rc.left+29,rc.top,rc.right-2,rc.bottom};DrawTextA(di->hDC,g_icon_names[di->itemID],-1,&tr,DT_LEFT|DT_VCENTER|DT_SINGLELINE);} return TRUE; }
        if(di->CtlID==IDC_HW_LIST && di->itemID!=(UINT)-1 && di->itemID<HW_COUNT){ RECT rc=di->rcItem; COLORREF bg=(di->itemState&ODS_SELECTED)?GetSysColor(COLOR_HIGHLIGHT):GetSysColor(COLOR_WINDOW); COLORREF fg=(di->itemState&ODS_SELECTED)?GetSysColor(COLOR_HIGHLIGHTTEXT):GetSysColor(COLOR_WINDOWTEXT); HBRUSH br=CreateSolidBrush(bg);FillRect(di->hDC,&rc,br);DeleteObject(br);draw_hw_icon(di->hDC,rc.left+8,rc.top+7,26,(hw_icon_kind_t)(di->itemID==0?HW_EMULATOR:di->itemID>=6?HW_CONSOLE:di->itemID==5?HW_VIDEO:di->itemID-1));SetBkMode(di->hDC,TRANSPARENT);SetTextColor(di->hDC,fg);{RECT tr={rc.left+45,rc.top,rc.right-4,rc.bottom};DrawTextA(di->hDC,g_hw_names[di->itemID],-1,&tr,DT_LEFT|DT_VCENTER|DT_SINGLELINE);}if(di->itemState&ODS_FOCUS)DrawFocusRect(di->hDC,&rc);return TRUE; }
        break; }
    case WM_MEASUREITEM:{ MEASUREITEMSTRUCT *mi=(MEASUREITEMSTRUCT *)lp; if(mi->CtlID==IDC_MACHINE_ICON){mi->itemHeight=24;return TRUE;} if(mi->CtlID==IDC_HW_LIST){mi->itemHeight=42;return TRUE;} break; }
    case WM_CTLCOLORSTATIC: {
        HWND ctl = (HWND)lp;
        HDC dc = (HDC)wp;
        RECT rc;
        if (s && ctl && GetWindowRect(ctl, &rc)) {
            MapWindowPoints(NULL, wnd, (POINT *)&rc, 2);
            if (ctl == s->page_box || (rc.left >= 205 && rc.top >= 100 && rc.bottom <= 430)) {
                SetBkColor(dc, UI_CONTENT_COLOR);
                return (LRESULT)g_content_brush;
            }
        }
        SetBkColor(dc, UI_SURFACE_COLOR);
        return (LRESULT)g_main_brush;
    }
    case WM_CLOSE: DestroyWindow(wnd); return 0;
    }
    return DefWindowProcA(wnd,msg,wp,lp);
}

static int edit_machine(HWND owner, vm_machine_config_t *cfg, int editing_index)
{
    static int registered;
    WNDCLASSA wc;
    editor_state_t state;
    HWND wnd;
    MSG msg;
    RECT r;
    memset(&state, 0, sizeof(state));
    state.cfg = *cfg;
    state.editing_index = editing_index;
    if (!registered) {
        memset(&wc, 0, sizeof(wc));
        wc.lpfnWndProc = editor_proc;
        wc.hInstance = g_instance;
        wc.hCursor = LoadCursor(NULL, IDC_ARROW);
        wc.hbrBackground = g_main_brush;
        wc.lpszClassName = "VMManagerEditor";
        if (!RegisterClassA(&wc) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) return 0;
        registered = 1;
    }
    GetWindowRect(owner, &r);
    wnd = CreateWindowExA(WS_EX_DLGMODALFRAME, "VMManagerEditor",
                          editing_index >= 0 ? "Machine Settings" : "New Machine",
                          WS_CAPTION | WS_SYSMENU,
                          r.left + 40, r.top + 40, 745, 540,
                          owner, NULL, g_instance, &state);
    if (!wnd) return 0;
    center_window_on_monitor(wnd);
    EnableWindow(owner, FALSE);
    ShowWindow(wnd, SW_SHOW);
    while (IsWindow(wnd) && GetMessageA(&msg, NULL, 0, 0) > 0) {
        if (!IsDialogMessageA(wnd, &msg)) { TranslateMessage(&msg); DispatchMessageA(&msg); }
    }
    EnableWindow(owner, TRUE);
    SetForegroundWindow(owner);
    if (state.accepted) *cfg = state.cfg;
    return state.accepted;
}

static void new_machine(void)
{
    vm_machine_config_t cfg;
    char slug[160], filename[192], path[VM_MACHINE_PATH_MAX], err[256];
    unsigned suffix = 1;
    vm_machine_config_defaults(&cfg);
    if (!edit_machine(g_main, &cfg, -1)) return;
    slugify(cfg.name, slug, sizeof(slug));
    if (snprintf(filename, sizeof(filename), "%s.ini", slug) >= (int)sizeof(filename) ||
        !path_join(path, sizeof(path), g_machine_dir, filename)) {
        message(g_main, "Machine definition path is too long.", MB_OK | MB_ICONERROR);
        return;
    }
    while (GetFileAttributesA(path) != INVALID_FILE_ATTRIBUTES) {
        if (snprintf(filename, sizeof(filename), "%s-%u.ini", slug, ++suffix) >= (int)sizeof(filename) ||
            !path_join(path, sizeof(path), g_machine_dir, filename)) {
            message(g_main, "Machine definition path is too long.", MB_OK | MB_ICONERROR);
            return;
        }
    }
    if (!vm_machine_config_save(path, &cfg, err, sizeof(err))) { message(g_main, err, MB_OK | MB_ICONERROR); return; }
    refresh_list();
}

static void settings_machine(void)
{
    int i = selected_index();
    vm_machine_config_t cfg;
    char err[256];
    if (i < 0) return;
    cfg = g_items[i].cfg;
    if (!edit_machine(g_main, &cfg, i)) return;
    if (!vm_machine_config_save(g_items[i].path, &cfg, err, sizeof(err))) { message(g_main, err, MB_OK | MB_ICONERROR); return; }
    refresh_list();
}

static void delete_machine(void)
{
    int i = selected_index();
    char prompt[256];
    if (i < 0) return;
    snprintf(prompt, sizeof(prompt), "Delete machine definition \"%s\"?\n\nThe attached disk files will not be deleted.", g_items[i].cfg.name);
    if (MessageBoxA(g_main, prompt, APP_NAME, MB_YESNO | MB_ICONWARNING) != IDYES) return;
    if (!DeleteFileA(g_items[i].path)) { message(g_main, "Could not delete the machine definition.", MB_OK | MB_ICONERROR); return; }
    refresh_list();
}

static void start_machine(void)
{
    int i = selected_index();
    STARTUPINFOA si;
    PROCESS_INFORMATION pi;
    char command[VM_MACHINE_PATH_MAX * 12];
    char error_text[512];

    if (i < 0) return;
    if(strcmp(g_items[i].cfg.emulator,"native")&&strcmp(g_items[i].cfg.emulator,"qemu")){message(g_main,"This engine cannot start a VM. Use View for console-only definitions.",MB_OK|MB_ICONINFORMATION);return;}
    if(!strcmp(g_items[i].cfg.host_mode,"remote")){message(g_main,"Remote start is not implemented.",MB_OK|MB_ICONINFORMATION);return;}
    memset(&si, 0, sizeof(si));
    memset(&pi, 0, sizeof(pi));
    si.cb = sizeof(si);
    if (!strcmp(g_items[i].cfg.emulator,"qemu")) {
        const vm_machine_config_t *c=&g_items[i].cfg;
        unsigned j;
        size_t n;
        const char *exe=!strcmp(c->architecture,"x86-64")?"qemu-system-x86_64":!strcmp(c->architecture,"x86")?"qemu-system-i386":NULL;
        if(!exe){message(g_main,"QEMU currently supports x86 and x86-64 only.",MB_OK|MB_ICONERROR);return;}
        snprintf(command,sizeof(command),"%s -machine pc -m %uM -smp %u -nic none%s%s%s",exe,c->memory_mb,c->cpu_count,c->snapshot?" -snapshot":"",c->no_reboot?" -no-reboot":"",c->no_shutdown?" -no-shutdown":"");
        for(j=0;j<c->storage_count;j++){
            const vm_storage_device_t *d=&c->storage[j];
            const char *ext=strrchr(d->image,'.'),*fmt="raw";
            int k;
            if(!d->image[0])continue;
            if(strcmp(d->bus,"ide")||!c->ide_enabled){if(!strcmp(d->bus,"floppy")&&c->fdc_enabled){message(g_main,"QEMU floppy support is not yet implemented.",MB_OK|MB_ICONERROR);return;}continue;}
            if(strpbrk(d->image,"\",\r\n")){message(g_main,"Unsupported character in disk path.",MB_OK|MB_ICONERROR);return;}
            if(ext&&!_stricmp(ext,".vhd"))fmt="vpc";
            else if(ext&&!_stricmp(ext,".vdi"))fmt="vdi";
            else if(ext&&!_stricmp(ext,".vmdk"))fmt="vmdk";
            else if(ext&&!_stricmp(ext,".qcow2"))fmt="qcow2";
            else if(!ext||(_stricmp(ext,".img")&&_stricmp(ext,".raw")&&_stricmp(ext,".iso")&&_stricmp(ext,".bin")&&_stricmp(ext,".hdd"))){message(g_main,"Unknown QEMU disk format.",MB_OK|MB_ICONERROR);return;}
            n=strlen(command);
            k=snprintf(command+n,sizeof(command)-n," -drive \"file=%s,format=%s,if=ide,index=%u,media=%s\"",d->image,fmt,d->controller*2u+(!strcmp(d->unit,"slave")),!strcmp(d->type,"cdrom")?"cdrom":"disk");
            if(k<0||(size_t)k>=sizeof(command)-n){message(g_main,"QEMU command too long.",MB_OK|MB_ICONERROR);return;}
        }
    }
    else if (_stricmp(g_items[i].cfg.architecture, "arm7") == 0)
        snprintf(command, sizeof(command), "arm7-runx --machine \"%s\" --run", g_items[i].path);
    else if (_stricmp(g_items[i].cfg.architecture, "t32") == 0)
        snprintf(command, sizeof(command), "%s --machine \"%s\" --run", g_items[i].cfg.vnc_enabled ? "t32-run.exe" : "t32-runx", g_items[i].path);
    else if (_stricmp(g_items[i].cfg.architecture, "x86") == 0)
        snprintf(command, sizeof(command), "x86-runx --machine \"%s\" --run", g_items[i].path);
    else if (_stricmp(g_items[i].cfg.architecture, "aarch64") == 0)
        snprintf(command, sizeof(command), "aarch64-runx --machine \"%s\" --run", g_items[i].path);
    else {
        message(g_main, "Unsupported machine architecture.", MB_OK | MB_ICONERROR);
        return;
    }

    if (!CreateProcessA(NULL, command, NULL, NULL, FALSE,
                        (!strcmp(g_items[i].cfg.emulator,"qemu") ||
                         (!_stricmp(g_items[i].cfg.architecture,"t32") && g_items[i].cfg.vnc_enabled)) ? CREATE_NO_WINDOW : 0,
                        NULL, NULL, &si, &pi)) {
        snprintf(error_text, sizeof(error_text),
                 "Could not start the architecture runner.\n\nWindows error: %lu\n\n"
                 "Make sure the selected architecture runner is installed on PATH.",
                 (unsigned long)GetLastError());
        message(g_main, error_text, MB_OK | MB_ICONERROR);
        return;
    }
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
}

static void view_machine(void)
{
    int i=selected_index(); const vm_machine_config_t *c; const char *host;
    char exe[1024], cmd[1600], ini[1024], profile[768]; DWORD n;
    STARTUPINFOA si={0}; PROCESS_INFORMATION pi={0};
    if(i<0)return;
    c=&g_items[i].cfg;
    if(!c->vnc_enabled||c->vnc_port<1||c->vnc_port>65535){message(g_main,"Enable VNC and configure a valid port in Settings.",MB_OK|MB_ICONINFORMATION);return;}
    host=!strcmp(c->host_mode,"remote")?c->host_address:"127.0.0.1";
    if(!*host||strspn(host,"abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789.-")!=strlen(host)){message(g_main,"Enter a valid hostname or IPv4 address.",MB_OK|MB_ICONERROR);return;}
    n=GetEnvironmentVariableA("USERPROFILE",profile,sizeof(profile));
    exe[0]=0;
    if(n&&n<sizeof(profile)){
        snprintf(ini,sizeof(ini),"%s\\.vmmanager\\settings.ini",profile);
        GetPrivateProfileStringA("console","executable","",exe,sizeof(exe),ini);
    }
    if(!exe[0]){
        snprintf(exe,sizeof(exe),"C:\\Program Files\\TightVNC\\tvnviewer.exe");
        if(GetFileAttributesA(exe)==INVALID_FILE_ATTRIBUTES)snprintf(exe,sizeof(exe),"C:\\Program Files (x86)\\TightVNC\\tvnviewer.exe");
    }
    if(GetFileAttributesA(exe)==INVALID_FILE_ATTRIBUTES){message(g_main,"TightVNC Viewer not found. Set [console] executable in .vmmanager/settings.ini.",MB_OK|MB_ICONERROR);return;}
    snprintf(cmd,sizeof(cmd),"\"%s\" %s::%u",exe,host,c->vnc_port);
    si.cb=sizeof(si);
    if(!CreateProcessA(exe,cmd,NULL,NULL,FALSE,0,NULL,NULL,&si,&pi)){message(g_main,"Could not launch the VNC viewer.",MB_OK|MB_ICONERROR);return;}
    CloseHandle(pi.hThread); CloseHandle(pi.hProcess);
}
static UINT drag_list_message;
static int drag_source=-1, drag_slot=-1;
static int drag_target(POINT pt)
{
    RECT r, item; int i, top, count;
    ScreenToClient(g_list,&pt); GetClientRect(g_list,&r);
    if(!PtInRect(&r,pt))return -1;
    count=(int)SendMessageA(g_list,LB_GETCOUNT,0,0);
    top=(int)SendMessageA(g_list,LB_GETTOPINDEX,0,0);
    for(i=top;i<count;i++){
        if(SendMessageA(g_list,LB_GETITEMRECT,i,(LPARAM)&item)==LB_ERR)break;
        if(pt.y<(item.top+item.bottom)/2)return i;
        if(pt.y<item.bottom)return i+1;
    }
    return count;
}
static void drag_mark(HWND parent,int slot)
{
    DrawInsert(parent,g_list,slot>=0&&slot<(int)g_item_count?slot:-1);
    drag_slot=slot;
    InvalidateRect(g_list,NULL,FALSE);
}
static LRESULT handle_drag(HWND parent,DRAGLISTINFO *info)
{
    int slot,to,from;
    switch(info->uNotification){
    case DL_BEGINDRAG:
        from=LBItemFromPt(g_list,info->ptCursor,FALSE);
        if(from<0||from>=(int)g_item_count)return FALSE;
        drag_source=from; drag_slot=-1; return TRUE;
    case DL_DRAGGING:
        if(drag_source<0)return DL_STOPCURSOR;
        LBItemFromPt(g_list,info->ptCursor,TRUE);
        slot=drag_target(info->ptCursor);
        if(slot!=drag_slot)drag_mark(parent,slot);
        return slot<0?DL_STOPCURSOR:DL_MOVECURSOR;
    case DL_DROPPED:
        from=drag_source; slot=drag_target(info->ptCursor);
        drag_mark(parent,-1); drag_source=-1;
        if(from>=0&&slot>=0){to=slot>from?slot-1:slot;move_item(from,to);}
        return 0;
    case DL_CANCELDRAG:
        drag_mark(parent,-1); drag_source=-1; return 0;
    }
    return 0;
}
static HWND toolbar_tip;
#define WM_STOP_READY (WM_APP+42)
static int stop_busy;
typedef struct stop_job { HWND wnd; unsigned generation; status_probe_t probe; int result; } stop_job_t;
static DWORD WINAPI stop_worker(LPVOID arg)
{
    stop_job_t *j=arg; WSADATA ws; int pid; HANDLE process=NULL;
    if(!WSAStartup(MAKEWORD(2,2),&ws)){
        pid=management_request(&j->probe,0);
        if(pid>0){
            process=OpenProcess(SYNCHRONIZE,FALSE,(DWORD)pid);
            if(management_request(&j->probe,0)==pid && management_request(&j->probe,1)){
                j->result=1;
                if(process && WaitForSingleObject(process,5000)==WAIT_OBJECT_0 && !management_request(&j->probe,0))j->result=2;
            }
            if(process)CloseHandle(process);
        }
        WSACleanup();
    }
    if(!PostMessageA(j->wnd,WM_STOP_READY,0,(LPARAM)j))free(j);
    return 0;
}
static void stop_machine(HWND wnd)
{
    int i=selected_index(); stop_job_t *j; HANDLE t; vm_machine_config_t *c;
    if(i<0||stop_busy||g_items[i].status!=1)return;
    c=&g_items[i].cfg;
    if(strcmp(c->host_mode,"local")||strcmp(c->management_bind,"127.0.0.1")||!c->management_enabled||!c->management_port||c->management_port>65535||strpbrk(c->name,"\r\n"))return;
    if(MessageBoxA(wnd,"Stop the selected emulator? This is not a graceful guest shutdown.",APP_NAME,MB_YESNO|MB_ICONWARNING)!=IDYES)return;
    j=calloc(1,sizeof(*j));if(!j)return;
    j->wnd=wnd;j->generation=++status_generation;j->probe.port=c->management_port;
    memcpy(j->probe.path,g_items[i].path,sizeof(j->probe.path));snprintf(j->probe.name,sizeof(j->probe.name),"%s",c->name);
    stop_busy=1;t=CreateThread(NULL,0,stop_worker,j,0,NULL);
    if(t)CloseHandle(t);else{stop_busy=0;free(j);}
}
static void update_power(HWND wnd)
{
    int i=selected_index();
    EnableWindow(GetDlgItem(wnd,IDC_START),i>=0&&!stop_busy&&g_items[i].status!=1);
    EnableWindow(GetDlgItem(wnd,1009),i>=0&&!stop_busy&&g_items[i].status==1);
}
static void toolbar_button(HWND wnd,int id,int x,const char *tip)
{
    HWND b=CreateWindowExA(0,"BUTTON",tip,WS_CHILD|WS_VISIBLE|WS_TABSTOP|BS_OWNERDRAW,x,8,38,32,wnd,(HMENU)(INT_PTR)id,g_instance,NULL);
    TOOLINFOA ti={0}; ti.cbSize=sizeof(ti);ti.uFlags=TTF_IDISHWND|TTF_SUBCLASS;ti.hwnd=wnd;ti.uId=(UINT_PTR)b;ti.lpszText=(char*)tip;
    SendMessageA(toolbar_tip,TTM_ADDTOOLA,0,(LPARAM)&ti);
}
static int draw_toolbar(DRAWITEMSTRUCT *d)
{
    int id=d->CtlID,x=(d->rcItem.right+d->rcItem.left)/2,y=(d->rcItem.top+d->rcItem.bottom)/2;
    HDC dc=d->hDC; RECT r=d->rcItem; HPEN pen; HGDIOBJ op,ob; HBRUSH bg; COLORREF c=RGB(82,82,82);
    if(id!=IDC_NEW&&id!=IDC_SETTINGS&&id!=IDC_START&&id!=1008&&id!=1009&&id!=1010)return 0;
    FillRect(dc,&r,g_main_brush);
    bg=CreateSolidBrush((d->itemState&ODS_SELECTED)?RGB(232,232,232):RGB(248,248,248));
    pen=CreatePen(PS_SOLID,1,RGB(210,210,210));op=SelectObject(dc,pen);ob=SelectObject(dc,bg);
    RoundRect(dc,r.left,r.top,r.right,r.bottom,9,9);
    SelectObject(dc,ob);SelectObject(dc,op);DeleteObject(bg);DeleteObject(pen);
    if(id==IDC_START)c=RGB(22,163,74);
    if(id==1009)c=RGB(205,45,45);
    if(d->itemState&ODS_DISABLED)c=RGB(165,165,165);
    pen=CreatePen(PS_SOLID,1,c);op=SelectObject(dc,pen);ob=SelectObject(dc,GetStockObject(NULL_BRUSH));
#define SEG(a,b,e,f) do{MoveToEx(dc,x+(a),y+(b),NULL);LineTo(dc,x+(e),y+(f));}while(0)
    switch(id){
    case IDC_NEW: {POINT pts[]={{x-6,y+6},{x-6,y-3},{x-2,y-7},{x+5,y-7},{x+5,y-1}};Polyline(dc,pts,5);SEG(-6,6,-1,6);SEG(-2,-7,-2,-3);SEG(-2,-3,-6,-3);SEG(1,4,8,4);SEG(4,1,4,8);}break;
    case IDC_SETTINGS: {POINT pts[25];int k;const int dx[]={0,2,3,5,7,7,6,7,7,5,3,2,0,-2,-3,-5,-7,-7,-6,-7,-7,-5,-3,-2,0};const int dy[]={-8,-8,-5,-5,-4,-2,0,2,4,5,5,8,8,8,5,5,4,2,0,-2,-4,-5,-5,-8,-8};for(k=0;k<25;k++){pts[k].x=x+dx[k];pts[k].y=y+dy[k];}Polyline(dc,pts,25);Ellipse(dc,x-3,y-3,x+4,y+4);}break;
    case IDC_START: {POINT pts[]={{x-2,y-4},{x+4,y},{x-2,y+4}};HBRUSH b=CreateSolidBrush(c);Ellipse(dc,x-8,y-8,x+9,y+9);SelectObject(dc,b);Polygon(dc,pts,3);SelectObject(dc,GetStockObject(NULL_BRUSH));DeleteObject(b);}break;
    case 1009: RoundRect(dc,x-6,y-6,x+7,y+7,4,4);break;
    case 1008: RoundRect(dc,x-8,y-6,x+9,y+4,3,3);SEG(0,4,0,7);SEG(-4,7,5,7);break;
    case 1010: Arc(dc,x-7,y-7,x+8,y+8,x+6,y-4,x-7,y-1);Arc(dc,x-7,y-7,x+8,y+8,x-6,y+4,x+7,y+1);SEG(7,-7,7,-2);SEG(7,-2,2,-2);SEG(-7,7,-7,2);SEG(-7,2,-2,2);break;
    }
#undef SEG
    SelectObject(dc,ob);SelectObject(dc,op);DeleteObject(pen);
    if(d->itemState&ODS_FOCUS){InflateRect(&r,-3,-3);DrawFocusRect(dc,&r);}return 1;
}

static LRESULT CALLBACK main_proc(HWND wnd, UINT msg, WPARAM wp, LPARAM lp)
{
    if(drag_list_message&&msg==drag_list_message)return handle_drag(wnd,(DRAGLISTINFO*)lp);
    switch (msg) {
    case WM_CREATE:
        toolbar_tip=CreateWindowExA(WS_EX_TOPMOST,TOOLTIPS_CLASSA,NULL,WS_POPUP|TTS_ALWAYSTIP,CW_USEDEFAULT,CW_USEDEFAULT,CW_USEDEFAULT,CW_USEDEFAULT,wnd,NULL,g_instance,NULL);
        toolbar_button(wnd,IDC_NEW,10,"New"); toolbar_button(wnd,IDC_SETTINGS,54,"Settings");
        toolbar_button(wnd,IDC_START,98,"Start"); toolbar_button(wnd,1009,142,"Stop");
        toolbar_button(wnd,1008,186,"View"); toolbar_button(wnd,1010,230,"Refresh");
        EnableWindow(GetDlgItem(wnd,1009),FALSE);
        { HMENU bar=CreateMenu(), file=CreatePopupMenu(), machine=CreatePopupMenu(); AppendMenuA(file,MF_STRING,IDC_NEW,"New\tInsert"); AppendMenuA(file,MF_STRING,IDC_DELETE,"Delete definition\tDelete"); AppendMenuA(machine,MF_STRING,IDC_SETTINGS,"Settings\tAlt+Enter"); AppendMenuA(machine,MF_STRING,IDC_START,"Start"); AppendMenuA(machine,MF_STRING,1008,"View console"); AppendMenuA(machine,MF_SEPARATOR,0,NULL); AppendMenuA(machine,MF_STRING,1006,"Move up\tCtrl+Up"); AppendMenuA(machine,MF_STRING,1007,"Move down\tCtrl+Down"); AppendMenuA(bar,MF_POPUP,(UINT_PTR)file,"File"); AppendMenuA(bar,MF_POPUP,(UINT_PTR)machine,"Machine"); SetMenu(wnd,bar); }
        g_list = CreateWindowExA(WS_EX_CLIENTEDGE, "LISTBOX", "",
                                 WS_CHILD | WS_VISIBLE | WS_TABSTOP | LBS_NOTIFY | LBS_OWNERDRAWFIXED | LBS_HASSTRINGS | WS_VSCROLL,
                                 10, 48, 470, 300, wnd, (HMENU)(INT_PTR)IDC_MACHINE_LIST, g_instance, NULL);
        drag_list_message=RegisterWindowMessageA(DRAGLISTMSGSTRING);
        if(!MakeDragList(g_list))message(wnd,"Drag ordering unavailable; use the Machine menu.",MB_OK|MB_ICONWARNING);
        refresh_list();
        SetTimer(wnd,41,2000,NULL); poll_status(wnd); update_power(wnd);
        return 0;
    case WM_TIMER:
        if(wp==41){if(!stop_busy)poll_status(wnd);update_power(wnd);}
        return 0;
    case WM_STOP_READY: {
        stop_job_t *j=(stop_job_t*)lp;unsigned i;stop_busy=0;
        if(j->generation==status_generation){for(i=0;i<g_item_count;i++)if(!_stricmp(j->probe.path,g_items[i].path)){g_items[i].status=j->result==2?2:0;break;}}
        if(!j->result)message(wnd,"Stop could not be confirmed.",MB_OK|MB_ICONWARNING);
        else if(j->result==1)message(wnd,"Stop accepted; process termination could not be confirmed.",MB_OK|MB_ICONINFORMATION);
        free(j);InvalidateRect(g_list,NULL,FALSE);update_power(wnd);poll_status(wnd);return 0;
    }
    case WM_STATUS_READY: {
        status_batch_t *b=(status_batch_t*)lp; unsigned i,j;
        status_busy=0;
        if(b->generation==status_generation){
            for(i=0;i<b->count;i++)for(j=0;j<g_item_count;j++)if(!_stricmp(b->probes[i].path,g_items[j].path)){
                int next=b->probes[i].running?1:(g_items[j].status==2?2:0);
                if(g_items[j].status!=next){RECT r;g_items[j].status=next;if(SendMessageA(g_list,LB_GETITEMRECT,j,(LPARAM)&r)!=LB_ERR)InvalidateRect(g_list,&r,FALSE);}
                break;
            }
        }
        free(b); update_power(wnd); return 0;
    }
    case WM_SIZE:
        if (g_list) MoveWindow(g_list, 10, 48, LOWORD(lp) - 20, HIWORD(lp) - 58, TRUE);
        return 0;
    case WM_CONTEXTMENU:
        if((HWND)wp==g_list){
            POINT pt; RECT r; int i; HMENU menu; UINT cmd;
            pt.x=(short)LOWORD(lp); pt.y=(short)HIWORD(lp);
            if(pt.x==-1&&pt.y==-1){
                i=selected_index(); if(i<0)return 0;
                SendMessageA(g_list,LB_GETITEMRECT,i,(LPARAM)&r);
                pt.x=r.left+20; pt.y=r.bottom; ClientToScreen(g_list,&pt);
            }else{
                POINT local=pt; DWORD hit;
                ScreenToClient(g_list,&local);
                hit=(DWORD)SendMessageA(g_list,LB_ITEMFROMPOINT,0,MAKELPARAM(local.x,local.y));
                if(HIWORD(hit))return 0;
                i=LOWORD(hit); if(i>=SendMessageA(g_list,LB_GETCOUNT,0,0))return 0;
                SendMessageA(g_list,LB_SETCURSEL,i,0);
            }
            menu=CreatePopupMenu();
            AppendMenuA(menu,MF_STRING,1008,"View console");
            AppendMenuA(menu,MF_STRING,IDC_SETTINGS,"Settings");
            AppendMenuA(menu,MF_STRING|(g_items[i].status==1?MF_GRAYED:0),IDC_START,"Start");
            AppendMenuA(menu,MF_STRING|((g_items[i].status==1&&!stop_busy)?0:MF_GRAYED),1009,"Stop");
            AppendMenuA(menu,MF_SEPARATOR,0,NULL);
            AppendMenuA(menu,MF_STRING,1006,"Move up");
            AppendMenuA(menu,MF_STRING,1007,"Move down");
            AppendMenuA(menu,MF_SEPARATOR,0,NULL);
            AppendMenuA(menu,MF_STRING,IDC_DELETE,"Delete definition");
            cmd=TrackPopupMenu(menu,TPM_RETURNCMD|TPM_RIGHTBUTTON,pt.x,pt.y,0,wnd,NULL);
            DestroyMenu(menu); if(cmd)SendMessageA(wnd,WM_COMMAND,cmd,0);
            return 0;
        }
        break;
    case WM_COMMAND:
        switch (LOWORD(wp)) {
        case IDC_NEW: new_machine(); return 0;
        case IDC_SETTINGS: settings_machine(); return 0;
        case IDC_DELETE: delete_machine(); return 0;
        case IDC_START: {int i=selected_index();if(i>=0&&!stop_busy&&g_items[i].status!=1){g_items[i].status=0;start_machine();}update_power(wnd);return 0;}
        case 1009: stop_machine(wnd);update_power(wnd);return 0;
        case 1008: view_machine(); return 0;
        case 1010: refresh_list(); poll_status(wnd); return 0;
        case 1006: move_item(selected_index(),selected_index()-1);return 0;
        case 1007: move_item(selected_index(),selected_index()+1);return 0;
        case IDC_MACHINE_LIST:
            update_power(wnd);
            if (HIWORD(wp) == LBN_DBLCLK) SendMessageA(wnd,WM_COMMAND,1008,0);
            return 0;
        }
        break;
    case WM_MEASUREITEM:
        if (((MEASUREITEMSTRUCT *)lp)->CtlID == IDC_MACHINE_LIST) {
            ((MEASUREITEMSTRUCT *)lp)->itemHeight = 42;
            return TRUE;
        }
        break;
    case WM_DRAWITEM: {
        DRAWITEMSTRUCT *di = (DRAWITEMSTRUCT *)lp;
        if(di->CtlType==ODT_BUTTON && draw_toolbar(di))return TRUE;
        if (di->CtlID == IDC_MACHINE_LIST && di->itemID != (UINT)-1 && di->itemID < g_item_count) {
            RECT rc = di->rcItem;
            COLORREF bg = (di->itemState & ODS_SELECTED) ? GetSysColor(COLOR_HIGHLIGHT) : GetSysColor(COLOR_WINDOW);
            COLORREF fg = (di->itemState & ODS_SELECTED) ? GetSysColor(COLOR_HIGHLIGHTTEXT) : GetSysColor(COLOR_WINDOWTEXT);
            HBRUSH br = CreateSolidBrush(bg);
            FillRect(di->hDC, &rc, br); DeleteObject(br);
            { int st=g_items[di->itemID].status; int y=(rc.top+rc.bottom)/2;
              HBRUSH dot=CreateSolidBrush(st==1?RGB(30,170,65):st==2?RGB(215,45,45):RGB(150,150,150));
              HGDIOBJ old=SelectObject(di->hDC,dot), pen=SelectObject(di->hDC,GetStockObject(NULL_PEN));
              Ellipse(di->hDC,rc.left+7,y-5,rc.left+17,y+5); SelectObject(di->hDC,pen);SelectObject(di->hDC,old);DeleteObject(dot); }
            draw_machine_icon(di->hDC, rc.left + 23, rc.top + 5, 32, g_items[di->itemID].cfg.icon);
            SetBkMode(di->hDC, TRANSPARENT); SetTextColor(di->hDC, fg);
            { RECT tr = { rc.left + 63, rc.top, rc.right - 4, rc.bottom }; DrawTextA(di->hDC, g_items[di->itemID].cfg.name, -1, &tr, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS); }
            if (di->itemState & ODS_FOCUS) DrawFocusRect(di->hDC, &rc);
            return TRUE;
        }
        break;
    }
    case WM_DESTROY: KillTimer(wnd,41); PostQuitMessage(0); return 0;
    }
    return DefWindowProcA(wnd, msg, wp, lp);
}

int WINAPI WinMain(HINSTANCE instance, HINSTANCE previous, LPSTR command_line, int show)
{
    WNDCLASSA wc;
    MSG msg;
    (void)previous; (void)command_line;
    g_instance = instance;
    if (!init_machine_dir()) {
        message(NULL, "Could not create %USERPROFILE%\\.vmmanager\\machines.", MB_OK | MB_ICONERROR);
        return 1;
    }
    memset(&wc, 0, sizeof(wc));
    wc.lpfnWndProc = main_proc;
    wc.hInstance = instance;
    wc.hIcon = LoadIconA(instance, MAKEINTRESOURCEA(101));
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    g_main_brush = CreateSolidBrush(UI_SURFACE_COLOR);
    g_content_brush = CreateSolidBrush(UI_CONTENT_COLOR);
    wc.hbrBackground = g_main_brush;
    wc.lpszClassName = "VMManagerMain";
    if (!RegisterClassA(&wc)) return 1;
    g_main = CreateWindowExA(0, wc.lpszClassName, APP_NAME " " APP_VERSION,
                             WS_OVERLAPPEDWINDOW,
                             CW_USEDEFAULT, CW_USEDEFAULT, 510, 410,
                             NULL, NULL, instance, NULL);
    if (!g_main) return 1;
    center_window_on_monitor(g_main);
    ShowWindow(g_main, show);
    UpdateWindow(g_main);
    while (GetMessageA(&msg, NULL, 0, 0) > 0) {
        if(drag_source<0&&(msg.message==WM_KEYDOWN||msg.message==WM_SYSKEYDOWN)){
            UINT cmd=0;
            if(msg.wParam==VK_INSERT)cmd=IDC_NEW;
            else if(msg.wParam==VK_DELETE)cmd=IDC_DELETE;
            else if(msg.wParam==VK_RETURN&&(GetKeyState(VK_MENU)&0x8000))cmd=IDC_SETTINGS;
            else if(msg.wParam==VK_UP&&(GetKeyState(VK_CONTROL)&0x8000))cmd=1006;
            else if(msg.wParam==VK_DOWN&&(GetKeyState(VK_CONTROL)&0x8000))cmd=1007;
            else if(msg.wParam==VK_F5){refresh_list();continue;}
            if(cmd){if(!(msg.lParam&(1L<<30))||cmd==1006||cmd==1007)SendMessageA(g_main,WM_COMMAND,cmd,0);continue;}
        }
        TranslateMessage(&msg);
        DispatchMessageA(&msg);
    }
    if (g_content_brush) DeleteObject(g_content_brush);
    if (g_main_brush) DeleteObject(g_main_brush);
    return (int)msg.wParam;
}
