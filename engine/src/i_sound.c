// Sound effects and music for the mixer in fdmix.c.
//
// Sound effects come from sounds.fda (tools/FDA1.md) as 8-bit unsigned samples.
// The RSP reads them where they are in memory. A sound starts when its first
// samples are there, and the rest follows while it plays. Its memory is only
// given back once the RSP is done with it.
//
// Submitted MIDI is precompiled into MID64 and a compact, generated SF64 bank.

#include <ctype.h>
#include <stdlib.h>
#include <string.h>

#include "doomdef.h"
#include "doomstat.h"
#include "i_sound.h"
#include "i_system.h"
#include "sounds.h"
#include "w_wad.h"
#include "z_zone.h"

#include "n64_config.h"

// NOTE: Doom headers before <rdk.h>; see i_video.c.
#include <rdk.h>
#include <mid64.h>
#include <sf64.h>
#include <sf64_synth.h>
#include "fdbank.h"
#include "fdmix.h"
#include "fdindex.h"

extern int fd_mode, fd_pads;

#define OUTPUT_RATE       22050
#define SFX_MAX_RATE      51200   // DSBRSSIT is 44.1 kHz before pitch variation
#define NUM_SFX_CHANNELS  8

// Polyphony for the music synth. Its voices live in mixer channels above the
// sound effects, and the synth steals its own quietest voice when full.
#ifndef MUSIC_VOICES
#define MUSIC_VOICES      12
#endif

// m_misc.c's defaults table takes the address of this unconditionally, so it
// has to exist even though there is no sound server on a console.
char *sndserver_filename = "";

typedef struct
{
    void       *mem;        // in the zone, which clears this when it needs room
    uint8_t    *data;       // the samples in it
    int         loaded;     // so many bytes are there or on their way
    uint64_t    ticket;     // the last of them
    unsigned    block;      // last block of sound that contains it
} sfxcache_t;

typedef struct
{
    waveform_t  wave;
    sfxcache_t *sfx;
    int         gen;        // bumped per play, so stale handles do not match
    float       rate;       // samples per second as they are, and as played
    float       freq;
    float       gain, pan;
    boolean     fresh;      // not heard yet
} channel_t;

static sf64_bank_t   *music_bank;
static sf64_synth_t  *music_synth;
static mid64player_t *music_player;
static int            music_volume = 127;

static sfxcache_t sfxcache[NUMSFX];
static channel_t  channels[NUM_SFX_CHANNELS];
static boolean    sound_ready;
static int        next_channel;

//
// Handles pack a channel index and a generation counter, so a handle left over
// from a finished sound cannot be mistaken for the one now on that channel.
//
#define HANDLE_MAKE(ch, gen)  (((gen) << 4) | (ch))
#define HANDLE_CH(h)          ((h) & 15)
#define HANDLE_GEN(h)         ((h) >> 4)

static boolean handle_valid(int handle, int *out_ch)
{
    if (!sound_ready || handle < 0)
        return false;

    int ch = HANDLE_CH(handle);

    if (ch >= NUM_SFX_CHANNELS)
        return false;

    if (channels[ch].gen != HANDLE_GEN(handle))
        return false;

    *out_ch = ch;
    return true;
}

enum { OVERREAD=64, CHUNK=4096 };

// A sound that is ready to load, or is in memory already. It stays there until
// release.
static sfxcache_t *get_sfx(int id, const fd_sound_t **what)
{
    if (id < 0 || id >= NUMSFX)
        return NULL;

    const fd_sound_t *w = *what = fd_sounds + id;

    if (!w->length)
        return NULL;                    // this campaign does not have it

    // Sounds with the same samples share them.
    sfxcache_t *sfx = &sfxcache[w->same];

    if (sfx->mem) {
        Z_ChangeTag(sfx->mem, PU_STATIC);
    } else {
        // Whole cache lines, which the CPU never looks at
        const int size = (w->length + OVERREAD + 15) & ~15;
        sfx->data = Z_Malloc(size, PU_STATIC, &sfx->mem);
        sfx->loaded = 0;
        sfx->ticket = 0;
        data_cache_hit_invalidate(sfx->data, size);
    }
    return sfx;
}

// Have the next so many bytes of a sound on their way, in small portions: walls
// and monsters come through the same queue.
static void load_to(sfxcache_t *sfx, const fd_sound_t *w, int to)
{
    const int size = (w->length + 16 + 15) & ~15;     // with its tail
    if (to > size) to = size;
    while (sfx->loaded < to) {
        const int n = size - sfx->loaded < CHUNK ? size - sfx->loaded : CHUNK;
        sfx->ticket = dma_read_async(sfx->data + sfx->loaded, w->rom + sfx->loaded, n);
        sfx->loaded += n;
    }
}

// Before the next blocks are mixed: their samples must be there.
static void feed(void)
{
    for (int i = 0; i < NUM_SFX_CHANNELS; ++i) {
        channel_t *c = &channels[i];
        if (!c->sfx) continue;
        const fd_sound_t *w = c->wave.ctx;
        // The mixer makes up to three blocks at a time.
        const int need = fdmix_position(i) + (int)(3 * 512 * c->freq / OUTPUT_RATE) + OVERREAD;
        if (c->sfx->loaded < need) {
            load_to(c->sfx, w, need);
            dma_wait_finished(c->sfx->ticket);
        } else if (c->fresh) dma_wait_finished(c->sfx->ticket);
        // One portion ahead
        load_to(c->sfx, w, need + CHUNK);
    }
}

// Eight effects can play at once, but together they get no louder than the
// three loudest of them. More than that would not fit next to the music.
static void balance(void)
{
    float all[2] = {0,0}, most[2] = {0,0}, top[3] = {0,0,0};
    int first[3] = {-1,-1,-1}, n = 0;
    for (int i = 0; i < NUM_SFX_CHANNELS; ++i) {
        const channel_t *c = &channels[i];
        if (!c->sfx || !mixer_ch_playing(i)) continue;
        n++;
        all[0] += c->gain * (1.0f - c->pan);
        all[1] += c->gain * c->pan;
        for (int j = 0; j < 3; ++j)
            if (c->gain > top[j]) {
                for (int k = 2; k > j; --k) top[k] = top[k-1], first[k] = first[k-1];
                top[j] = c->gain; first[j] = i;
                break;
            }
    }
    if (!n) return;
    float scale = 1.0f;
    if (n > 3) {
        for (int j = 0; j < 3; ++j)
            if (first[j] >= 0) {
                const channel_t *c = &channels[first[j]];
                most[0] += c->gain * (1.0f - c->pan);
                most[1] += c->gain * c->pan;
            }
        const float a = all[0] > all[1] ? all[0] : all[1], b = most[0] > most[1] ? most[0] : most[1];
        if (a > b && b > 0.0f) scale = b / a;
    }
    for (int i = 0; i < NUM_SFX_CHANNELS; ++i) {
        channel_t *c = &channels[i];
        if (!c->sfx) continue;
        const float gain = c->gain * scale;
        // A new channel defaults to unity on BOTH sides. The usual 128-sample
        // pan ramp would begin at that level (or the previous effect's gain),
        // clipping the first burst even when the requested level is safe.
        if (c->fresh)
            mixer_ch_set_vol_ramp(i, gain * (1.0f - c->pan), gain * c->pan, 0);
        else
            mixer_ch_set_vol_pan(i, gain, c->pan);
        c->fresh = false;
    }
}

// Samples of sounds that have stopped, but may still be read by the RSP.
static sfxcache_t *leaving[NUM_SFX_CHANNELS];

static void release(sfxcache_t *s)
{
    for (int i = 0; i < NUM_SFX_CHANNELS; ++i)
        if (channels[i].sfx == s) return;       // playing again
    dma_wait_finished(s->ticket);
    if (s->mem) {
        Z_ChangeTag(s->mem, PU_CACHE);
    }
}

static void release_done(void)
{
    for (int i = 0; i < NUM_SFX_CHANNELS; ++i) {
        sfxcache_t *s = leaving[i];
        if (s && fdmix_done(s->block)) {
            leaving[i] = NULL;
            release(s);
        }
    }
}

// The channel is done with its sound.
static void drop_sample(int ch)
{
    sfxcache_t *s = channels[ch].sfx;
    if (!s) return;
    channels[ch].sfx = NULL;
    if ((int)(fdmix_used(ch) - s->block) > 0) s->block = fdmix_used(ch);
    int slot = -1;
    for (int i = 0; i < NUM_SFX_CHANNELS; ++i) {
        if (leaving[i] == s) return;
        if (!leaving[i]) slot = i;
    }
    if (slot < 0) {
        slot = 0;
        fdmix_wait(leaving[0]->block);
        sfxcache_t *old = leaving[0];
        leaving[0] = NULL;
        release(old);
    }
    leaving[slot] = s;
}

void I_InitSound(void)
{
    if (sound_ready) return;
    // At 22.05 kHz the SDK recarves 4 x 448 samples into 3 x 512
    // (about 70 ms). A 60 ms request only yielded two usable blocks.
    audio_init(OUTPUT_RATE, AUDIO_INIT_LATENCY_MS(80));
    mixer_init(NUM_SFX_CHANNELS + MUSIC_VOICES);

    mixer_set_vol(N64_SFX_GAIN);

    sound_ready = true;

    debugf("[doom] sound: %d channels at %d Hz, RSP mixer, master gain %d%%\n",
           NUM_SFX_CHANNELS, OUTPUT_RATE, (int)(N64_SFX_GAIN * 100.0f));

    // Nothing in the engine calls I_InitMusic: the original platform layer's
    // version was an empty stub, so no call site was ever needed. Do it here,
    // after audio_init and mixer_init, which the synth depends on.
#if N64_MUSIC
    I_InitMusic();
#endif
}

void I_ShutdownSound(void)
{
    if (!sound_ready)
        return;

    I_ShutdownMusic();
    sound_ready = false;

    mixer_close();
    audio_close();
}

void I_SetChannels(void)
{
    // Channels are set up once in I_InitSound. A campaign brings its sounds.
    fd_sounds_open();
}

// fd_loop and the renderer's NetUpdate checkpoints call I_SubmitSound. The
// renderer calls I_IdleSound where it would otherwise wait for the RDP.
void I_UpdateSound(void)
{
}

// Sum CPU-side mixing costs across all service points within a frame.
uint32_t n64_audio_ticks;

static boolean music_silenced;
#if N64_MUSIC
static void music_push_volume(void);

// Silence the music while the game is paused or the menu is up, and bring it
// back on the way out. Doom only calls S_PauseSound for the pause key
// (g_game.c:709) and never for the menu, so the state is polled here rather
// than patching the engine. Expression is used, so the sequence keeps running
// underneath and resumes in place instead of restarting.
static void music_update_pause(void)
{
    if (!music_synth)
        return;

    // The options page keeps the score playing so its volume can be heard.
    extern int fd_options_open;
    boolean want = ((paused && !fd_options_open) || menuactive) ? true : false;

    if (want != music_silenced)
    {
        music_silenced = want;
        music_push_volume();
    }
}
#endif

static void submit_sound(int idle)
{
    if (!sound_ready)
        return;

#if N64_MUSIC
    music_update_pause();
#endif

    if (!audio_can_write())
        return;
    // One full block behind the one that is playing lasts for 23 ms or more.
    // Mixing the next one can wait for a moment when the CPU is free.
    if (!idle && audio_get_queued_buffers()>1)
        return;
    uint32_t t0 = TICKS_READ();

    // Fill the AI queue. The RSP mixes in parallel with rendering.
    balance();
    feed();
    mixer_try_play();

    for (int i = 0; i < NUM_SFX_CHANNELS; ++i)
        if (channels[i].sfx && !mixer_ch_playing(i)) drop_sample(i);
    release_done();
    n64_audio_ticks += TICKS_SINCE(t0);
}
void I_SubmitSound(void){submit_sound(0);}
void I_IdleSound(void){submit_sound(1);}

// The sounds are not in the WAD, and their number is all that is needed.
int I_GetSfxLumpNum(sfxinfo_t *sfx)
{
    return sfx - S_sfx;
}

// Doom's maximum sfx volume: S_AdjustSoundParams scales every sound from
// snd_SfxVolume, whose range is 0..15 (the Options slider). It is NOT the
// 0..127 the DOS build used -- getting this wrong scales every sound by 15/127
// and makes the whole game sound faint.
#define DOOM_MAX_VOL 15

//
// vol is 0..DOOM_MAX_VOL, sep is 0..255 with 128 centred, pitch is 128 for
// unshifted.
//
static void apply_params(int ch, int vol, int sep, int pitch)
{
    float gain = (float)vol / (float)DOOM_MAX_VOL;
    float pan  = (float)sep / 255.0f;

    if (gain < 0.0f) gain = 0.0f;
    if (gain > 1.0f) gain = 1.0f;
    if (pan  < 0.0f) pan  = 0.0f;
    if (pan  > 1.0f) pan  = 1.0f;

    // Simultaneous shots from several pads can start on the same mixer
    // sample. At 0.6 master gain, four centered full-scale voices sum to
    // 1.2 per side. Scale effects before RSP accumulation, leaving music
    // and stereo placement alone. Both initial and updated gains use this.
    if (fd_pads >= 3)
        gain *= fd_pads == 3 ? 0.875f : 0.75f;
    // The mixer hears of it in balance.
    channel_t *c = &channels[ch];
    c->gain = gain;
    c->pan = pan;

    float ratio = (float)pitch / 128.0f;

    if (ratio < 0.5f) ratio = 0.5f;
    if (ratio > 2.0f) ratio = 2.0f;

    c->freq = c->rate * ratio;

    if (c->freq > (float)SFX_MAX_RATE)
        c->freq = (float)SFX_MAX_RATE;

    mixer_ch_set_freq(ch, c->freq);
}

int I_StartSound(int id, int vol, int sep, int pitch, int priority)
{
    (void)priority;

    if (!sound_ready)
        return -1;

    // Prefer an idle channel; otherwise take the next in rotation, which is
    // the one that has been playing longest.
    int ch = -1;

    for (int i = 0; i < NUM_SFX_CHANNELS; i++)
    {
        if (!mixer_ch_playing(i))
        {
            ch = i;
            break;
        }
    }

    if (ch < 0)
    {
        ch = next_channel;
        next_channel = (next_channel + 1) % NUM_SFX_CHANNELS;
        mixer_ch_stop(ch);
    }

    drop_sample(ch);
    const fd_sound_t *what;
    sfxcache_t *sfx = get_sfx(id, &what);
    if (!sfx) return -1;
    channel_t *c = &channels[ch];

    c->sfx = sfx;
    c->gen = (c->gen + 1) & 0x7ff;

    if (c->gen == 0)
        c->gen = 1;

    c->rate           = (float)what->rate;
    c->fresh          = true;
    c->wave.name      = "doom-sfx";
    c->wave.bits      = 8;
    c->wave.channels  = 1;
    c->wave.frequency = c->rate;
    c->wave.len       = what->length;
    c->wave.loop_len  = 0;
    c->wave.mem       = sfx->data;
    c->wave.ctx       = (void *)what;

    mixer_ch_play(ch, &c->wave);
    apply_params(ch, vol, sep, pitch);
    load_to(sfx, what, (int)(3 * 512 * c->freq / OUTPUT_RATE) + OVERREAD);

    return HANDLE_MAKE(ch, c->gen);
}

void I_StopSound(int handle)
{
    int ch;

    if (handle_valid(handle, &ch)) {
        mixer_ch_stop(ch);
        drop_sample(ch);
    }
}

int I_SoundIsPlaying(int handle)
{
    int ch;

    if (!handle_valid(handle, &ch))
        return 0;

    return mixer_ch_playing(ch) ? 1 : 0;
}

void I_UpdateSoundParams(int handle, int vol, int sep, int pitch)
{
    int ch;

    if (handle_valid(handle, &ch))
        apply_params(ch, vol, sep, pitch);
}

//
// Music.
//
// tools/build-music.sh compiles the supplied MIDI lumps to MID64 sequences
// (a few KB) and the instrument bank to SF64, both living in the ROM
// filesystem. That is far smaller than pre-rendering audio would be, and the
// sequences loop seamlessly.
//

// Doom's music volume arrives as 0..15, the same as sound effects: the menu
// drives snd_MusicVolume over that range and S_SetMusicVolume only *validates*
// 0..127. d_main.c still carries the DOS original's "* 8" conversion, commented
// out, which is where the wider range came from.
//
#define DOOM_MAX_MUSIC_VOL 15

// Preserve each score's expression automation. A MIDI GM reset, CC121 or a
// track loop must not lift the pause gate or defeat the volume slider.
static uint8_t score_expression[16];
static const midi_target_ops_t *synth_ops;
static midi_target_ops_t gated_ops;

static int expression(int ch)
{
    return music_silenced ? 0 : (score_expression[ch] * music_volume + 63) / 127;
}

static void music_push_volume(void)
{
    if (music_synth)
        for (int ch = 0; ch < 16; ch++)
            sf64_synth_set_expression(music_synth, ch, expression(ch));
}

static void music_cc(midi_target_t *t, int ch, int cc, int value, int64_t now)
{
    if (cc == 11) {
        score_expression[ch] = value;
        value = expression(ch);
    }
    synth_ops->control_change(t, ch, cc, value, now);
    if (cc == 121) {
        score_expression[ch] = 127;
        sf64_synth_set_expression(music_synth, ch, expression(ch));
    }
}

// The score is kept to the sample and the mixer to every eighth, so the time of
// a note can lie a little before that of the last envelope step.
static int64_t music_time;
static int64_t music_process(midi_target_t *t, int64_t now)
{
    if (now < music_time) now = music_time;
    music_time = now;
    int64_t next = synth_ops->process(t, now);
    if (next != INT64_MAX) fdmix_again(next - now);
    return next;
}

static void music_reset(midi_target_t *t, int64_t now)
{
    music_time = now;
    synth_ops->reset(t, now);
    memset(score_expression, 127, sizeof(score_expression));
    music_push_volume();
}

static void music_gm_reset(midi_target_t *t, midi_system_t system, int64_t now)
{
    music_time = now;
    synth_ops->system_reset(t, system, now);
    memset(score_expression, 127, sizeof(score_expression));
    music_push_volume();
}

void I_InitMusic(void)
{
#if !N64_MUSIC
    return;
#else
    if (music_synth || !sound_ready) return;
    if (!dfs_rom_addr("/music/bank.sf64")) {
        debugf("[fd64] bank absent, running SFX only\n");
        return;
    }
    music_bank = fdbank_open("rom:/music/bank.sf64");

    if (!music_bank)
    {
        debugf("[doom] music: no instrument bank, music disabled\n");
        return;
    }

    music_synth = sf64_synth_create(music_bank);

    if (!music_synth) return;

    // Keep the SF64 target and forward the unmodified MIDI callbacks.
    midi_target_t *target = sf64_synth_midi_target(music_synth);
    synth_ops = target->ops;
    gated_ops = *synth_ops;
    gated_ops.control_change = music_cc;
    gated_ops.reset = music_reset;
    gated_ops.system_reset = music_gm_reset;
    gated_ops.process = music_process;
    target->ops = &gated_ops;
    memset(score_expression, 127, sizeof(score_expression));

    // GM1 assigns percussion to MIDI channel 10.
    sf64_synth_set_mode(music_synth, SF64_MODE_GM1);
    sf64_synth_set_channels(music_synth, NUM_SFX_CHANNELS, MUSIC_VOICES,
                            MIXER_PRIORITY_MUSIC);

    debugf("[doom] music: %d voices\n", MUSIC_VOICES);
#endif
}

void I_ShutdownMusic(void)
{
    I_UnRegisterSong(0);

    if (music_synth) { sf64_synth_close(music_synth); music_synth = NULL; }
    fdmix_wait(fdmix_last());
    fdbank_free();
}

void I_SetMusicVolume(int volume)
{
    // S_SetMusicVolume calls this twice, once with a bare 127; clamp to the
    // real range before scaling so that call lands at full volume.
    if (volume < 0)
        volume = 0;
    if (volume > DOOM_MAX_MUSIC_VOL)
        volume = DOOM_MAX_MUSIC_VOL;

    music_volume = volume * 127 / DOOM_MAX_MUSIC_VOL;
    music_push_volume();
}

void I_PauseSong(int handle)
{
    (void)handle;
    // Silence rather than stop, so the sequence keeps its position.
    music_silenced = true;
    music_push_volume();
}

void I_ResumeSong(int handle)
{
    (void)handle;
    music_silenced = false;
    music_push_volume();
}

// S_music holds the sequence name; the engine only hands us the cached lump
// pointer, so find the entry it belongs to.
int I_RegisterSong(void *data)
{
    for (int i = 1; i < NUMMUSIC; i++)
        if (S_music[i].data == data)
            return i;

    return 0;
}

void I_UnRegisterSong(int handle)
{
    (void)handle;

    if (music_player)
    {
        mid64player_close(music_player);
        music_player = NULL;
    }
}

void I_StopSong(int handle)
{
    (void)handle;

    if (music_player)
        mid64player_stop(music_player);
}

void I_PlaySong(int handle, int looping)
{
    if (!music_synth || handle <= 0 || handle >= NUMMUSIC)
        return;

    I_UnRegisterSong(handle);

    // Each mount has its own score. Phase 1 contains an original episode 4,
    // even though the underlying classic engine aliases it to earlier tracks.
    char path[64];
    const char *name = S_music[handle].name;
    if (handle == mus_introa && fd_mode == 0) name = "intro";
    if (fd_mode == 0 && gameepisode == 4 && gamemap >= 1 && gamemap <= 9
        && handle >= mus_e1m1 && handle <= mus_e3m9)
        snprintf(path, sizeof(path), "rom:/music/0/D_E4M%d.mid64", gamemap);
    else
        snprintf(path, sizeof(path), "rom:/music/%d/D_%s.mid64", fd_mode, name);
    for (char *p = strrchr(path, '/') + 1; *p && *p != '.'; p++)
        *p = toupper((unsigned char)*p);
    if (!dfs_rom_addr(path+4)) {
        debugf("[fd64] no score for %s\n",path);
        return;
    }

    music_player = mid64player_load(path);

    if (!music_player)
    {
        debugf("[doom] music: %s missing\n", path);
        return;
    }

    // The previous song has stopped, but the RSP may not have reached its end.
    fdmix_wait(fdmix_last());
    fdbank_load(music_player);
    mid64player_set_loop(music_player, looping ? true : false);
    mid64player_play(music_player, sf64_synth_midi_target(music_synth));
}

// Call while old zone data still exists and before restoring the game globals.
// Keep the hardware queues, bank and voice allocator across mounts.
void fd_audio_reset(void)
{
    if (!sound_ready) return;
    I_UnRegisterSong(0);
    for (int i=0; i<NUM_SFX_CHANNELS; ++i) {
        mixer_ch_stop(i);
        drop_sample(i);
    }
    for (int i=NUM_SFX_CHANNELS; i<NUM_SFX_CHANNELS + MUSIC_VOICES; ++i)
        mixer_ch_stop(i);
    fdmix_wait(fdmix_last());
    fdbank_free();
    release_done();
    memset(channels, 0, sizeof(channels));
    memset(sfxcache, 0, sizeof(sfxcache));
    for (int i=1; i<NUMSFX; ++i) {
        S_sfx[i].data = NULL;
        S_sfx[i].lumpnum = -1;
    }
    for (int i=1; i<NUMMUSIC; ++i) {
        S_music[i].data = NULL;
        S_music[i].lumpnum = 0;
        S_music[i].handle = 0;
    }
    next_channel = 0;
    music_silenced = false;
}
