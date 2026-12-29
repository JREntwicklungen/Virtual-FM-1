#!/usr/bin/env python3
"""Adapt the pinned SKIFF checkout for host-only logical sample addressing.
Never run on a hardware firmware build. Fail closed on upstream changes.
The on-disk sample header and all DSP arithmetic stay unchanged.
"""
import argparse
from pathlib import Path

def replace_once(text, old, new, path):
    if text.count(old) != 1:
        raise SystemExit(f"{path}: expected exactly one matching source fragment")
    return text.replace(old, new, 1)

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("checkout", type=Path)
    args = parser.parse_args()
    root = args.checkout / "firmware" / "src"
    sample = root / "eng_sample.c"
    s = sample.read_text()
    anchor = "static const uint8_t *smp_user_xip(uint32_t k) { return SMP_USER_XIP(k); }"
    s = replace_once(s, anchor, anchor + """

/* Virtual FM-1 host only: zone offsets are logical byte indices, not
 * truncated differences between unrelated process addresses. Built-in data
 * occupies [0,sizeof SMP_DATA); the three fixed-size user slots follow.
 * User data still lives in each instance's original simulated NOR.
 */
_Static_assert(sizeof SMP_DATA < UINT32_MAX - SMP_USER_SLOTS * SMP_USER_SIZE,
               "host logical sample address space overflow");
static inline uint8_t skf_sample_byte(uint32_t off)
{
    if (off < sizeof SMP_DATA)
        return SMP_DATA[off];
    off -= (uint32_t)sizeof SMP_DATA;
    uint32_t slot = off / SMP_USER_SIZE;
    if (slot >= SMP_USER_SLOTS)
        return 0;
    return smp_user_xip(slot)[off % SMP_USER_SIZE];
}
""", sample)
    s = replace_once(s,
        "base = (uint32_t)(uintptr_t)(smp_user_xip(k) + SMP_USER_DATA) - (uint32_t)(uintptr_t)SMP_DATA;",
        "base = (uint32_t)sizeof SMP_DATA + k * SMP_USER_SIZE + SMP_USER_DATA;", sample)
    s = replace_once(s, "SMP_DATA[z->off + (*pos >> 1)]", "skf_sample_byte(z->off + (*pos >> 1))", sample)
    grain = root / "eng_grain.c"
    g = replace_once(grain.read_text(), "SMP_DATA[z->off + (pos >> 1)]", "skf_sample_byte(z->off + (pos >> 1))", grain)
    slice_path = root / "eng_slice.c"
    sl = replace_once(slice_path.read_text(), "SMP_DATA[g->off + (rel >> 1)]", "skf_sample_byte(g->off + (rel >> 1))", slice_path)
    # Check all three before writing any file; this is a disposable CI checkout.
    for path, content in ((sample, s), (grain, g), (slice_path, sl)):
        path.write_text(content)
        print(f"host sample addressing: {path}")

if __name__ == "__main__":
    main()
