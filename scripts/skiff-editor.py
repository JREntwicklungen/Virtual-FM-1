#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Package the pinned Skiff editor for a local WKWebView. No upstream writes."""
import base64
import html
from pathlib import Path
import re
import sys


def package(source):
    web = source / "web"
    page = (web / "editor.html").read_text(encoding="utf-8")
    bridge = Path(__file__).with_name("skiff-midi.js").read_text(encoding="utf-8")

    def change(old, new=""):
        nonlocal page
        if page.count(old) != 1:
            raise ValueError(f"Unrecognized editor revision near {old[:70]}")
        page = page.replace(old, new)

    def cut(start, end, new=""):
        i = page.index(start)
        change(page[i:page.index(end, i)], new)

    change('<meta charset="utf-8">', """<meta charset="utf-8">
<!-- Local Virtual FM-1 adaptation of SKIFF by illuminus5. -->
<meta http-equiv="Content-Security-Policy" content="default-src 'none'; script-src 'unsafe-inline'; style-src 'unsafe-inline'; font-src data:; img-src data: blob:; media-src blob:; base-uri 'none'; form-action 'none'">""")
    for path in ("fukiai.ttf", "fonts/BarlowCondensed-Medium.ttf", "fonts/BarlowCondensed-Bold.ttf"):
        data = base64.b64encode((web / path).read_bytes()).decode("ascii")
        change(f'url("{path}")', f'url("data:font/ttf;base64,{data}")')

    cut('  <p class="dim"><a href="../installer/', '  <!-- always visible',
        '  <p class="dim">Virtual FM-1 &middot; Local project</p>\n')
    page = re.sub(r'<a href="[^"]+"[^>]*>([^<]*)</a>', r'\1', page)
    licenses = [source / "LICENSE", web / "FUKIAI-LICENSE.txt", web / "fonts/OFL.txt"]
    notices = "\n\n".join(html.escape(f.read_text(encoding="utf-8")) for f in licenses)
    change('</footer>', f'<details><summary>GPL, Fukiai and Barlow licenses</summary><pre style="white-space:pre-wrap">{notices}</pre></details></footer>')

    # Screen casting would launch another engine. Archive operations belong to
    # the native panel. Input recording belongs to the DAW, keep sample files.
    cut('      <button role="tab" data-tab="screen"', '      <button role="tab" data-tab="settings"')
    cut('  <section class="panel" id="p-screen"', '  <section class="panel" id="p-settings"')
    change('"projects", "screen", "settings"', '"projects", "settings"')
    cut('    <div id="backup-panel"', '  </section>')
    change('  renderBackup();')
    cut('/* Complete archives remain', 'async function readMotion(')
    cut('/* ---- recording: the computer', '/* ---- trimming:', 'const recActive = () => false;\n')
    cut('  ++recEpoch;', '  if (rec) recStop();')
    change('  if (rec) recStop();')
    cut("/* a slot's recording row:", '/* (#21) a sound')
    change('d.asKit ? "" : recRow(k)', '""')
    cut('/* --------------------------------------------------------- (Skiff Studio) the Screen tab',
        '$("connect").addEventListener', 'function scrLive(){return false;}\n')
    change('scrSent(d); ')
    change('        onCast: (a) => scrRecord(a),')
    for call in ('pnlBuild();', 'scrDisconnected();', 'scrLoaded(d);'):
        change(call)

    cut('function makeMockDevice(', '/* Optional preferences:')
    cut('const QS = new URLSearchParams', '/* -------------------------------------------------------------- state',
        bridge + '\n')
    cut('  if (!MOCK && !navigator.requestMIDIAccess)', '  $("connect").disabled')
    cut('      if (MOCK)', '      access.onstatechange', '      access = skiffLocalAccess;\n')
    change('libInit();\nif (!MOCK && !navigator.requestMIDIAccess) sayK("nomidi");',
           'libInit().then(connect);')
    # WebKit is intentionally ephemeral. Keep the two distinct destinations
    # clear and retain imports without presenting unavailable browser downloads.
    for button in ("savefile", "libexport", "libexp1", "bkexport", "fm6export"):
        change(f'<button id="{button}"', f'<button hidden disabled id="{button}"')
    change('<div id="libpane">', '<div id="libpane"><p class="dim" data-t="sessionHelp"></p>')
    change('<span data-t="foot"></span>', '')
    change('let lang = (navigator.language', """
Object.assign(TEXT.en, {
  sessionHelp: "The session library clears when this editor closes or reloads. Copy sounds to a user slot and save your DAW project to keep them.",
  noLibDB: "(session only)", library: "Session library", saveToLib: "Add current sound",
  fm6Keep: "Send the voice to a track, then save your DAW project.",
  deviceDisplayHelp: "Display settings apply to the emulated device in this instance.",
  deviceFavHelp: "Store a sound in a user slot to mark it as a favorite.",
  bank: "User slots in this instance", toSlot: "To user slot", importBank: "Import bank to this instance",
  putDone: "Copied to user slot ", storedSlot: "Stored in user slot ",
  savedOn: "Saved in this instance", savedHelp: "Save the DAW project to keep this instance.",
  needDevice: "Connect to the local engine to edit.", nodevice: "Local engine unavailable.",
  connecting: "Opening local engine", ready: "Connected to local engine",
  fm6NeedDevice: "Connect to the local engine to edit 6-OP FM voices.",
  bankConnect: "Connect to the local engine to view user slots.",
  smpHelp: "Choose files. Drag waveform ends to trim and use the wheel to zoom. Each slot holds up to 16 sounds, about 7 seconds total.",
  auditioned: "Auditioning with the current sequence: ", loadedUser: "Loaded sound: ",
  confirmInit: "Reset this sound to its defaults and keep the sequence?",
  confirmLoadFile: 'Replace the current sound with "{name}"?'
});
Object.assign(TEXT.ja, {
  sessionHelp: "ライブラリは画面を閉じると消えます。音色をユーザースロットにコピーして DAW のプロジェクトを保存してください。",
  library: "一時ライブラリ", noLibDB: "（一時保存）", bank: "このインスタンスのユーザースロット",
  smpHelp: "ファイルを選択し、波形の両端でトリム、ホイールで拡大。1枠に16音、合計約7秒。"
});
let lang = (navigator.language""")
    # loadHTMLString has an opaque origin. Rewriting history can throw SecurityError.
    change('  if (location.hash !== "#" + name) history.replaceState(null, "", location.pathname + location.search + "#" + name);')
    for forbidden in ('navigator.requestMIDIAccess', 'navigator.mediaDevices', 'fetch(', 'import(', 'WebAssembly.', 'href="http'):
        if forbidden in page:
            raise ValueError(f"Unexpected online or hardware capability: {forbidden}")
    return page


if __name__ == "__main__":
    src, dst = map(Path, sys.argv[1:])
    dst.parent.mkdir(parents=True, exist_ok=True)
    dst.write_text(package(src), encoding="utf-8")
