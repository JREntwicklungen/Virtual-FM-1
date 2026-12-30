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

### 0.10.3 — hardware handoff and Logic diagnostics

0.10.2 still failed the Logic instrument search after a rescan. Two components
shared aumu/Fm1c/Jscn and the bundle ID. Logic recorded version 2560 (0.10.0)
while auval opened 2562 (0.10.2). The last per-plugin scan reported one
unscanned AU. The system-wide 0.10.0 was backed up and removed from the
Components folder. No global Logic preferences or AU caches were deleted.
The installed user AU now validates as 2563 and advertises eight stereo pairs.
This establishes AU registration and rendering, not Logic menu visibility.

#### Handoff

1. Choose SKIFF. Use Connect FM-1, select both MIDI ports, Test connection,
   then Import Project from FM-1. The firmware's LIST operation stops playback
   and may persist pending edits. No flashing or device restore is requested.
   INFO, manifest, offsets, sizes and CRCs are checked on a worker. Cancellation
   leaves the active project untouched. The staging engine is swapped only on
   success. Backup JSON remains available. Manual sample slices and mix metadata
   can be absent from the source protocol. USB transfer still needs real hardware.
2. Internal Sequencer accepts Play / Stop. DAW MIDI stops internal playback,
   temporarily assigns channels 1–6 to parts 1–6 and filters host clock/start.
   Switch back to restore project channel settings. Stop clears held notes.
3. Stereo Master is the default even when the AU opens all buses. For Separate
   Tracks + FX, select eight stereo outs and add seven auxes. Master 1–2 is
   silent, tracks occupy 3–14, wet FX 15–16. If a pair is unavailable the
   original master plays instead. Dry stems plus wet FX cannot reproduce the
   nonlinear limiter, master gain, speaker EQ or global performance processing.
4. Save the Logic project. Live capture flushes pending patterns and settings
   into simulated storage and rolls back the running instance in place.
   The plugin stores a CRC, flash image and both mode flags. Old flash-only
   projects remain readable. A failed live capture falls back to persisted
   flash with a warning. A full Logic quit/reopen test is still required.
5. Export Song to DAW writes SMF type 1, 960 PPQ, one tempo track plus six parts.
   The isolated native sequencer runs SONG ONCE up to the chosen 4/4 bar limit.
   The starting tempo is fixed in the conductor track. Notes and emitted CCs
   are captured. Keep the saved SKIFF state alongside MIDI for samples, sound
   changes, locks and non-CC modulation. DAW MIDI cannot replay all such changes.
6. WAV export creates a new folder under the chosen parent. One render writes
   six stereo tracks, wet return and alternative master with a common tail.
   Choose 44.1/48/88.2/96 kHz and 16/24-bit PCM or 32-bit float. Float preserves
   peaks over unity. A long export can delay closing the editor while it joins.

#### Test scope and remaining work

Local arm64 tests cover the USB mock (22 requests), six isolated native MIDI
parts, channel 7 silence, sustain, CC123, stop, live tempo capture, instance
isolation, deterministic one-bar MIDI and eight WAV files at 44.1/16, 48/24
and 96/32. The native AU host exercises 8 → 1 → 3 → 8, including 48 kHz, and
a process-local diagnostic factory checks master/stem exclusivity plus JUCE
state roundtrip. Run bash scripts/test-skiff-au.sh after the Release build.
Live snapshot copying and firmware storage still take the engine mutex and
may interrupt real-time playback. Save and export with transport stopped.

The original editor is not embedded yet. In the pinned source web/editor.html
uses navigator.requestMIDIAccess and paired SysEx ports. web/emu/felucca_web.c
omits ed_service from web_frame. The build disables JUCE_WEB_BROWSER. A local
WebView needs an instance-bound in-memory dispatcher and a restricted port
shim that excludes physical MIDI, OTA and device restore. Review LICENSING.md,
LICENSES and web/FUKIAI-LICENSE.txt before embedding assets. No web assets
were redistributed in this version.

### 0.10.4 — fixed AU layout for Logic

Logic now found 0.10.3, but offered Stereo, 16 x Stereo and 25 x Stereo.
The user saw a blank plug-in window. Explicit native requests for 16 and
25 pairs both returned -10868 (format not supported). The same binary
created a 1180 x 830 Cocoa editor under a native test host with eight pairs.
A writable AU ElementCount tells Logic it can change the number of buses,
without communicating our eight-pair limit. The earlier dynamic configuration
therefore passed valid-count tests but failed to cover Logic's actual requests.

Use the same identity and eight fixed stereo pairs. JUCE enables all eight
in AUv2. The internal routing switch still defaults to the processed master.
The host test now checks read-only output count, rejection of 16/25, Cocoa
editor creation, stereo-only pulls, reverse-order multi-bus pulls, 31/128/256/512
frames and 44.1/48/96 kHz. After installation, run
`FM1_NO_DEVICE=1 build-skiff-local/au_host` without arguments to exercise
the registered AU; the build test otherwise loads the binary directly.
A Cocoa view in this test does not verify its display inside Logic.

Local 0.10.4 results: auval passed, the registered component reported 0xA04,
the Cocoa editor opened at 1180 x 830, and both routing tests and processor
state roundtrips passed. GitHub SKIFF CI run 52610448905 passed for 0.10.3.

### 0.10.5 — Follow Hardware and automatic MIDI selection

When there is one matching FM-1 input/output name pair, the SKIFF panel
selects it and collapses both menus. MIDI ports... exposes the selectors.
Ambiguous names require a manual choice. Import checks INFO itself, so Test
connection is optional. No import is triggered by discovery or follow.

Click Follow Hardware in the instance that should receive changes. Wait for
Following track, then turn PRESETS. Each part's initial sound is a baseline.
A change to the selected track loads its sound into the corresponding part
of this instance, leaving the sequence and mixer in place. Switching tracks
alone does not copy an unchanged sound. Stop Following keeps the latest
sound. Closing the editor stops follow by default and retains the latest sound.
Enable Keep following when closed to keep polling until Stop Following.
This opt-in belongs to the running instance and is never saved in a project.
Switching firmware, replacing/restoring the project or losing the connection
ends follow. Project restore never automatically takes over a device.
One instance per plug-in process can follow. Separate AU host processes do
not share that guard.

Follow only sends INFO, empty TRACK, TRACK_DUMP and track FM6_GET queries.
No LIST, writes, WATCH or transport commands. The selected sound is polled
about every 120 ms plus USB latency. Intermediate changes can be skipped.
The current implementation expects SKIFF 2.8's 148 parameters. It mirrors
sample selection, not sample bytes. Import the project first for matching
user sample slots. Custom DRUM-X lane edits require a fresh import. Native
preset loading may release sounding notes. This mode does not route MIDI
notes or automatically change the Internal Sequencer / DAW MIDI setting.

Local read-only check on LOOM-8 FM-1 (FELUCCA v2.8): retrieved six sounds
including a 128-byte FM6 patch, rejected truncated data, ignored level-only
changes, verified independent engines and denied a second follower. Run
`bash scripts/test-skiff-follow.sh INPUT_ID OUTPUT_ID` after building the AU
and probe. The physical PRESETS knob and audible result in Logic require
a hands-on check.

The test editor auto-selected LOOM-8 FM-1 and verified both close behaviours
with a physical device (`FM1_CHECK_FOLLOW=1 bash scripts/test-skiff-au.sh`).
The installed AU passed auval, Cocoa view and eight-bus rendering tests.

### 0.10.6 — offline SKIFF editor on macOS

Select SKIFF, load a project if desired and click Open SKIFF Editor. Back to
Project returns to the USB, export and routing controls. The local view
automatically opens a private port to this instance. Its Connect/Disconnect
control affects only the editor link. Follow Hardware remains an explicit,
separate opt-in. The JUCE keyboard uses the selected SKIFF part. In Internal
Sequencer mode external notes are filtered before adding local audition notes.

The original editor runs inside a JUCE NSViewComponent hosting WKWebView.
The source is packaged from the pinned checkout at build time with local fonts,
notices and a private JS transport. No physical MIDI ports or external scripts
are exposed to the page. A bounded SysEx adapter calls the firmware editor
handler against the processor's relocated state. WATCH pushes are polled at
20 Hz. DAW MIDI mode blocks transport starts and enforces six MIDI channels.
Desktop non-macOS builds do not embed this view.

Browser Library entries are temporary. Copy sounds to user slots before
leaving the editor, then save the DAW project. Use the existing native panel
for backup import, hardware transfers and song/stem export. Screen casting,
microphone recording, browser downloads, OTA and raw backup restore are
excluded. SKIFF parameter locks still need the original project for playback.

Local checks on arm64:
- Native editor test: malformed input, track selection, preset, FM6, sample
  metadata, mixer, song, step editing, transport, WATCH and state restore.
- Node test: offline packaging, two isolated ports, requests and pushes.
- bash scripts/test-skiff-web.sh: real WebKit connected to native code without
  hardware, all nine tabs opened, track 5 selected, edited tempo (153 BPM)
  restored in a fresh processor from the DAW state.
- bash scripts/test-skiff-au.sh and installed auval: 0xA06, eight stereo
  outputs, Cocoa editor, 44.1/48/96 kHz and master/stem exclusivity passed.

Logic checklist: save current work, relaunch Logic and open an empty project
first. This resolved the user's 0.10.5 discovery issue. Open a new instance,
test the sample file chooser and an actual sound edit, save and reopen offline,
then verify multiple instances and mixer auxes. Compare a real arrangement
with its MIDI and WAV exports. Heavy editor or storage operations still use
the engine mutex; real-time behaviour under load is not certified.
