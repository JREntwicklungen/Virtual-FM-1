# SKIFF integration — milestone 1
Source baselines: Virtual-FM-1 c52668953231655046ee142d2b3ab4fd2c8ca0b4; SKIFF tree 8df2d05dd7ded400a22a272ad514db3619814a8b.
- SKIFF firmware/src/editor.c:580–645 INFO identifies as FELUCCA plus version, so six tracks alone is only a preliminary check; exact firmware identification must be verified before automatic capture.
- SKIFF firmware/src/editor_backup.c:45–96: object 0 current music, 1 settings, 2–5 projects, 6–9 presets, 16–31 pattern banks, 32–34 samples. LIST invokes keep_all and stops transport; may persist pending patterns. No automatic LIST until explicit user authorization.
- SKIFF web/fm1backup.js:13–14, 53–112: manifest, 256-byte pieces, CRC and sample slots.
- Virtual-FM-1 firmwares/felucca/FeluccaSync.cpp:408–451: existing reader deliberately skips sample objects. Keep the existing dialects unchanged while validating the SKIFF adapter.
- The new header is transport-independent and requests only INFO/LIST/GET. It validates ordered manifest IDs, lengths, offsets, CRC and cancellation. It retains raw sample objects; semantic sample/project validation and native engine import are pending.
- Mock test: compile from root with c++ -std=c++17 -Wall -Wextra -pedantic tests/skiff_pull_test.cpp -o /tmp/skiff_pull_test && /tmp/skiff_pull_test.
- Pending: connect to Fm1Link, verify exact identity/port pairing and real hardware, export archive, port engine, state recall, live sync and multi-out. No hardware, plugin or build validation claimed.

## Milestone 2
The existing macOS fm1_probe now has isolated skiff-info and skiff-pull commands using Fm1Link directly, without generic firmware identification or automatic writes. Explicit port IDs avoid ambiguous input/output pairing. The caller must verify that the ports are the SKIFF device; INFO is a candidate check only. Capture requires --allow-capture and saves an upstream-format JSON with all objects, not a plugin state. Existing file replacement is refused (not a concurrency guarantee). Close other editors before testing. CMake registers the mock regression; native JUCE build and hardware remain unverified.

Build on macOS from the repository root (dependencies as in README):
```sh
cmake -B build -DCMAKE_BUILD_TYPE=Release -DFM1_BUILD_TOOLS=ON -DFM1_COPY_PLUGIN=OFF
cmake --build build --config Release --target skiff_pull_test fm1_probe
ctest --test-dir build -C Release -R skiff_pull_test --output-on-failure
find build -type f -name fm1_probe
```
Run the found executable with skiff-info (no IDs) to list port identifiers, then skiff-info INPUT_ID OUTPUT_ID, then optionally skiff-pull INPUT_ID OUTPUT_ID capture.json --allow-capture after stopping playback. Never run on another firmware. No engine import yet.

## Milestone 3 — native reference before plugin port
Pinned SKIFF source commit 8df2d05dd7ded400a22a272ad514db3619814a8b (tree ad90788178cbb71516707fbf5d0dd1a7c7e9c76e).
The upstream browser core is also native C, not dependent on Emscripten for native compilation. web/emu/native_check.c and song_check.c already compile it directly. The new Linux CI job builds these and backup_test.c, checks six-track song persistence across separate processes, and checks a non-silent finite stereo render. This is a reference baseline, not a Virtual FM-1 engine port. Generator dependencies and build results still need CI verification.
web/emu/felucca_web.c:486–527 exposes simulated NOR, boot, staging buffer and web_restore_object for all 29 backup IDs including raw samples; it restores into NOR and requires a fresh instance to boot from that NOR. This is preferable to interpreting binary project formats independently. Existing Virtual FM-1 engines use Clang fel_state.py to isolate mutable globals; SKIFF's web core currently uses process-global state, so native plugin integration requires isolation and real-time-safe scheduling. CAST is event replay, not required for initial backup import, and its firmware has a restart path; do not activate it automatically.
macOS CI is now opt-in via workflow_dispatch input macos; automatic pushes run Linux only. GitHub may require a workflow on the default branch for manual dispatch; until then the macOS job can be re-enabled by a branch commit. No main-branch change.

## Milestone 4 — real firmware backup to fresh engine
Milestone 3 Linux reference and protocol jobs passed, run 52578219016. The new end-to-end harness links the actual editor_backup.c LIST/GET handler with the native web emulator, feeds its reply payloads to the production C++ SkiffPull adapter, and imports into a separate process using web_restore_object. It uses a test-only CRC-protected binary archive, not the public JSON or USB wire framing. It generates an upstream user loop, fills six tracks, saves a project, edits a note and tempo after the save, adds a parameter lock, and checks booted state and two seconds of non-silent finite stereo audio against an independently persisted source. Exact float-byte equality is required for this controlled fixture; not a claim about hardware analog output or arbitrary projects. New CI result pending.
Known upstream backup limitation: editor_backup.c:69–75 exports only SMP_USER_DATA + data_len for user slots; slice_store.c:23,45,75,116 stores manual slice and per-sample mix records in the final 4 KiB sector. These records are outside the ordinary exported length for a sample that leaves room for them. The current backup therefore cannot preserve those edits; the loop fixture tests ordinary sample payload, not manual slice or mix records. Need a separately designed read-only extension or another verified firmware interface for complete state. No hardware writes or changes to the upstream fork.

Run 52582372230: protocol and existing reference tests passed; end-to-end stopped before compilation because generated drum WAVs were missing. Invoke the upstream gen_waves.py before slice_loop.py. Keep SKIFF firmware unchanged per project decision; manual slice/sample mix metadata remains a documented limitation.

Run 52583353155 reached the compiled E2E fixture; fixture rc=1 because the generator emits the packed 480-byte header rather than the 512-byte flash header area. Read sizeof(smp_user_hdr_t), leaving the erased padding in place. No firmware changes.

## Milestone 5 — isolated native engine experiment
Run 52583900094 passed the complete E2E, including exact stereo float-byte comparison. SKIFF firmware remains unchanged. Added engines/skiff/skiff_core.c and an isolation test built with Virtual FM-1's existing fel_state_build.py / fel_state.py. The experiment exposes a small native ABI, tests independent tempo, simulated NOR and clocks across instances and compares concurrent fresh-instance output. The parallel comparison currently does not require active transport or non-silent audio; stronger musical isolation testing is still needed. The web simulator may run UI and simulated persistence in render, and its user sample address rebasing uses 32-bit offsets; neither realtime suitability nor sample playback with relocated memory is established. This is not yet a JUCE integration or production-safe audio callback. CI verification pending.

Run 52585376618 passed initial state isolation (Linux). Added active musical regression booting two relocated engines from the transferred flash, checking restored sample/project fields, starting transport and rendering concurrently. Compare both engines exactly and against the original native reference within 1e-5 absolute sample tolerance (different C compilers). This is a new unverified gate, not a JUCE build. 

## Host-only sample addressing correction
Run 52586076779: original E2E and initial isolation passed (434 globals, 1748608 bytes); active imported musical test segfaulted. The pinned sample decoder rebases user-zone offsets by subtracting truncated 32-bit process addresses. In relocated storage this is unsafe, especially during SLICE analysis on boot. Added prepare_host_samples.py to adapt the disposable host checkout AFTER the original reference test has rendered, BEFORE building the relocated engine. It assigns logical 32-bit byte indices to built-in samples and three simulated NOR slots, and routes SAMPLE, GRAIN and SLICE byte reads through an instance-bound accessor. No sample format or DSP arithmetic change, no firmware repo edits. Exact source matching fails closed. The new CI run must confirm crash resolution and audio parity; the cause remains a hypothesis until that result.

## Experimental plugin integration and local AU build
Run 52587436602 passed: max/RMS audio error zero with host logical sample addressing. Added optional FM1_BUILD_SKIFF and a desktop host core library; append SKIFF to existing firmware chooser, use existing stereo conversion, route short MIDI, import validated backup JSON into fresh staging/playing instances, and embed simulated NOR in DAW state. Preview panel offers Import and Play/Stop, not full hardware UI. Existing normal device session is disabled for SKIFF; use explicit fm1_probe capture. Flash save is a raw persisted image, not guaranteed to include unsaved runtime edits. Manual slice/sample mix backup limitation remains. Render still runs simulator UI/flash and locks; not yet real-time validated. No JUCE compile or macOS validation yet. Build script is opt-in for install, preserves previous AU in a backup, uses pinned upstream checkout; existing AU identity unchanged. 

### Experimental Multi-Out
Host-only patch captures six dry stereo track contributions and the shared wet chorus/delay/reverb, before the master knob, limiter, DC/speaker EQ and global performance processing. Single stereo bus continues to output the original processed master. When any aux is active, main carries track 1 plus unassigned/disabled buses; enabling every aux gives 14 distinct channels. Other firmware choices render only to the main bus. The same native render advances every stem, and each channel has independent rate conversion. No hardware firmware change. Global master/performance processing cannot be reconstructed by summing these stems. Linux tests exercise master equivalence and audible stems; actual AU bus negotiation and Logic aux routing require a Mac test.

### macOS AU 0.10.2 – host-selectable output count

The previous auval.log named 0.10.0. A fresh validation of installed 0.10.1
passed with seven stereo outputs and [0, 2]. In the vendored JUCE
juce_AU_Shared.h, getAUChannelInfo probes the main pair (bus index 0).
juce_audio_plugin_client_AU_1.mm calls enableAllBuses during construction.
The output ElementCount property describes the number of buses separately.
Changing only the constructor defaults therefore does not control AU discovery.

Like examples/Plugins/MultiOutSynthPluginDemo.h, start with optional auxes
and allow the host to add/remove outputs. Keep one mandatory main and cap
the total at seven. Recreated buses recover their SKIFF names. A host that
keeps all buses enabled receives split stems even if its mixer hides auxes.

After the macOS Release build with Unix Makefiles, run
`bash scripts/test-skiff-au.sh`. The process-local SkT7 registration loads
the built AU directly. A second link substitutes deterministic tones for
the engine in a generated processor copy and exercises the multi-out routing
with reverse-order pulls. The single-output tone case uses a synthetic sum,
not the processed SKIFF master. No test component is installed.

Logic acceptance test: open a fresh project, check Bockage > Virtual FM-1
for stereo and multi-output variants. Import a known backup in SKIFF mode.
Check the full master in stereo. In multi-output mode add six aux strips,
solo tracks 1–6 individually and verify shared wet FX on pair 13–14.
Save and reopen with hardware disconnected. Native AU tests cannot confirm
Logic menu visibility or the state restored by Logic.

Local arm64 results: Release AU and fm1_probe built. Both the installed
binary and the tone harness passed 7 → 1 → 3 → 7. All 14 tone channels
matched within 1e-5. Immediately after replacement auval still reported
0.10.1, then passed with 0.10.2 (0xA02). Installation now checks the
reported version and retries. Logic visibility remains unverified.
