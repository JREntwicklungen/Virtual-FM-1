/* SPDX-License-Identifier: GPL-3.0-only
 * Native SKIFF core isolation experiment, using the existing Virtual FM-1
 * Clang IR state relocation. The pinned upstream firmware is unmodified.
 * Not yet linked into the JUCE plugin.
 */
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include <unistd.h>
#include <sys/wait.h>
#include <time.h>
#if !defined(__clang__) || !defined(FEL_BSS_SECTION) || !defined(FEL_DATA_SECTION)
#error "Build through fel_state_build.py"
#endif
#define SKF_PRAGMA(x) _Pragma(#x)
#define SKF_SECTIONS(b,d) SKF_PRAGMA(clang section bss = b data = d)
SKF_SECTIONS(FEL_BSS_SECTION,FEL_DATA_SECTION)
#include "web/emu/felucca_web.c"
#include "SkiffExport.inc"

/* Keep the ABI small; no upstream pointers survive a call except the
 * caller-owned instance block. All calls require a bound instance. */
void skf_boot_empty(void) { web_nor_erase(); web_boot(); }
uint32_t skf_flash_size(void) { return web_nor_size(); }
int skf_boot_flash(const uint8_t *p,uint32_t n) {
    if(!p || n!=web_nor_size() || web_booted) return 0;
    memcpy(web_nor(),p,n);
    web_boot();
    /* The hardware's RESTORE LAST preference must not suppress a DAW session. */
    if (ui_prefs & PREF_RESTORE_OFF) {
        ui_prefs &= ~PREF_RESTORE_OFF;
        int restored = autosave_boot(1);
        ui_prefs |= PREF_RESTORE_OFF;
        if (!restored) return 0;
    }
    return 1;
}
int skf_copy_flash(uint8_t *p,uint32_t n) {
    if(!p || n!=web_nor_size()) return 0;
    memcpy(p,web_nor(),n);
    return 1;
}
/* Called on a transactionally backed-up instance. keep_all also commits
 * dirty patterns, which are external to the packed project. */
int skf_capture_live(void) {
    if (keep_all()) return 0;
    sks_t settings = persist_saved;
    settings_export(&settings);
    if (st_save(OBJ_SETTINGS, &settings, sizeof settings)) return 0;
    project_capture(&proj_scratch);
    ++proj_wire_gen;
    return proj_pack2(&proj_wire, &proj_scratch, PROJ_SKF) &&
           !st_save(OBJ_AUTOSAVE, &proj_wire, PROJ_SKF->size);
}

static uint8_t host_channels[NTRK], host_auto, host_remote;
static int16_t host_route;
static int host_daw;
/* Read-only editor TRACK_DUMP received on the host. Mirror sound fields
 * only, using the same exclusions as preset_fill. Never touch the device. */
int skf_follow_sound(const uint8_t *d,uint32_t n,const uint8_t *last) {
    const unsigned base=3+2*P_COUNT;
    if (!d || n<base || n!=base+(d[1]==ENGI_FM6 ? FM6_PACKED : 0)) return -1;
    for (unsigned i=0;i<n;++i) if(d[i]>127) return -1;
    unsigned k=d[0], e=d[1], pi=d[2];
    if(k>=NTRK || e>=NENGINES || e==ENGI_DIGITAL || !eng_allowed(k,e) ||
       pi>=ENGINES[e]->npresets) return -1;
    track_t *t=&trk[k];
    int changed=!last || memcmp(last,d,3);
    if(!changed) for(unsigned i=0;i<P_COUNT;++i)
        if(!param_kept(i) && memcmp(d+3+i*2,last+3+i*2,2)) {changed=1;break;}
    if(!changed && e==ENGI_FM6) changed=memcmp(d+base,last+base,FM6_PACKED);
    if(!changed) return 0;
    if(t->eng_req!=e && set_engine_of(t,e)) return -1;
    apply_preset_to(t,pi);
    for(unsigned pass=0;pass<2;++pass)
        for(unsigned i=0;i<P_COUNT;++i) if(!param_kept(i)) {
            const param_desc_t *desc=track_desc(t,i);
            int v=(int)(d[3+i*2] | (d[4+i*2]<<7))-8192;
            t->p[i]=(int16_t)clamp(v,desc->min,desc->max);
        }
    if(e==ENGI_FM6){
        uint8_t voice[FP_SIZE+1u];
        fm6_unpack(d+base,voice);
        fm6_set_patch(k,voice);
        fm6_adopt(k);
    }
    return 1;
}

void skf_stop(void) {
    web_buttons(0);
    transport_req = 0;
    seq_stop();
    mi_r = mi_w;
    panic_req = (1u << NTRK) - 1u;
    for (unsigned ch=0; ch<NTRK; ++ch) {
        midi_channel_t *c = midi_channel(ch);
        c->pedal = c->wheel = 0;
        c->bend = 0;
        midi_expression(&trk[ch], c);
    }
}
/* Temporarily override hardware channel remaps, auto-channel and remote
 * control. Native MIDI, note ownership, sustain and modulation remain intact. */
void skf_daw_mode(int enabled) {
    if (!!enabled == host_daw) return;
    skf_stop();
    if (enabled) {
        host_route = song.g[G_ROUTE];
        host_auto = favorites.factory[1][1] & 31u;
        host_remote = favorites.factory[15][5] & 248u;
        for (unsigned i=0;i<NTRK;++i) host_channels[i] = ui_mch(i);
    }
    host_daw = !!enabled;
    song.g[G_ROUTE] = enabled ? 0 : host_route;
    favorites.factory[1][1] = (favorites.factory[1][1] & 224u) | (enabled ? 0 : host_auto);
    favorites.factory[15][5] = (favorites.factory[15][5] & 7u) | (enabled ? 0 : host_remote);
    for (unsigned i=0;i<NTRK;++i) ui_mch(i) = enabled ? 0 : host_channels[i];
}
#include "SkiffEditor.inc"
uint32_t skf_rate(void) { return web_sample_rate(); }
void skf_render(float *l,float *r,uint32_t n) {
    while(n) {
        uint32_t k=n>1024u?1024u:n;
        web_render(k);
        memcpy(l,web_out_l(),k*sizeof(float));
        memcpy(r,web_out_r(),k*sizeof(float));
        l+=k; r+=k; n-=k;
    }
}
/* One render advances the device and all fourteen sample-aligned stems. */
void skf_render_stems(float *l,float *r,float **stems,uint32_t n) {
    uint32_t offset=0;
    while(n) {
        uint32_t k=n>1024u?1024u:n;
        web_render(k);
        memcpy(l+offset,web_out_l(),k*sizeof(float));
        memcpy(r+offset,web_out_r(),k*sizeof(float));
        for(uint32_t c=0;c<14;++c)
            memcpy(stems[c]+offset,skf_stem_out[c],k*sizeof(float));
        offset+=k; n-=k;
    }
}
uint32_t skf_midi(uint32_t s,uint32_t a,uint32_t b) { return web_midi(s,a,b); }
void skf_buttons(uint32_t labels) { web_buttons(labels); }
uint32_t skf_now(void) { return web_now_ms(); }
uint32_t skf_playing(void) { return web_playing(); }
void skf_test_play_button(int down) { web_buttons(down ? (1u<<B_PLAY) : 0); }
int skf_test_imported_project(void) {
    return NTRK==6 && usr_nz[0] && song.g[G_BPM]==127 && lists.song &&
           trk[0].step[5].n==1 && trk[0].step[5].note[0]==73 &&
           trk[5].p[P_E0]==1 && project_used(0);
}
/* Host snapshot import: only into a disposable, freshly booted instance. */
int skf_restore_object(uint32_t id,const uint8_t *p,uint32_t n) {
    if(n>sizeof web_obj || (n && !p)) return -1;
    if(n) memcpy(web_obj_buf(),p,n);
    return web_restore_object(id,n);
}
/* Test hooks: exercise mutable sequencer, parameter and flash state. */
uint32_t skf_test_midi_owners(unsigned track) {
    return track < NTRK ? midi_owners[track] : 0;
}
void skf_test_remap(void) {
    song.g[G_ROUTE] = 1;
    favorites.factory[1][1] = 1;
    for (unsigned i=0;i<NTRK;++i) ui_mch(i) = 2;
}
int skf_test_remapped(void) {
    return song.g[G_ROUTE] == 1 && (favorites.factory[1][1] & 31u) == 1 && ui_mch(0) == 2;
}
void skf_test_song(void) { web_test_heavy(); }
void skf_test_tempo(uint32_t bpm) { song.g[G_BPM]=(int16_t)bpm; }
uint32_t skf_test_get_tempo(void) { return (uint32_t)song.g[G_BPM]; }
void skf_test_flash_byte(uint32_t value) { nor[sizeof nor-1]=(uint8_t)value; }
uint32_t skf_test_get_flash_byte(void) { return nor[sizeof nor-1]; }
#pragma clang section bss="" data=""
