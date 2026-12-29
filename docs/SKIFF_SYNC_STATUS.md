# SKIFF integration — milestone 1
Source baselines: Virtual-FM-1 c52668953231655046ee142d2b3ab4fd2c8ca0b4; SKIFF tree 8df2d05dd7ded400a22a272ad514db3619814a8b.
- SKIFF firmware/src/editor.c:580–645 INFO identifies as FELUCCA plus version, so six tracks alone is only a preliminary check; exact firmware identification must be verified before automatic capture.
- SKIFF firmware/src/editor_backup.c:45–96: object 0 current music, 1 settings, 2–5 projects, 6–9 presets, 16–31 pattern banks, 32–34 samples. LIST invokes keep_all and stops transport; may persist pending patterns. No automatic LIST until explicit user authorization.
- SKIFF web/fm1backup.js:13–14, 53–112: manifest, 256-byte pieces, CRC and sample slots.
- Virtual-FM-1 firmwares/felucca/FeluccaSync.cpp:408–451: existing reader deliberately skips sample objects. Keep the existing dialects unchanged while validating the SKIFF adapter.
- The new header is transport-independent and requests only INFO/LIST/GET. It validates ordered manifest IDs, lengths, offsets, CRC and cancellation. It retains raw sample objects; semantic sample/project validation and native engine import are pending.
- Mock test: compile from root with c++ -std=c++17 -Wall -Wextra -pedantic tests/skiff_pull_test.cpp -o /tmp/skiff_pull_test && /tmp/skiff_pull_test.
- Pending: connect to Fm1Link, verify exact identity/port pairing and real hardware, export archive, port engine, state recall, live sync and multi-out. No hardware, plugin or build validation claimed.
