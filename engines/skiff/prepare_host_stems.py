#!/usr/bin/env python3
"""Host-only SKIFF taps, preserving the original stereo DSP."""
from pathlib import Path
import sys
from prepare_host_samples import replace_once as replace

root = Path(sys.argv[1])
fx = root / "firmware/src/fx.c"
web = root / "web/emu/felucca_web.c"
s = fx.read_text()
anchor = "static void mix_block(int32_t *out, uint32_t n)\n{"
s = replace(s, anchor, """/* Host-only pre-master stereo stems in Q15, 6 dry + shared wet.
 * C1_ON is false in the web host; all parts render serially. */
_Static_assert(NPART == 6, "SKIFF host expects six parts");
static int32_t skf_tap[14][CTL];
static inline void skf_tap_before(uint32_t k, uint32_t n)
{
    for (uint32_t j=0;j<n;++j) {
        skf_tap[2*k][j]=mix_l[j];
        skf_tap[2*k+1][j]=mix_r[j];
    }
}
static inline void skf_tap_after(uint32_t k, uint32_t n)
{
    for (uint32_t j=0;j<n;++j) {
        skf_tap[2*k][j]=mix_l[j]-skf_tap[2*k][j];
        skf_tap[2*k+1][j]=mix_r[j]-skf_tap[2*k+1][j];
    }
}
""" + anchor, fx)
s = replace(s, """            if (!(m >> i & 1u))
                AUDIO_FAR(mix_part)(&trk[i], n, &mx[0]);""", """            if (!(m >> i & 1u)) {
                skf_tap_before(i,n);
                AUDIO_FAR(mix_part)(&trk[i], n, &mx[0]);
                skf_tap_after(i,n);
            }""", fx)
s = replace(s, """    for (i = 0; i < NPART; i++)
        mix_part(&trk[i], n);""", """    for (i = 0; i < NPART; i++) {
        skf_tap_before(i,n);
        mix_part(&trk[i], n);
        skf_tap_after(i,n);
    }""", fx)
s = replace(s, "    fx_buses(send_c, send_d, send_e, send_r, wet, n);", """    fx_buses(send_c, send_d, send_e, send_r, wet, n);
    for (i=0;i<n;++i) {
        int32_t side=hl.side ? rev_side[i] : 0;
        skf_tap[12][i]=wet[i]+side;
        skf_tap[13][i]=wet[i]-side;
    }
    skf_host_tap(&skf_tap[0][0],n);""", fx)
w = web.read_text()
w = replace(w, "#define main hostsim_main", """static void skf_host_tap(const int32_t *tap, uint32_t n);
#define main hostsim_main""", web)
w = replace(w, "static float ring[RING * 2];", """static float ring[RING * 2];
static float skf_stem_ring[14][RING];
static float skf_stem_half[14][HALF_FRAMES];
static float skf_stem_out[14][1024];
static uint32_t skf_tap_pos;
static void skf_host_tap(const int32_t *tap, uint32_t n)
{
    if (skf_tap_pos+n>HALF_FRAMES) return;
    for (uint32_t c=0;c<14;++c)
        for (uint32_t j=0;j<n;++j)
            skf_stem_half[c][skf_tap_pos+j]=(float)tap[c*CTL+j]/32768.0f;
    skf_tap_pos+=n;
}""", web)
w = replace(w, "        fm1_alnk0_irq();", """        skf_tap_pos=0;
        memset(skf_stem_half,0,sizeof skf_stem_half);
        fm1_alnk0_irq();""", web)
w = replace(w, "            ring[i + 1] = (float)o[2u * k + 1u] / 8388608.0f;", """            ring[i + 1] = (float)o[2u * k + 1u] / 8388608.0f;
            for (uint32_t c=0;c<14;++c)
                skf_stem_ring[c][i/2u]=skf_stem_half[c][k];""", web)
w = replace(w, "        out_r[k] = ring[i + 1];", """        out_r[k] = ring[i + 1];
        for (uint32_t c=0;c<14;++c)
            skf_stem_out[c][k]=skf_stem_ring[c][i/2u];""", web)
fx.write_text(s)
web.write_text(w)
print("SKIFF host stems prepared: six dry stereo tracks + stereo shared FX")
