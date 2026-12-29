/* SPDX-License-Identifier: GPL-3.0-only
 * Native SKIFF reference bridge, test only. Uses the pinned upstream web
 * simulator and actual firmware backup command handler, not a mock manifest.
 * No physical MIDI or flash access. Each invocation has fresh C globals. */
#include "web/emu/felucca_web.c"
#include <stdio.h>
#include <math.h>

enum { ED_BACKUP_LIST = 65, ED_BACKUP_GET, ED_BACKUP_PUT };
static uint8_t test_reply[4096];
static uint32_t test_reply_n;
static void ed_b(uint32_t v) {
    if (test_reply_n < sizeof test_reply)
        test_reply[test_reply_n++] = (uint8_t)(v & 127u);
}
static uint32_t ed_unpack7(const uint8_t *a, uint32_t na, uint8_t *out, uint32_t max) {
    uint32_t n=0;
    while (na && n<max) {
        uint32_t m=*a++, k, j;
        na--; k=na>7u?7u:na;
        if (!k || n+k>max || (m>>k)) return 0;
        for (j=0;j<k;j++,na--) *out++=(uint8_t)(*a++ | (((m>>j)&1u)<<7));
        n+=k;
    }
    return na?0u:n;
}
static uint8_t ed_smp_buf[512] __attribute__((aligned(4)));
static int ed_flash_stop(void) { return transport_busy(); }
#include "firmware/src/editor_backup.c"

static void test_advance(uint32_t ms) {
    uint32_t n=ms*441u/10u;
    while(n) { uint32_t k=n>128u?128u:n; web_render(k); n-=k; }
}
static int read_exact(const char *path, void *p, size_t n) {
    FILE *f=fopen(path,"rb");
    if(!f) return 1;
    int bad=fread(p,1,n,f)!=n || fgetc(f)!=EOF;
    return fclose(f)!=0 || bad;
}
static int write_exact(const char *path, const void *p, size_t n) {
    FILE *f=fopen(path,"wb");
    if(!f) return 1;
    int bad=fwrite(p,1,n,f)!=n;
    return fclose(f)!=0 || bad;
}
int skiff_test_fixture(const char *hdr, const char *data) {
    web_nor_erase(); web_boot(); test_advance(600);
    uint8_t *slot=nor+SMP_USER_BASE;
    if(read_exact(hdr,slot,sizeof(smp_user_hdr_t))) { fprintf(stderr,"Invalid sample header file: %s (expected %zu bytes)\n",hdr,sizeof(smp_user_hdr_t)); return 1; }
    const smp_user_hdr_t *header=(const smp_user_hdr_t *)slot;
    if(header->magic!=SMP_USER_MAGIC || header->data_len>SMP_USER_SIZE-SMP_USER_DATA ||
       read_exact(data,slot+SMP_USER_DATA,header->data_len)) return 2;
    smp_user_scan(0);
    if(!usr_nz[0]) return 3;
    web_test_heavy();
    trk[5].p[P_E0]=1; /* SLICE source USR1 */
    song.g[G_BPM]=123;
    for(uint32_t k=0;k<NTRK;k++) {
        trk[k].p[P_SLEN]=16;
        if(bank_put(k,0,0)) return 4;
        lists.ent[k][0][1]=(uint8_t)(k%3);
    }
    lists.song=1;
    if(project_save(0)) return 5;
    /* Deliberately edit after saving the project slot. LIST must keep these. */
    uint8_t note=73;
    put_step(&trk[0],5,1,&note,ST_NOTE,0);
    song.g[G_BPM]=127;
    motion_set_lock(&trk[0],5,P_REV,57);
    return 0;
}
int skiff_test_ask(int cmd,const uint8_t *a,uint32_t n,uint8_t *out,uint32_t capacity) {
    if(cmd!=65 && cmd!=66) return -1;
    test_reply_n=0;
    if(!ed_backup_handle((uint32_t)cmd,a,n) || test_reply_n>capacity) return -1;
    memcpy(out,test_reply,test_reply_n);
    return (int)test_reply_n;
}
int skiff_test_reference(const char *path) {
    /* Independent persistence route: serialize current musical state directly
       to the source device's own flash, not the C++ transferred objects. */
    if(keep_all()) return 1;
    project_capture(&proj_scratch);
    if(!proj_pack2(&proj_wire,&proj_scratch,PROJ_SKF)) return 2;
    if(st_save(OBJ_AUTOSAVE,&proj_wire,PROJ_SKF->size)) return 3;
    sks_t s=persist_saved;
    settings_export(&s);
    if(st_save(OBJ_SETTINGS,&s,sizeof s)) return 4;
    return write_exact(path,nor,sizeof nor);
}
void skiff_test_begin_restore(void) {
    web_nor_erase(); web_boot(); test_advance(600);
}
int skiff_test_restore(int id,const uint8_t *p,uint32_t n) {
    if(n>sizeof web_obj) return -1;
    if(n) memcpy(web_obj_buf(),p,n);
    return web_restore_object((uint32_t)id,n);
}
int skiff_test_flash(const char *path) { return write_exact(path,nor,sizeof nor); }
int skiff_test_render(const char *flash,const char *audio) {
    if(read_exact(flash,nor,sizeof nor)) return 1;
    web_boot(); test_advance(600);
    if(NTRK!=6 || !usr_nz[0] || song.g[G_BPM]!=127 || !lists.song ||
       trk[0].step[5].n!=1 || trk[0].step[5].note[0]!=73 ||
       trk[5].p[P_E0]!=1 || !project_used(0)) return 2;
    for(uint32_t k=0;k<NTRK;k++)
        if(!lists.ent[k][0][0] || lists.ent[k][0][1]!=k%3 ||
           trk[k].p[P_SLEN]!=16) return 3;
    web_buttons(1u<<B_PLAY); test_advance(60);
    web_buttons(0); test_advance(60);
    if(!song.playing) return 4;
    FILE *f=fopen(audio,"wb");
    if(!f) return 5;
    int bad=0; float peak=0;
    for(uint32_t left=88200u;left;) {
        uint32_t n=left>128u?128u:left;
        web_render(n);
        for(uint32_t k=0;k<n;k++) {
            float s[2]={out_l[k],out_r[k]};
            for(int j=0;j<2;j++) {
                if(!isfinite(s[j])) bad=1;
                if(fabsf(s[j])>peak) peak=fabsf(s[j]);
            }
            if(fwrite(s,sizeof s,1,f)!=1) bad=1;
        }
        left-=n;
    }
    if(fclose(f)) bad=1;
    printf("SKIFF render peak %.8f\n",peak);
    return bad || peak<0.0001f ? 6:0;
}
