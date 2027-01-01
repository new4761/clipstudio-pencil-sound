#pragma once
#define COBJMACROS
#define WIN32_LEAN_AND_MEAN
#define UNICODE
#define _UNICODE
#include <windows.h>
#include <mmsystem.h>
#include <dsound.h>
#include <stdlib.h>
#include <string.h>
#include "stroke.h"
#include "controls.h"


typedef struct {
    wchar_t path[4096];
    UINT volume;
    IDirectSound *device;
    IDirectSoundBuffer *buffer;
    HWND owner;
    HMODULE module;
    Stroke stroke;
    bool playing;
} Audio;

const wchar_t *load_sound(Audio *s);
void release_audio(Audio *s);
bool play(Audio *s);
bool render_tick(Audio *s, bool eligible, bool down, POINT point, uint64_t ms);
