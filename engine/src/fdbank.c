// SPDX-License-Identifier: GPL-2.0-or-later
// Reads the SF64 bank that tools/fd_music.py makes. The RDK has a loader for
// these files, but it plays every sample from the cartridge through a buffer of
// its own per voice. This one lets the RSP read whole samples from memory. The
// structures are those of the RDK (sf64_internal.h), which its synthesizer
// works on.

#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <malloc.h>
#include <rdk.h>
#include <wav64.h>
#include "fdbank.h"

typedef struct __attribute__((packed)) {
    char magic[4];
    uint8_t version, flags;
    uint16_t presets, regions, samples;
    uint32_t tables, tables_size, data;
} header_t;

typedef struct __attribute__((packed)) {
    uint16_t bank;
    uint8_t program, flags;
    uint16_t first, count;
    uint32_t name;
} preset_t;

typedef struct __attribute__((packed)) {
    uint16_t sample;
    uint8_t key_min, key_max;
    uint8_t synth[56];
} region_t;

typedef struct __attribute__((packed)) {
    uint32_t offset, size;
    uint64_t hash;
    uint32_t start, end, loop_start, loop_end, rate;
    uint8_t channels, flags;
    uint16_t reserved;
} sample_t;

typedef struct __attribute__((packed)) {
    char magic[4];
    int8_t version, format, channels, bits;
    int32_t rate, length, loop, loop_end;
    uint32_t start, state;
} wave_header_t;

struct sf64_bank_s {
    int file;
    uint16_t presets, regions, samples;
    preset_t *preset;
    region_t *region;
    sample_t *sample;
    void *tables;
    waveform_t *wave[];     // the RDK's wav64_t starts with a waveform_t
};

_Static_assert(sizeof(header_t)==24 && sizeof(preset_t)==12 && sizeof(region_t)==60 &&
               sizeof(sample_t)==40 && sizeof(wave_header_t)==32,"SF64 layout");
_Static_assert(offsetof(wav64_t,wave)==0,"RDK layout");

// What the RSP may read past the end: the start of the loop, or silence.
enum { OVERREAD=64, DRUMS=9, SPARE=64*1024 };

static sf64_bank_t *bank;
static pi_addr_t rom;       // of the file

sf64_bank_t *fdbank_open(const char *path)
{
    header_t h;
    rom=dfs_rom_addr(path+4);
    int file=open(path,O_RDONLY);
    if (file<0) return NULL;
    if (read(file,&h,sizeof(h))!=sizeof(h) || memcmp(h.magic,"SF64",4) || h.version!=4) {
        close(file);
        return NULL;
    }
    FILE *f=fopen(path,"rb");
    fseek(f,h.tables,SEEK_SET);
    int size=h.tables_size;
    void *tables=asset_loadf(f,&size);
    fclose(f);
    assertf(size>=(int)(h.presets*sizeof(preset_t)+h.regions*sizeof(region_t)+h.samples*sizeof(sample_t)),
            "%s is incomplete",path);

    bank=malloc(sizeof(*bank)+h.samples*sizeof(bank->wave[0]));
    waveform_t *w=calloc(h.samples,sizeof(*w));
    assertf(bank && w,"No memory for %s",path);
    bank->file=-1;
    bank->presets=h.presets;
    bank->regions=h.regions;
    bank->samples=h.samples;
    bank->tables=tables;
    bank->preset=tables;
    bank->region=(region_t *)(bank->preset+h.presets);
    bank->sample=(sample_t *)(bank->region+h.regions);
    for (int i=0; i<h.samples; i++) {
        wave_header_t d;
        lseek(file,bank->sample[i].offset,SEEK_SET);
        assertf(read(file,&d,sizeof(d))==sizeof(d) && !memcmp(d.magic,"WV64",4) && d.format==0 && d.channels==1 && d.bits==16,
                "Sample %d of %s is not plain PCM",i,path);
        bank->sample[i].offset+=d.start;
        w[i].name="music";
        w[i].bits=16;
        w[i].channels=1;
        w[i].frequency=d.rate;
        w[i].len=d.loop ? d.loop_end : d.length;
        w[i].loop_len=d.loop;
        bank->wave[i]=w+i;
    }
    close(file);
    return bank;
}

int sf64_find_preset(sf64_bank_t *b, int number, int program)
{
    for (int i=0; i<b->presets; i++)
        if (b->preset[i].bank==number && b->preset[i].program==program) return i;
    return -1;
}

static bool load(int i)
{
    waveform_t *w=bank->wave[i];
    unsigned bytes=w->len*2, room=(bytes+OVERREAD+15)&~15;
    heap_stats_t heap;
    sys_get_heap_stats(&heap);
    if (heap.total-heap.used<(int)room+SPARE) return false;
    uint8_t *p=memalign(16,room);
    if (!p) return false;
    data_cache_hit_invalidate(p,room);
    dma_read(p,rom+bank->sample[i].offset,(bytes+15)&~15);
    if (w->loop_len) memcpy(p+bytes,p+bytes-w->loop_len*2,OVERREAD);
    else memset(p+bytes,0,OVERREAD);
    data_cache_hit_writeback(p+(bytes&~15),room-(bytes&~15));
    w->mem=p;
    return true;
}

static void unload(int i)
{
    free((void *)bank->wave[i]->mem);
    bank->wave[i]->mem=NULL;
}

// Play a song to nobody to see which samples it uses. --------------------------

typedef struct {
    midi_target_t target;
    int preset[16];
    bool drum[128];         // already seen
    bool used[256];
} listener_t;

static void program_change(midi_target_t *t, int ch, int program, int64_t at)
{
    (void)at;
    if (ch!=DRUMS) ((listener_t *)t)->preset[ch]=sf64_find_preset(bank,0,program);
}

static void reset(midi_target_t *t, midi_system_t system, int64_t at)
{
    (void)system;
    for (int ch=0; ch<16; ch++) program_change(t,ch,0,at);
    ((listener_t *)t)->preset[DRUMS]=sf64_find_preset(bank,128,0);
}

static void note_on(midi_target_t *t, int ch, int key, int velocity, int64_t at)
{
    (void)at;
    listener_t *l=(listener_t *)t;
    int p=l->preset[ch];
    if (!velocity || p<0 || (ch==DRUMS && l->drum[key])) return;
    if (ch==DRUMS) l->drum[key]=true;
    // No region of this bank is limited to a range of velocities.
    const region_t *r=bank->region+bank->preset[p].first;
    for (int i=0; i<bank->preset[p].count; i++, r++)
        if (key>=r->key_min && key<=r->key_max) l->used[r->sample]=true;
}

static void ignore_note(midi_target_t *t, int ch, int a, int b, int64_t at) { (void)t;(void)ch;(void)a;(void)b;(void)at; }
static void ignore_bend(midi_target_t *t, int ch, int a, int64_t at) { (void)t;(void)ch;(void)a;(void)at; }

void fdbank_load(mid64player_t *song)
{
    static const midi_target_ops_t ops={
        .note_on=note_on, .note_off=ignore_note, .control_change=ignore_note,
        .program_change=program_change, .pitch_bend=ignore_bend, .system_reset=reset,
    };
    listener_t l={.target={.ops=&ops}};
    reset(&l.target,MIDI_SYSTEM_GM1,0);
    assertf(bank->samples<=(int)sizeof(l.used),"Too many samples");
    mid64player_rewind(song);
    while (mid64player_decode_next(song,&l.target)) {}
    for (int i=0; i<bank->samples; i++)
        if (!l.used[i] && bank->wave[i]->mem) unload(i);
    int bytes=0, missing=0;
    for (int i=0; i<bank->samples; i++) {
        if (!l.used[i]) continue;
        if (!bank->wave[i]->mem && !load(i)) missing++;
        else bytes+=bank->wave[i]->len*2;
    }
    debugf("[fd64] song: %d bytes of samples, %d missing\n",bytes,missing);
}

void fdbank_free(void)
{
    for (int i=0; bank && i<bank->samples; i++)
        if (bank->wave[i]->mem) unload(i);
}
