/* SPDX-License-Identifier: GPL-3.0-only
 * Local editor transport. The firmware runs against this instance's RAM
 * and emulated NOR. No USB driver, bootloader or physical MIDI endpoint. */
static uint8_t skf_ed_reply[4096];
static uint32_t skf_ed_bytes;
static void skf_ed_send(const uint8_t *p, uint32_t n) {
    if (n <= sizeof skf_ed_reply - skf_ed_bytes) {
        memcpy(skf_ed_reply + skf_ed_bytes, p, n);
        skf_ed_bytes += n;
    }
}

static void skf_ed_progress(void) {
    if (transport_req == 2 && song.playing) {
        seq_stop();
        transport_req = 0;
    }
}
#define fm1_wdt_feed skf_ed_progress
#define ota_wire_send skf_ed_send
#define ota_frame_get(p,n) 0
#define ota_frame_done() ((void)0)
static const struct { uint32_t config, resets; } skf_ed_bus = {1,0};
#define usb skf_ed_bus
/* The original sender checks free USB slots. Here replies are copied
 * synchronously and the simulated flash is already memory mapped. */
#define SXQ 64u
#define so_w 0u
#define so_r 0u
#define audio_silence() ((void)0)
#define fl_inval(off, n) ((void)0)
#define fl_erase4k(off, took) st_erase(off)
#define fl_write st_prog
/* cpal_prev must live in the core's relocated section, not .pool. */
#define section(name) aligned(4)
#include "firmware/src/editor.c"
#undef section
#undef fl_write
#undef fl_erase4k
#undef fl_inval
#undef audio_silence
#undef so_r
#undef so_w
#undef SXQ
#undef usb
#undef ota_frame_done
#undef ota_frame_get
#undef ota_wire_send
#undef fm1_wdt_feed

uint32_t skf_selected(void) { return song.sel; }

/* An empty request is a WATCH poll. Keep pushes separate from replies so
 * synchronous JS requests have a single well-defined answer. */
uint32_t skf_editor(const uint8_t *in,uint32_t n,uint8_t *out,uint32_t cap) {
    if (!web_booted || !out || cap<sizeof skf_ed_reply) return 0;
    skf_ed_bytes=0;
    if (!n) {
        ed_sync();
    } else {
        if (!in || n<6 || n>1024 || in[0]!=0xf0 || in[1]!=ED_HDR0 ||
            in[2]!=ED_HDR1 || in[3]!=ED_HDR2 || in[n-1]!=0xf7) return 0;
        for(uint32_t i=4;i<n-1;++i) if(in[i]>127) return 0;
        uint8_t cmd=in[4];
        /* Match the browser allowlist. Raw backup traffic belongs to the
         * separate import path. Reject non-editor and updater frames. */
        if(!((cmd>=ED_INFO && cmd<=ED_COLORS) || cmd==ED_MOTION ||
             (cmd>=ED_FM6_GET && cmd<=ED_LIST2))) return 0;
        if(host_daw && cmd==ED_TRANSPORT && n>6) n=6;  /* report only */
        if(host_daw && cmd==ED_SET && n==10 && in[5]==1 && in[6]==G_ROUTE){
            /* Reply with the effective assignment, never reroute notes
             * from all Logic channels to the selected part. */
            ed_begin(ED_SET);
            ed_b(1); ed_b(G_ROUTE); ed_v(0);
            ed_send();
            memcpy(out,skf_ed_reply,skf_ed_bytes);
            return skf_ed_bytes;
        }
        ed_w.last_ms=fm1_ms;
        if(cmd==ED_SMP_MIX) {
            if(n>6) ed_smp_mix(in+1,n-2);
        } else ed_handle(in+1,n-2);
        if(host_daw){
            /* A project load may also replace routing or queue playback. */
            song.g[G_ROUTE]=0;
            favorites.factory[1][1]&=224u;
            favorites.factory[15][5]&=7u;
            for(unsigned k=0;k<NTRK;++k) ui_mch(k)=0;
            if(transport_req || song.playing || seq_counting()) skf_stop();
        }
    }
    memcpy(out,skf_ed_reply,skf_ed_bytes);
    return skf_ed_bytes;
}
