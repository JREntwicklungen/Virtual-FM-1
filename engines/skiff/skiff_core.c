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

/* Keep the ABI small; no upstream pointers survive a call except the
 * caller-owned instance block. All calls require a bound instance. */
void skf_boot_empty(void) { web_nor_erase(); web_boot(); }
uint32_t skf_flash_size(void) { return web_nor_size(); }
int skf_boot_flash(const uint8_t *p,uint32_t n) {
    if(!p || n!=web_nor_size() || web_booted) return 0;
    memcpy(web_nor(),p,n);
    web_boot();
    return 1;
}
int skf_copy_flash(uint8_t *p,uint32_t n) {
    if(!p || n!=web_nor_size()) return 0;
    memcpy(p,web_nor(),n);
    return 1;
}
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
void skf_test_song(void) { web_test_heavy(); }
void skf_test_tempo(uint32_t bpm) { song.g[G_BPM]=(int16_t)bpm; }
uint32_t skf_test_get_tempo(void) { return (uint32_t)song.g[G_BPM]; }
void skf_test_flash_byte(uint32_t value) { nor[sizeof nor-1]=(uint8_t)value; }
uint32_t skf_test_get_flash_byte(void) { return nor[sizeof nor-1]; }
#pragma clang section bss="" data=""
