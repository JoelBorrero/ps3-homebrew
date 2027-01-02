/* See sound.h. */
#include "sound.h"

#include <stdio.h>
#include <string.h>

#include "main.h"

#define SAMPLES 512             /* in one call of audio() */
#define VOICES 8
#define SOUNDS 16

static struct {
    const int16_t *samples;
    uint32_t count;
    int volume;
} sounds[SOUNDS];

bool sound_quiet;

/* These and sound_quiet change only while the device is locked. */
static struct {
    int tune;
    uint32_t at;                /* the samples taken of it */
    bool round;                 /* it starts again at its end */
    bool stopped;
    struct {
        int sound;              /* SOUND_NONE: silent */
        uint32_t at;
    } voices[VOICES];
    int next;
    bool cut;                   /* the next sample does not follow the last one */
    int32_t last, tail;         /* the tune's last sample; what is left of the step at a cut, which fades so that it is no click */
} music;
static SDL_AudioDeviceID device;
static const char *quiet_name;

static uint32_t little(const uint8_t *p, int bytes)
{
    uint32_t v = 0;
    for (int i = bytes; i-- > 0;)
        v = v << 8 | p[i];
    return v;
}

/* The files are synth.c's: a head of 44 bytes, then the samples, little-endian as the Switch this is built for. */
static void load(int i, const sound_file_t *file)
{
    size_t size;
    const uint8_t *d = read_file("audio", file->name, ".wav", &size);
    if (size <= 44 || memcmp(d, "RIFF", 4) || memcmp(d + 36, "data", 4) || little(d + 24, 4) != SOUND_RATE || little(d + 40, 4) != size - 44)
        fail("not a sound:", file->name);
    sounds[i].samples = (const int16_t *)(d + 44);
    sounds[i].count = (uint32_t)(size - 44) / 2;
    sounds[i].volume = file->volume;
}

static int32_t sample(int sound, uint32_t at)
{
    return sounds[sound].samples[at] * sounds[sound].volume / 256;
}

static void audio(void *user, Uint8 *stream, int len)
{
    (void)user;
    int16_t *out = (int16_t *)stream;
    for (int i = 0; i < len / 2; i++) {
        int32_t v = 0;
        if (music.tune != SOUND_NONE && !music.stopped) {
            if (music.round && music.at >= sounds[music.tune].count)
                music.at = 0;
            if (music.at < sounds[music.tune].count) {
                if (!sound_quiet)
                    v = sample(music.tune, music.at);
                music.at++;
            }
        }
        if (music.cut) {
            music.tail = music.last - v;
            music.cut = false;
        }
        v += music.tail;
        music.tail = music.tail * 63 / 64;
        music.last = v;
        for (int k = 0; k < VOICES; k++) {
            if (music.voices[k].sound == SOUND_NONE)
                continue;
            if (music.voices[k].at >= sounds[music.voices[k].sound].count)
                music.voices[k].sound = SOUND_NONE;
            else
                v += sample(music.voices[k].sound, music.voices[k].at++);
        }
        out[i] = (int16_t)(v > 32767 ? 32767 : v < -32768 ? -32768 : v);
    }
}

void sound_open(const sound_file_t *files, int n, const char *quiet_file)
{
    if (n > SOUNDS)
        fail("too many", "sounds");
    for (int i = 0; i < n; i++)
        load(i, &files[i]);
    music.tune = SOUND_NONE;
    for (int k = 0; k < VOICES; k++)
        music.voices[k].sound = SOUND_NONE;
    quiet_name = quiet_file;
    FILE *f = fopen(quiet_name, "rb");
    sound_quiet = f != NULL;
    if (f)
        fclose(f);
    const SDL_AudioSpec want = {.freq = SOUND_RATE, .format = AUDIO_S16LSB, .channels = 1, .samples = SAMPLES, .callback = audio};
    device = SDL_OpenAudioDevice(NULL, 0, &want, NULL, 0);
    if (device)
        SDL_PauseAudioDevice(device, 0);
}

void sound_close(void)
{
    if (device)
        SDL_CloseAudioDevice(device);
}

void sound_play(int sound)
{
    SDL_LockAudioDevice(device);
    music.voices[music.next].sound = sound;
    music.voices[music.next].at = 0;
    music.next = (music.next + 1) % VOICES;
    SDL_UnlockAudioDevice(device);
}

void sound_tune(int tune, bool round)
{
    SDL_LockAudioDevice(device);
    if (music.tune != tune || !round || !music.round)
        music.at = 0;
    music.tune = tune;
    music.round = round;
    music.stopped = false;
    music.cut = true;
    SDL_UnlockAudioDevice(device);
}

void sound_last_time(void)
{
    SDL_LockAudioDevice(device);
    music.round = false;
    SDL_UnlockAudioDevice(device);
}

void sound_stop(bool on)
{
    SDL_LockAudioDevice(device);
    music.stopped = on;
    music.cut = true;
    SDL_UnlockAudioDevice(device);
}

void sound_turn_music(void)
{
    SDL_LockAudioDevice(device);
    sound_quiet = !sound_quiet;
    music.cut = true;
    SDL_UnlockAudioDevice(device);
    if (!sound_quiet) {
        remove(quiet_name);
        return;
    }
    FILE *f = fopen(quiet_name, "wb");
    if (f) {
        fputc('1', f);
        fclose(f);
    }
}
