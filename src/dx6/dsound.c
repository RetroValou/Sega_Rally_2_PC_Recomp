/* dsound.c — DirectSound as the game uses it (M5; docs/game/musashi.md §
 * Audio): MGSound's effects and streams, and the music patch's tracks
 * (MGAudio's .sr2 code plays music\trackNN.wav from a buffer of its own).
 * IDirectSound and IDirectSoundBuffer with a software mixer on src/hal's
 * audio stream; no 3D sound (the game makes none).
 *
 * A secondary buffer is guest memory the game Locks and writes, as on
 * Windows; the mixer (the platform's audio thread) reads it at the buffer's
 * frequency, volume and pan and moves its play cursor in real time, so a
 * stream fed by watching GetCurrentPosition keeps being fed. The primary
 * buffer is only its format: everything is mixed at HAL_AUDIO_RATE. One
 * mutex covers the buffers between the mixer and the methods.
 *
 * In a test run DirectSoundCreate keeps failing as in the oracle (its Wine
 * prefix has no audio driver: platform/common/shims.c), so this is
 * registered only when the game is played (main.c).
 *
 * Derived from pcrecomp's runtime/win32hle/dsound.c (MIT, commit
 * 944e296f; THIRD_PARTY.md): the same mixer and buffer methods, on src/hal
 * instead of SDL2, and a QueryInterface that answers only the interfaces it
 * has (MGSound asks a buffer for IKsPropertySet). */
#include <math.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "win32hle.h"
#include "hal.h"

#define DS_OK 0u
#define E_NOINTERFACE 0x80004002u
#define DSERR_INVALIDPARAM 0x80070057u
#define DSERR_NODRIVER 0x88780078u
#define DSERR_INVALIDCALL 0x88780032u
#define DSERR_PRIOLEVELNEEDED 0x88780046u
#define DSBCAPS_PRIMARYBUFFER 0x00000001u
#define DSBPLAY_LOOPING 0x00000001u
#define DSBSTATUS_PLAYING 0x00000001u
#define DSBSTATUS_LOOPING 0x00000004u

typedef struct {
    uint8_t *data;              /* the samples, guest memory */
    int *data_refs;             /* shared with duplicates */
    uint32_t bytes, flags;
    int channels, bits, rate, block;
    int playing, looping, primary;
    double pos;                 /* the play cursor, in frames */
    int volume, pan;            /* hundredths of a dB; -10000..10000 */
    float gl, gr;
} dsbuf;

static pthread_mutex_t mix_lock = PTHREAD_MUTEX_INITIALIZER;
#define MAX_BUFS 256
static dsbuf *bufs[MAX_BUFS];
static int audio_ok = -1;

static void seen(const char *what)
{
    static const char *logged[64];
    for (int i = 0; i < 64; i++) {
        if (logged[i] == what)
            return;
        if (!logged[i]) {
            logged[i] = what;
            fprintf(stderr, "[dsound] %s\n", what);
            return;
        }
    }
}

static void gains(dsbuf *b)
{
    float v = b->volume <= -10000 ? 0.0f : powf(10.0f, (float)b->volume / 2000.0f);
    float l = 1.0f, r = 1.0f;
    if (b->pan < 0)
        r = b->pan <= -10000 ? 0.0f : powf(10.0f, (float)b->pan / 2000.0f);
    if (b->pan > 0)
        l = b->pan >= 10000 ? 0.0f : powf(10.0f, (float)-b->pan / 2000.0f);
    b->gl = v * l, b->gr = v * r;
}

static float sample(const dsbuf *b, uint32_t frame, int ch)
{
    const uint8_t *p = b->data + (size_t)frame * (uint32_t)b->block + (b->channels > 1 ? (size_t)ch * (uint32_t)(b->bits / 8) : 0);
    if (b->bits == 16) {
        int16_t v;
        memcpy(&v, p, 2);
        return (float)v / 32768.0f;
    }
    return ((float)*p - 128.0f) / 128.0f;
}

/* the platform's audio thread: every playing buffer, summed */
static void mix(int16_t *out, int frames)
{
    static float acc[2 * 4096];
    if (frames > 4096)
        frames = 4096;
    memset(acc, 0, sizeof(float) * 2 * (size_t)frames);
    pthread_mutex_lock(&mix_lock);
    for (int i = 0; i < MAX_BUFS; i++) {
        dsbuf *b = bufs[i];
        if (!b || !b->playing || b->primary || !b->block)
            continue;
        uint32_t nframes = b->bytes / (uint32_t)b->block;
        double step = (double)b->rate / HAL_AUDIO_RATE;
        for (int f = 0; f < frames && b->playing; f++) {
            uint32_t at = (uint32_t)b->pos;
            if (at >= nframes) {
                if (b->looping) {
                    b->pos -= nframes;
                    at = (uint32_t)b->pos;
                    if (at >= nframes)
                        b->pos = 0, at = 0;
                } else {
                    b->playing = 0, b->pos = 0;
                    break;
                }
            }
            float l = sample(b, at, 0), r = b->channels > 1 ? sample(b, at, 1) : l;
            acc[2 * f] += l * b->gl;
            acc[2 * f + 1] += r * b->gr;
            b->pos += step;
        }
    }
    pthread_mutex_unlock(&mix_lock);
    for (int k = 0; k < 2 * frames; k++) {
        float v = acc[k] * 32767.0f;
        out[k] = (int16_t)(v > 32767.0f ? 32767 : v < -32768.0f ? -32768 : v);
    }
}

static int audio_open(void)
{
    if (audio_ok < 0)
        audio_ok = hal_audio_open(mix) == 0;
    return audio_ok;
}

/* the object: vtable, references, then the buffer's slot */
#define SLOT(self) MEM32((self) + 8)
static dsbuf *buf_of(uint32_t self)
{
    uint32_t i = SLOT(self);
    return i < MAX_BUFS ? bufs[i] : NULL;
}

static uint32_t vt_ds, vt_buf;
static uint32_t new_buffer(dsbuf *b)
{
    pthread_mutex_lock(&mix_lock);
    int slot = -1;
    for (int i = 0; i < MAX_BUFS && slot < 0; i++)
        if (!bufs[i])
            slot = i;
    if (slot >= 0)
        bufs[slot] = b;
    pthread_mutex_unlock(&mix_lock);
    if (slot < 0)
        return 0;
    uint32_t o = hle_com_new(vt_buf, 12);
    SLOT(o) = (uint32_t)slot;
    return o;
}

/* IUnknown and the object's own interface; anything else (IKsPropertySet,
 * IDirectSound3DBuffer) is not there. IIDs by their first dword. */
static void query(uint32_t own)
{
    uint32_t self = A32(0), iid = A32(1), out = A32(2);
    uint32_t first = iid ? MEM32(iid) : 0;
    int yes = first == 0 || first == own;
    if (!yes) {
        static uint32_t told[16];
        for (int i = 0; i < 16; i++) {
            if (told[i] == first)
                break;
            if (!told[i]) {
                told[i] = first;
                fprintf(stderr, "[dsound] QueryInterface {%08x...}: no such interface\n", first);
                break;
            }
        }
    }
    if (out)
        MEM32(out) = yes ? self : 0;
    if (yes)
        MEM32(self + 4)++;
    RET(yes ? DS_OK : E_NOINTERFACE, 3);
}
static void d_QueryInterface(void) { query(0x279afa83u); }   /* IID_IDirectSound */
static void b_QueryInterface(void) { query(0x279afa85u); }   /* IID_IDirectSoundBuffer */

/* ---- IDirectSoundBuffer ---- */
static void b_Release(void)
{
    uint32_t self = A32(0), n = --MEM32(self + 4);
    if (!n) {
        pthread_mutex_lock(&mix_lock);
        dsbuf *b = buf_of(self);
        if (SLOT(self) < MAX_BUFS)
            bufs[SLOT(self)] = NULL;
        pthread_mutex_unlock(&mix_lock);
        if (b) {
            if (--*b->data_refs == 0) {
                hle_free(b->data);
                free(b->data_refs);
            }
            free(b);
        }
        hle_com_free(self);
    }
    RET(n, 1);
}
static void b_GetCaps(void)                              /* (this, &DSBCAPS) */
{
    dsbuf *b = buf_of(A32(0));
    uint32_t c = A32(1);
    if (!b || !c)
        RET(DSERR_INVALIDPARAM, 2);
    MEM32(c + 4) = b->flags | 0x8u;                      /* DSBCAPS_LOCSOFTWARE */
    MEM32(c + 8) = b->bytes, MEM32(c + 12) = 0, MEM32(c + 16) = 0;
    RET(DS_OK, 2);
}
static void b_GetCurrentPosition(void)                   /* (this, &play, &write) */
{
    dsbuf *b = buf_of(A32(0));
    if (!b)
        RET(DSERR_INVALIDPARAM, 3);
    pthread_mutex_lock(&mix_lock);
    uint32_t play = b->block ? (uint32_t)b->pos * (uint32_t)b->block : 0;
    uint32_t lead = b->block ? (uint32_t)(b->rate / 100) * (uint32_t)b->block : 0;   /* the write cursor 10 ms ahead */
    pthread_mutex_unlock(&mix_lock);
    if (b->bytes)
        play %= b->bytes;
    if (A32(1))
        MEM32(A32(1)) = play;
    if (A32(2))
        MEM32(A32(2)) = b->bytes ? (play + (b->playing ? lead : 0)) % b->bytes : 0;
    RET(DS_OK, 3);
}
static void b_GetFormat(void)                            /* (this, &wfx, size, &written) */
{
    dsbuf *b = buf_of(A32(0));
    uint32_t w = A32(1);
    if (!b)
        RET(DSERR_INVALIDPARAM, 4);
    if (w && A32(2) >= 16) {
        MEM16(w) = 1, MEM16(w + 2) = (uint16_t)b->channels, MEM32(w + 4) = (uint32_t)b->rate;
        MEM32(w + 8) = (uint32_t)(b->rate * b->block), MEM16(w + 12) = (uint16_t)b->block, MEM16(w + 14) = (uint16_t)b->bits;
        if (A32(2) >= 18)
            MEM16(w + 16) = 0;
    }
    if (A32(3))
        MEM32(A32(3)) = 18;
    RET(DS_OK, 4);
}
static void b_GetVolume(void)
{
    dsbuf *b = buf_of(A32(0));
    if (A32(1) && b)
        MEM32(A32(1)) = (uint32_t)b->volume;
    RET(b ? DS_OK : DSERR_INVALIDPARAM, 2);
}
static void b_GetPan(void)
{
    dsbuf *b = buf_of(A32(0));
    if (A32(1) && b)
        MEM32(A32(1)) = (uint32_t)b->pan;
    RET(b ? DS_OK : DSERR_INVALIDPARAM, 2);
}
static void b_GetFrequency(void)
{
    dsbuf *b = buf_of(A32(0));
    if (A32(1) && b)
        MEM32(A32(1)) = (uint32_t)b->rate;
    RET(b ? DS_OK : DSERR_INVALIDPARAM, 2);
}
static void b_GetStatus(void)
{
    dsbuf *b = buf_of(A32(0));
    if (A32(1) && b)
        MEM32(A32(1)) = (b->playing ? DSBSTATUS_PLAYING : 0u) | (b->playing && b->looping ? DSBSTATUS_LOOPING : 0u);
    RET(b ? DS_OK : DSERR_INVALIDPARAM, 2);
}
static void b_Initialize(void) { RET(DSERR_INVALIDCALL, 3); }   /* made initialized */
static void b_Lock(void)                                 /* (this, offset, bytes, &p1, &n1, &p2, &n2, flags) */
{
    dsbuf *b = buf_of(A32(0));
    if (!b || b->primary)
        RET(b ? DSERR_PRIOLEVELNEEDED : DSERR_INVALIDPARAM, 8);
    uint32_t off = A32(1), n = A32(2), fl = A32(7);
    if (fl & 2u)                                         /* DSBLOCK_ENTIREBUFFER */
        off = 0, n = b->bytes;
    else if (fl & 1u) {                                  /* DSBLOCK_FROMWRITECURSOR */
        pthread_mutex_lock(&mix_lock);
        off = b->block && b->bytes ? ((uint32_t)b->pos * (uint32_t)b->block + (uint32_t)(b->rate / 100) * (uint32_t)b->block) % b->bytes : 0;
        pthread_mutex_unlock(&mix_lock);
    }
    if (off >= b->bytes || n > b->bytes)
        RET(DSERR_INVALIDPARAM, 8);
    uint32_t n1 = off + n <= b->bytes ? n : b->bytes - off;
    if (A32(3))
        MEM32(A32(3)) = hle_va(b->data + off);
    if (A32(4))
        MEM32(A32(4)) = n1;
    if (A32(5))
        MEM32(A32(5)) = n1 < n ? hle_va(b->data) : 0;
    if (A32(6))
        MEM32(A32(6)) = n - n1;
    RET(DS_OK, 8);
}
static void b_Unlock(void) { RET(DS_OK, 5); }            /* the memory is the buffer */
static void b_Play(void)                                 /* (this, reserved, priority, flags) */
{
    dsbuf *b = buf_of(A32(0));
    if (!b)
        RET(DSERR_INVALIDPARAM, 4);
    pthread_mutex_lock(&mix_lock);
    b->playing = 1, b->looping = (A32(3) & DSBPLAY_LOOPING) != 0;
    pthread_mutex_unlock(&mix_lock);
    RET(DS_OK, 4);
}
static void b_SetCurrentPosition(void)
{
    dsbuf *b = buf_of(A32(0));
    if (!b || !b->block)
        RET(DSERR_INVALIDPARAM, 2);
    pthread_mutex_lock(&mix_lock);
    b->pos = (double)((A32(1) % (b->bytes ? b->bytes : 1)) / (uint32_t)b->block);
    pthread_mutex_unlock(&mix_lock);
    RET(DS_OK, 2);
}
static void b_SetFormat(void)                            /* the primary's: the mix is at HAL_AUDIO_RATE anyway */
{
    dsbuf *b = buf_of(A32(0));
    uint32_t w = A32(1);
    if (b && w)
        b->channels = MEM16(w + 2), b->rate = (int)MEM32(w + 4), b->bits = MEM16(w + 14), b->block = MEM16(w + 12);
    RET(DS_OK, 2);
}
static void b_SetVolume(void)
{
    dsbuf *b = buf_of(A32(0));
    if (!b)
        RET(DSERR_INVALIDPARAM, 2);
    pthread_mutex_lock(&mix_lock);
    b->volume = (int)A32(1);
    gains(b);
    pthread_mutex_unlock(&mix_lock);
    RET(DS_OK, 2);
}
static void b_SetPan(void)
{
    dsbuf *b = buf_of(A32(0));
    if (!b)
        RET(DSERR_INVALIDPARAM, 2);
    pthread_mutex_lock(&mix_lock);
    b->pan = (int)A32(1);
    gains(b);
    pthread_mutex_unlock(&mix_lock);
    RET(DS_OK, 2);
}
static void b_SetFrequency(void)
{
    dsbuf *b = buf_of(A32(0));
    if (!b)
        RET(DSERR_INVALIDPARAM, 2);
    pthread_mutex_lock(&mix_lock);
    if (A32(1))
        b->rate = (int)A32(1);
    pthread_mutex_unlock(&mix_lock);
    RET(DS_OK, 2);
}
static void b_Stop(void)
{
    dsbuf *b = buf_of(A32(0));
    if (!b)
        RET(DSERR_INVALIDPARAM, 1);
    pthread_mutex_lock(&mix_lock);
    b->playing = 0;
    pthread_mutex_unlock(&mix_lock);
    RET(DS_OK, 1);
}
static void b_Restore(void) { RET(DS_OK, 1); }

/* ---- IDirectSound ---- */
static void d_Release(void)
{
    uint32_t self = A32(0), n = --MEM32(self + 4);
    if (!n)
        hle_com_free(self);
    RET(n, 1);
}
static void d_CreateSoundBuffer(void)                    /* (this, &DSBUFFERDESC, &out, outer) */
{
    uint32_t d = A32(1), out = A32(2);
    if (!d || !out)
        RET(DSERR_INVALIDPARAM, 4);
    uint32_t flags = MEM32(d + 4), bytes = MEM32(d + 8), wfx = MEM32(d + 16);
    dsbuf *b = calloc(1, sizeof *b);
    if (!b)
        RET(DSERR_INVALIDPARAM, 4);
    b->flags = flags, b->primary = (flags & DSBCAPS_PRIMARYBUFFER) != 0;
    b->channels = 2, b->bits = 16, b->rate = 22050, b->block = 4;
    if (wfx) {
        b->channels = MEM16(wfx + 2), b->rate = (int)MEM32(wfx + 4), b->block = MEM16(wfx + 12), b->bits = MEM16(wfx + 14);
        if (MEM16(wfx) != 1 || (b->bits != 8 && b->bits != 16) || b->channels < 1 || b->channels > 2) {
            fprintf(stderr, "[dsound] buffer format tag %u, %d bits, %d channels: not PCM this mixer plays\n", MEM16(wfx),
                    b->bits, b->channels);
            free(b);
            RET(DSERR_INVALIDPARAM, 4);
        }
    }
    if (b->primary)
        bytes = 4096 * 4;
    b->bytes = bytes;
    b->data = hle_alloc(bytes ? bytes : 4);
    if (b->bits == 8)
        memset(b->data, 128, bytes);
    b->data_refs = malloc(sizeof(int));
    *b->data_refs = 1;
    gains(b);
    uint32_t o = new_buffer(b);
    if (!o) {
        hle_free(b->data);
        free(b->data_refs);
        free(b);
        RET(DSERR_INVALIDPARAM, 4);
    }
    MEM32(out) = o;
    RET(DS_OK, 4);
}
static void d_GetCaps(void)                              /* (this, &DSCAPS) */
{
    uint32_t c = A32(1);
    if (c) {
        uint32_t size = MEM32(c);
        memset(hle_ptr(c + 4), 0, size > 4 ? size - 4 : 0);
        MEM32(c + 4) = 0x0f5fu;                          /* primary and secondary, 8/16-bit, mono/stereo, continuous rate */
        MEM32(c + 8) = 100, MEM32(c + 12) = 100000;      /* the secondaries' rates */
        MEM32(c + 16) = 1;                               /* primary buffers */
        MEM32(c + 20) = 64, MEM32(c + 24) = 64, MEM32(c + 28) = 64;
        MEM32(c + 32) = 64, MEM32(c + 36) = 64, MEM32(c + 40) = 64;
    }
    RET(DS_OK, 2);
}
static void d_DuplicateSoundBuffer(void)                 /* (this, original, &out) */
{
    dsbuf *src = buf_of(A32(1));
    if (!src || !A32(2))
        RET(DSERR_INVALIDPARAM, 3);
    dsbuf *b = malloc(sizeof *b);
    if (!b)
        RET(DSERR_INVALIDPARAM, 3);
    pthread_mutex_lock(&mix_lock);
    *b = *src;
    (*b->data_refs)++;
    pthread_mutex_unlock(&mix_lock);
    b->playing = 0, b->pos = 0;
    uint32_t o = new_buffer(b);
    MEM32(A32(2)) = o;
    RET(o ? DS_OK : DSERR_INVALIDPARAM, 3);
}
static void d_SetCooperativeLevel(void) { RET(DS_OK, 3); }
static void d_Compact(void) { RET(DS_OK, 1); }
static void d_GetSpeakerConfig(void)
{
    if (A32(1))
        MEM32(A32(1)) = 4;                               /* DSSPEAKER_STEREO */
    RET(DS_OK, 2);
}
static void d_SetSpeakerConfig(void) { RET(DS_OK, 2); }
static void d_Initialize(void) { RET(DS_OK, 2); }

static void vtables(void)
{
    if (vt_ds)
        return;
    static const win32hle_shim ds[] = {
        { "IDirectSound::QueryInterface", d_QueryInterface }, { "IDirectSound::AddRef", hle_com_AddRef },
        { "IDirectSound::Release", d_Release }, { "IDirectSound::CreateSoundBuffer", d_CreateSoundBuffer },
        { "IDirectSound::GetCaps", d_GetCaps }, { "IDirectSound::DuplicateSoundBuffer", d_DuplicateSoundBuffer },
        { "IDirectSound::SetCooperativeLevel", d_SetCooperativeLevel }, { "IDirectSound::Compact", d_Compact },
        { "IDirectSound::GetSpeakerConfig", d_GetSpeakerConfig }, { "IDirectSound::SetSpeakerConfig", d_SetSpeakerConfig },
        { "IDirectSound::Initialize", d_Initialize }, { NULL, NULL },
    };
    static const win32hle_shim buf[] = {
        { "IDirectSoundBuffer::QueryInterface", b_QueryInterface }, { "IDirectSoundBuffer::AddRef", hle_com_AddRef },
        { "IDirectSoundBuffer::Release", b_Release }, { "IDirectSoundBuffer::GetCaps", b_GetCaps },
        { "IDirectSoundBuffer::GetCurrentPosition", b_GetCurrentPosition }, { "IDirectSoundBuffer::GetFormat", b_GetFormat },
        { "IDirectSoundBuffer::GetVolume", b_GetVolume }, { "IDirectSoundBuffer::GetPan", b_GetPan },
        { "IDirectSoundBuffer::GetFrequency", b_GetFrequency }, { "IDirectSoundBuffer::GetStatus", b_GetStatus },
        { "IDirectSoundBuffer::Initialize", b_Initialize }, { "IDirectSoundBuffer::Lock", b_Lock },
        { "IDirectSoundBuffer::Play", b_Play }, { "IDirectSoundBuffer::SetCurrentPosition", b_SetCurrentPosition },
        { "IDirectSoundBuffer::SetFormat", b_SetFormat }, { "IDirectSoundBuffer::SetVolume", b_SetVolume },
        { "IDirectSoundBuffer::SetPan", b_SetPan }, { "IDirectSoundBuffer::SetFrequency", b_SetFrequency },
        { "IDirectSoundBuffer::Stop", b_Stop }, { "IDirectSoundBuffer::Unlock", b_Unlock },
        { "IDirectSoundBuffer::Restore", b_Restore }, { NULL, NULL },
    };
    vt_ds = hle_com_vtable(ds);
    vt_buf = hle_com_vtable(buf);
}

static void DirectSoundCreate(void)                      /* (guid, &out, outer) */
{
    vtables();
    if (!A32(1))
        RET(DSERR_INVALIDPARAM, 3);
    if (!audio_open()) {
        seen("DirectSoundCreate: no audio device, the game runs silent");
        MEM32(A32(1)) = 0;
        RET(DSERR_NODRIVER, 3);
    }
    seen("DirectSoundCreate");
    MEM32(A32(1)) = hle_com_new(vt_ds, 12);
    RET(DS_OK, 3);
}

static const win32hle_shim dsound_exports[] = {
    { "dsound.dll#1", DirectSoundCreate },
    { "DirectSoundCreate", DirectSoundCreate },
    { NULL, NULL },
};

/* registered before platform/common/shims.c's failing DirectSoundCreate,
 * only when the game is played (the first registration of a name wins) */
void dsound_register(void)
{
    win32hle_register(dsound_exports);
}
