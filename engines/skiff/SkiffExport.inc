/* SPDX-License-Identifier: GPL-3.0-only
 * Offline only, on a dedicated, freshly booted state. No USB hardware I/O.
 * Tap the firmware's own MIDI OUT ring, after chance, strum and mute.
 */
uint32_t skf_export_begin(void) {
    if (!web_booted || song.playing) return 0;
    for (uint32_t i = 0; i < NTRK; ++i) ui_mch(i) = 0;
    favorites.factory[15][17] = NO_ALL;
    song.g[G_CLOCK] = 0;
    song.rec = 0;
    usb.config = 1;
    mo_r = mo_w;
    mo.drops = 0;
    lists.song = SONG_ONCE;
    song_top();
    return (uint32_t)song.g[G_BPM];
}

/* Each call advances one native DMA half. Reconstruct sample offsets
 * relative to the simulated interrupt, never the millisecond UI clock. */
int skf_export_half(uint32_t *packets, uint32_t *positions, uint32_t capacity) {
    uint32_t before = ring_w, n = 0;
    do { web_ms(); } while (ring_w == before);
    ring_r = ring_w;
    if (mo.drops || ring_w - before != HALF_FRAMES) return -1;
    while (mo_r != mo_w) {
        uint32_t at = mo_r % MQO;
        /* A clock pulse may be scheduled exactly at the next half. MIDI
         * files encode tempo explicitly, so omit all real-time ticks. */
        if (((midi_out_q[at] >> 8) & 255u) == 0xf8u) { ++mo_r; continue; }
        uint32_t offset = (mo.due[at] - web_ticks) / DAC_TICKS - HALF_FRAMES;
        if (n >= capacity || offset >= HALF_FRAMES) return -1;
        positions[n] = offset;
        packets[n++] = midi_out_q[at] >> 8;
        ++mo_r;
    }
    return (int)n;
}

/* WAV uses the same song start, with simulated USB disconnected. Drop
 * boot audio already queued so frame 0 belongs to the first song half. */
uint32_t skf_wav_begin(void) {
    uint32_t bpm = skf_export_begin();
    usb.config = 0;
    ring_r = ring_w;
    return bpm;
}
