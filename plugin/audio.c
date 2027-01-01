#include "audio.h"

// Keep the sample in a private buffer. PlaySound(NULL) could also silence
// sounds belonging to Paint or another plugin in the same process.
void release_audio(Audio *s) {
    s->playing = false;
    if (s->buffer) {
        IDirectSoundBuffer_Stop(s->buffer);
        IDirectSoundBuffer_Release(s->buffer);
        s->buffer = NULL;
    }
    if (s->device) {
        IDirectSound_Release(s->device);
        s->device = NULL;
    }
}

static bool prepare(Audio *s, const Clip *clip) {
    WAVEFORMATEX fmt = {WAVE_FORMAT_PCM, clip->channels, clip->rate,
        clip->rate * 2 * clip->channels, (WORD)(2 * clip->channels), 16, 0};
    DSBUFFERDESC desc = {.dwSize = sizeof(desc), .dwFlags = DSBCAPS_LOCSOFTWARE,
                         .dwBufferBytes = clip->length, .lpwfxFormat = &fmt};
    void *dst;
    DWORD size;
    if (FAILED(DirectSoundCreate(NULL, &s->device, NULL)) ||
        FAILED(IDirectSound_SetCooperativeLevel(s->device, s->owner, DSSCL_NORMAL)) ||
        FAILED(IDirectSound_CreateSoundBuffer(s->device, &desc, &s->buffer, NULL)) ||
        FAILED(IDirectSoundBuffer_Lock(s->buffer, 0, clip->length, &dst, &size, NULL, NULL, 0)))
        return false;
    if (size == clip->length) {
        for (DWORD i = 0; i < size; i += 2) {
            int16_t sample;
            memcpy(&sample, clip->samples + i, 2);
            sample = (int16_t)(sample * (int)s->volume / 100);
            memcpy((BYTE *)dst + i, &sample, 2);
        }
    }
    return SUCCEEDED(IDirectSoundBuffer_Unlock(s->buffer, dst, size, NULL, 0)) &&
           size == clip->length;
}

const wchar_t *load_sound(Audio *s) {
    BYTE *allocated = NULL;
    const BYTE *bytes = NULL;
    DWORD size = 0;
    if (!s->path[0]) {
        HRSRC resource = FindResourceW(s->module, MAKEINTRESOURCEW(PENCIL), RT_RCDATA);
        if (resource) {
            size = SizeofResource(s->module, resource);
            bytes = LockResource(LoadResource(s->module, resource));
        }
    } else {
        HANDLE file = CreateFileW(s->path, GENERIC_READ, FILE_SHARE_READ, NULL,
                                  OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
        if (file == INVALID_HANDLE_VALUE) return L"Could not open that file. Choose a local WAV.";
        LARGE_INTEGER length;
        if (GetFileType(file) == FILE_TYPE_DISK && GetFileSizeEx(file, &length) &&
            length.QuadPart > 0 && length.QuadPart <= MAX_WAVE) {
            allocated = malloc(length.LowPart);
            if (allocated && ReadFile(file, allocated, length.LowPart, &size, NULL) &&
                size == length.LowPart) bytes = allocated;
        }
        CloseHandle(file);
    }
    Clip clip;
    const wchar_t *error = NULL;
    if (!parse_wave(bytes, size, &clip))
        error = L"Choose a 16-bit PCM WAV, mono or stereo, 8 to 96 kHz, up to 16 MB.";
    else if (!prepare(s, &clip))
        error = L"Could not open the sound output. Check the Windows playback device.";
    free(allocated);
    return error;
}

bool play(Audio *s) {
    return SUCCEEDED(IDirectSoundBuffer_SetCurrentPosition(s->buffer, 0)) &&
           SUCCEEDED(IDirectSoundBuffer_Play(s->buffer, 0, 0, DSBPLAY_LOOPING));
}

bool render_tick(Audio *s, bool eligible, bool down, POINT point, uint64_t ms) {
    bool want = stroke_tick(&s->stroke, eligible, down, point.x, point.y, ms);
    if (want == s->playing) return true;
    if (want ? !play(s) : FAILED(IDirectSoundBuffer_Stop(s->buffer))) return false;
    s->playing = want;
    return true;
}
