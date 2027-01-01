#include "audio.h"
#include "paint.h"
#include <commdlg.h>

struct Session {
    Audio audio;
    HANDLE stop, thread;
    LONG suspended, failed;
    HMODULE worker_module;
};

static bool pressed(int key) { return (GetAsyncKeyState(key) & 0x8000) != 0; }

// Paint may also have custom-drawn panels. Only exclude known controls.
static bool drawing_surface(HWND owner, POINT point) {
    HWND hit = WindowFromPoint(point);
    if (!hit || GetAncestor(hit, GA_ROOT) != owner) return false;
    const wchar_t *controls[] = {L"Button", L"Edit", L"ComboBox", L"ScrollBar",
        L"ListBox", L"SysListView32", L"SysTreeView32", L"ToolbarWindow32",
        L"msctls_trackbar32", L"SysTabControl32", L"msctls_updown32"};
    for (HWND h = hit; h && h != owner; h = GetParent(h)) {
        wchar_t name[128];
        if (!GetClassNameW(h, name, ARRAYSIZE(name))) return false;
        for (size_t i = 0; i < ARRAYSIZE(controls); i++)
            if (!lstrcmpiW(name, controls[i])) return false;
    }
    return true;
}

static void dispose(Session *s) {
    if (s->stop) CloseHandle(s->stop);
    release_audio(&s->audio);
    free(s);
}

static DWORD WINAPI monitor(void *arg) {
    Session *s = arg;
    s->audio.stroke.blocked = true;
    bool muted = false, f9 = false, retried = false;
    HMODULE worker_module = s->worker_module;
    while (WaitForSingleObject(s->stop, 8) == WAIT_TIMEOUT) {
        HWND window = GetForegroundWindow();
        bool active = window == s->audio.owner && !InterlockedCompareExchange(&s->suspended, 0, 0);
        POINT point = {0};
        RECT bounds;
        bool down = active && pressed(GetSystemMetrics(SM_SWAPBUTTON) ? VK_RBUTTON : VK_LBUTTON);
        bool key = active && pressed(VK_F9);
        if (key && !f9) muted = !muted;
        f9 = key;
        bool eligible = down && !muted && !pressed(VK_SPACE) && !pressed(VK_MENU) &&
            !pressed(VK_CONTROL) && GetCursorPos(&point) &&
            drawing_surface(window, point) &&
            ScreenToClient(window, &point) && GetClientRect(window, &bounds) &&
            PtInRect(&bounds, point);
        // With Paint inactive, wait for a confirmed release in Paint.
        if (!render_tick(&s->audio, eligible, !active || down, point, GetTickCount64())) {
            // Retry once on device loss. Require a fresh press after reopening.
            release_audio(&s->audio);
            if (!retried && !load_sound(&s->audio)) {
                retried = true;
                s->audio.stroke = (Stroke){.blocked = true};
                continue;
            }
            InterlockedExchange(&s->failed, 1);
            break;
        }
    }
    // The UI can still read settings and failed until it signals stop.
    WaitForSingleObject(s->stop, INFINITE);
    dispose(s);
    FreeLibraryAndExitThread(worker_module, 0);
}

void shutdown_sound(Session **state) {
    Session *s = *state;
    if (!s) return;
    *state = NULL;
    HANDLE thread = s->thread;
    if (!thread) {
        dispose(s);
        return;
    }
    // The worker owns the session and a module reference until it exits.
    // Never freeze Paint waiting for a stalled audio driver.
    SetEvent(s->stop);
    WaitForSingleObject(thread, 1500);
    CloseHandle(thread);
}

static void stop_preview(HWND dialog, Session *s) {
    KillTimer(dialog, PREVIEW);
    release_audio(&s->audio);
    SetDlgItemTextW(dialog, PREVIEW, L"Pre&view");
}

static void warning(HWND dialog, const wchar_t *message) {
    MessageBoxW(dialog, message, L"Stroke Sound", MB_OK | MB_ICONWARNING);
}

static void show_source(HWND dialog, Session *s) {
    const wchar_t *path = s->audio.path;
    const wchar_t *name = wcsrchr(path, L'\\');
    SetDlgItemTextW(dialog, SOURCE, name ? name + 1 : (*path ? path : L"Pencil on paper"));
}

static INT_PTR CALLBACK settings(HWND dialog, UINT msg, WPARAM wp, LPARAM lp) {
    Session *s = (Session *)GetWindowLongPtrW(dialog, DWLP_USER);
    if (msg == WM_INITDIALOG) {
        s = (Session *)lp;
        SetWindowLongPtrW(dialog, DWLP_USER, lp);
        show_source(dialog, s);
        SendDlgItemMessageW(dialog, VOLUME, EM_SETLIMITTEXT, 3, 0);
        SetDlgItemInt(dialog, VOLUME, s->audio.volume, FALSE);
        EnableWindow(GetDlgItem(dialog, TURN_OFF), s->suspended);
        SetFocus(GetDlgItem(dialog, BROWSE));
        return FALSE;
    }
    if (!s) return FALSE;
    if (msg == WM_TIMER && wp == PREVIEW) {
        stop_preview(dialog, s);
        return TRUE;
    }
    if (msg == WM_CLOSE) {
        EndDialog(dialog, IDCANCEL);
        return TRUE;
    }
    if (msg != WM_COMMAND || HIWORD(wp) != BN_CLICKED) return FALSE;
    int action = LOWORD(wp);
    bool was_playing = s->audio.buffer != NULL;
    stop_preview(dialog, s);
    if (action == IDCANCEL || action == TURN_OFF) {
        EndDialog(dialog, action);
    } else if (action == RESET_SOUND) {
        s->audio.path[0] = 0;
        show_source(dialog, s);
    } else if (action == BROWSE) {
        wchar_t path[4096] = {0};
        OPENFILENAMEW picker = {.lStructSize = sizeof(picker), .hwndOwner = dialog,
            .lpstrFilter = L"PCM WAV (*.wav)\0*.wav\0", .lpstrFile = path,
            .nMaxFile = ARRAYSIZE(path), .lpstrTitle = L"Choose a stroke sound",
            .Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR | OFN_EXPLORER};
        if (GetOpenFileNameW(&picker)) {
            wcscpy(s->audio.path, path);
            show_source(dialog, s);
        } else if (CommDlgExtendedError()) warning(dialog, L"Could not open the file picker.");
    } else if (action == PREVIEW || action == IDOK) {
        if (action == PREVIEW && was_playing) return TRUE;
        BOOL valid;
        s->audio.volume = GetDlgItemInt(dialog, VOLUME, &valid, FALSE);
        if (!valid || s->audio.volume < 1 || s->audio.volume > 100) {
            warning(dialog, L"Enter a volume from 1 to 100.");
            return TRUE;
        }
        HWND owner = s->audio.owner;
        if (action == PREVIEW) s->audio.owner = dialog;
        const wchar_t *error = load_sound(&s->audio);
        s->audio.owner = owner;
        if (error) {
            release_audio(&s->audio);
            warning(dialog, error);
        } else if (action == IDOK) {
            EndDialog(dialog, IDOK);
        } else if (play(&s->audio) && SetTimer(dialog, PREVIEW, 2000, NULL)) {
            SetDlgItemTextW(dialog, PREVIEW, L"&Stop");
        } else {
            stop_preview(dialog, s);
            warning(dialog, L"Preview failed. Check the Windows playback device.");
        }
    } else return FALSE;
    return TRUE;
}

int configure(Session **state) {
    Session *old = *state;
    // A menu command belongs to its GUI thread even if Windows denied a
    // foreground request. Playback still requires actual foreground focus.
    HWND owner = GetActiveWindow();
    if (!owner) owner = GetForegroundWindow();
    DWORD pid = 0;
    GetWindowThreadProcessId(owner, &pid);
    if (pid != GetCurrentProcessId()) return -1;
    Session *next = calloc(1, sizeof(*next));
    if (!next) return -1;
    next->audio.owner = GetAncestor(owner, GA_ROOTOWNER);
    if (!IsWindowVisible(next->audio.owner)) next->audio.owner = owner;
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
        GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCWSTR)&configure, &next->audio.module)) {
        free(next);
        return -1;
    }
    next->audio.volume = old ? old->audio.volume : 50;
    if (old) {
        InterlockedExchange(&old->suspended, 1);
        wcscpy(next->audio.path, old->audio.path);
        next->suspended = 1;
        if (InterlockedCompareExchange(&old->failed, 0, 0))
            warning(owner, L"Playback stopped. Check the sound output and enable again.");
    }
    INT_PTR result = DialogBoxParamW(next->audio.module, MAKEINTRESOURCEW(PANEL), owner,
                                     settings, (LPARAM)next);
    if (result == IDOK) {
        next->suspended = 0;
        next->stop = CreateEventW(NULL, TRUE, FALSE, NULL);
        if (next->stop && GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS,
                (LPCWSTR)&monitor, &next->worker_module)) {
            next->thread = CreateThread(NULL, 0, monitor, next, 0, NULL);
            if (!next->thread) FreeLibrary(next->worker_module);
        }
        if (next->thread) {
            shutdown_sound(state);
            *state = next;
            return 0;
        }
        result = -1;
    }
    shutdown_sound(&next);
    if (result == TURN_OFF) shutdown_sound(state);
    else if (old) InterlockedExchange(&old->suspended, 0);
    if (result == -1) warning(owner, L"Could not start Stroke Sound.");
    return result == -1 ? -1 : 0;
}
