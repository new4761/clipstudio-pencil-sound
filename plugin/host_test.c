// A deliberately small Windows test host. It drives only its own dialogs.
// Uses a real DirectSound preview. No tablet, desktop input or Paint automation.
#include "audio.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "controls.h"

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #x); exit(1); } } while (0)
static int strings, stage;
static HWND panel;
static wchar_t chosen[4096];

static int version(int *v, void *h) { CHECK(h); *v = 1; return 0; }
static int create(void **out, const char *s, int n) {
    CHECK(n == (int)strlen(s));
    *out = (void *)s;
    strings++;
    return 0;
}
static int release(void *s) { CHECK(s); strings--; return 0; }
static int identity(void *h, char *s) { CHECK(h && strlen(s)==36); return 0; }
static int kind(void *h, int k) { CHECK(h && k==0x4380); return 0; }
static int category(void *h, char *s, char key) { CHECK(h && !strcmp(s,"Drawing Sounds") && !key); return 0; }
static int name(void *h, char *s, char key) { CHECK(h && !strcmp(s,"Stroke Sound") && !key); return 0; }
static int preview(void *h, BYTE b) { CHECK(h && !b); return 0; }
static int blank(void *h, BYTE b) { CHECK(h && b); return 0; }
static int targets(void *h, int *k, int n) { CHECK(h && n==3 && k[1]==0x102); return 0; }

static void capture(HWND window, const char *filename) {
    RECT r;
    GetClientRect(window, &r);
    int w = r.right, h = r.bottom;
    HDC dc = GetDC(window), mem = CreateCompatibleDC(dc);
    BITMAPINFO bi = {.bmiHeader = {.biSize = sizeof(BITMAPINFOHEADER), .biWidth = w,
        .biHeight = -h, .biPlanes = 1, .biBitCount = 32, .biCompression = BI_RGB}};
    void *bytes;
    HBITMAP bitmap = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &bytes, NULL, 0);
    CHECK(bitmap);
    HGDIOBJ old = SelectObject(mem, bitmap);
    RedrawWindow(window, NULL, NULL, RDW_INVALIDATE | RDW_ALLCHILDREN | RDW_UPDATENOW);
    CHECK(BitBlt(mem,0,0,w,h,dc,0,0,SRCCOPY));
    GdiFlush();
    BITMAPFILEHEADER head = {.bfType = 0x4d42, .bfOffBits = sizeof(head) + sizeof(bi.bmiHeader)};
    head.bfSize = head.bfOffBits + w*h*4;
    FILE *f = fopen(filename, "wb");
    CHECK(f);
    fwrite(&head, 1, sizeof(head), f);
    fwrite(&bi.bmiHeader, 1, sizeof(bi.bmiHeader), f);
    fwrite(bytes, 4, w*h, f);
    fclose(f);
    SelectObject(mem, old);
    DeleteObject(bitmap);
    DeleteDC(mem);
    ReleaseDC(window, dc);
}

static void click(HWND window, int id) {
    CHECK(GetDlgItem(window, id));
    ++stage;
    printf("stage %d: click %d\n", stage, id);
    PostMessageW(window, WM_COMMAND, MAKEWPARAM(id, BN_CLICKED), (LPARAM)GetDlgItem(window, id));
}

static void CALLBACK drive(HWND unused, UINT msg, UINT_PTR timer, DWORD ticks) {
    (void)unused; (void)msg; (void)timer; (void)ticks;
    HWND w = GetActiveWindow();
    if (!w) return;
    wchar_t title[256], text[4096];
    GetWindowTextW(w, title, ARRAYSIZE(title));
    if (stage==1 && !wcscmp(title,L"Choose a stroke sound")) {
        HWND edit = GetDlgItem(w, 0x47c);
        if (!edit) edit = GetDlgItem(w, 0x480);
        CHECK(edit && SetWindowTextW(edit,chosen));
        click(w,IDOK);
        return;
    }
    if (wcscmp(title,L"Stroke Sound")) return;
    if (!GetDlgItem(w, BROWSE)) {
        GetDlgItemTextW(w, 0xffff, text, ARRAYSIZE(text));
        fwprintf(stderr, L"Message in stage %d: %ls\n", stage, text);
        wchar_t cls[32];
        CHECK(GetClassNameW(w, cls, ARRAYSIZE(cls)) && !wcscmp(cls,L"#32770"));
        CHECK(stage == 3 && GetWindow(w,GW_OWNER) == panel);
        CHECK(!wcscmp(text,L"Enter a volume from 1 to 100."));
        ++stage;
        CHECK(PostMessageW(w, WM_CLOSE, 0, 0));
        return;
    }
    panel = w;
    GetDlgItemTextW(w,SOURCE,text,ARRAYSIZE(text));
    switch(stage) {
        case 0:
            CHECK(!IsWindowEnabled(GetDlgItem(w,TURN_OFF)));
            CHECK(!wcscmp(text,L"Pencil on paper"));
            capture(w,"settings.bmp");
            click(w,BROWSE);
            break;
        case 2:
            CHECK(!wcscmp(text,L"B_dry_textured.wav"));
            SetDlgItemInt(w,VOLUME,0,FALSE);
            click(w,IDOK);
            break;
        case 4:
            SetDlgItemInt(w,VOLUME,20,FALSE);
            click(w,PREVIEW);
            break;
        case 5:
            GetDlgItemTextW(w,PREVIEW,text,ARRAYSIZE(text));
            CHECK(!wcscmp(text,L"&Stop"));
            capture(w,"preview.bmp");
            click(w,PREVIEW);
            break;
        case 6: click(w,IDOK); break;
        case 7:
        case 9:
            CHECK(!wcscmp(text,L"B_dry_textured.wav") && GetDlgItemInt(w,VOLUME,NULL,FALSE)==20);
            CHECK(IsWindowEnabled(GetDlgItem(w,TURN_OFF)));
            if (stage==7) click(w,RESET_SOUND);
            else click(w,TURN_OFF);
            break;
        case 8:
            CHECK(!wcscmp(text,L"Pencil on paper"));
            click(w,IDCANCEL);
            break;
        case 10:
            CHECK(!IsWindowEnabled(GetDlgItem(w,TURN_OFF)));
            click(w,IDOK);
            break;
    }
}


static void verify_audio(HWND owner) {
    Audio a = {.owner = owner, .volume = 20};
    wcscpy(a.path,chosen);
    CHECK(!load_sound(&a));
    DSBCAPS caps = {.dwSize = sizeof(caps)};
    CHECK(SUCCEEDED(IDirectSoundBuffer_GetCaps(a.buffer,&caps)) && caps.dwBufferBytes == 176400);
    FILE *file = _wfopen(chosen,L"rb");
    CHECK(file && fseek(file,44,SEEK_SET)==0);
    void *samples;
    DWORD len;
    CHECK(SUCCEEDED(IDirectSoundBuffer_Lock(a.buffer,0,1024,&samples,&len,NULL,NULL,0)) && len==1024);
    int nonzero = 0;
    for (int i=0;i<512;i++) {
        int16_t raw;
        CHECK(fread(&raw,sizeof(raw),1,file)==1);
        int actual = ((int16_t *)samples)[i];
        CHECK(actual==raw*20/100);
        if (actual) nonzero++;
    }
    CHECK(nonzero > 100);
    CHECK(SUCCEEDED(IDirectSoundBuffer_Unlock(a.buffer,samples,len,NULL,0)));
    fclose(file);
    struct Frame { bool eligible, down; LONG x; DWORD ms; bool play; };
    const struct Frame frames[] = {
        {1,0,12,0,0}, {1,1,20,10,0}, {1,1,23,20,1}, {1,1,26,35,1},
        {1,1,26,125,0}, {1,1,29,133,1}, {1,0,30,140,0}, {1,1,35,150,0},
        {1,1,40,160,1}, {0,1,42,180,0}, {1,1,44,200,0}
    };
    for (size_t i=0;i<ARRAYSIZE(frames);i++) {
        struct Frame f = frames[i];
        CHECK(render_tick(&a,f.eligible,f.down,(POINT){f.x,10},f.ms));
        DWORD flags = 0;
        CHECK(SUCCEEDED(IDirectSoundBuffer_GetStatus(a.buffer,&flags)));
        CHECK(!!(flags & DSBSTATUS_PLAYING)==f.play);
        if (f.play) {
            CHECK(flags & DSBSTATUS_LOOPING);
            DWORD start, end;
            CHECK(SUCCEEDED(IDirectSoundBuffer_GetCurrentPosition(a.buffer,&start,NULL)));
            Sleep(100);
            CHECK(SUCCEEDED(IDirectSoundBuffer_GetCurrentPosition(a.buffer,&end,NULL)));
            CHECK(start!=end);
        }
    }
    release_audio(&a);
    puts("PASS selected WAV samples at 20%, DirectSound loop, advancing cursor, pause, lift, focus");
}

int main(int argc, char **argv) {
    setbuf(stdout,NULL);
    DWORD n = GetFullPathNameW(L"..\\clip_pencil_sound\\sound_candidates\\B_dry_textured.wav",
                              ARRAYSIZE(chosen), chosen, NULL);
    CHECK(n && n < ARRAYSIZE(chosen) && GetFileAttributesW(chosen)!=INVALID_FILE_ATTRIBUTES);
    HMODULE module = LoadLibraryW(L".\\StrokeSound.cpm");
    CHECK(module);
    typedef void (*Entry)(int *, void **, int, void *, void *);
    Entry call = (Entry)(void *)GetProcAddress(module,"TriglavPluginCall");
    CHECK(call);
    void *server[513]={0}, *data=NULL;
    void *init[]={version,identity,kind}, *filter[]={category,name,preview,blank,targets};
    void *service[]={create,NULL,NULL,NULL,NULL,release};
    server[0]=init; server[5]=filter; server[256]=service; server[512]=server;
    int result = 7;
    call(&result,&data,0x777,NULL,NULL);
    CHECK(result==-1);
    call(&result,&data,0x101,server,NULL);
    CHECK(!result && !strings);
    call(&result,&data,0x201,server,NULL);
    CHECK(!result && !strings);
    puts("PASS loaded plugin and registered menu");
    HWND owner=CreateWindowW(L"STATIC",L"Stroke Sound test host",WS_OVERLAPPEDWINDOW|WS_VISIBLE,
                            30,30,480,240,NULL,NULL,GetModuleHandle(NULL),NULL);
    CHECK(owner);
    SetForegroundWindow(owner);
    if (argc == 2 && !strcmp(argv[1],"audio")) {
        verify_audio(owner);
        call(&result,&data,0x102,server,NULL);
        CHECK(!result && !data);
        DestroyWindow(owner);
        CHECK(FreeLibrary(module));
        return 0;
    }
    UINT_PTR timer=SetTimer(NULL,0,300,drive);
    CHECK(timer);
    int stages[]={7,9,10,11};
    for (int i=0;i<4;i++) {
        void *prev=data;
        call(&result,&data,0x202,server,NULL);
        CHECK(!result && stage==stages[i] && !IsWindow(panel));
        call(&result,&data,0x203,server,NULL);
        CHECK(!result && ((i==2) == (data==NULL)));
        if (i==1) CHECK(prev==data);
    }
    KillTimer(NULL,timer);
    call(&result,&data,0x102,server,NULL);
    CHECK(!result && !data && !strings);
    DestroyWindow(owner);
    CHECK(FreeLibrary(module));
    puts("PASS custom selection, volume error, preview, enable, cancel, off, default, shutdown");
    return 0;
}
