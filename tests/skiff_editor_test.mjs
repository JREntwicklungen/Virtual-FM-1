// SPDX-License-Identifier: GPL-3.0-only
// node tests/skiff_editor_test.mjs /path/to/packaged/editor.html
import { strict as assert } from "node:assert";
import { readFileSync } from "node:fs";
import { Script, runInNewContext } from "node:vm";

const html = readFileSync(process.argv[2], "utf8");
const sources = [...html.matchAll(/<script>([\s\S]*?)<\/script>/g)];
assert.equal(sources.length, 1);
const src = sources[0][1];
new Script(src); // Syntax including UI code
assert.equal(html.match(/data:font\/ttf;base64,/g)?.length, 3);
assert.match(html, /default-src 'none'/);
assert.match(html, /SIL OPEN FONT LICENSE/i);
assert.match(html, /libInit\(\).then\(connect\)/);
assert.doesNotMatch(html, /requestMIDIAccess|mediaDevices|WebAssembly\.|fetch\(|import\(|href="https?:|makeMockDevice|data-tab="screen"/);

const bridge = readFileSync(new URL("../scripts/skiff-midi.js", import.meta.url), "utf8");
assert(src.includes(bridge));
function instance() {
    const sent = [], pushes = [];
    const window = { webkit:{messageHandlers:{skiff:{postMessage: a => sent.push([...a])}}} };
    const protocol = src.slice(src.indexOf("/*PROTO-BEGIN*/"),src.indexOf("/*PROTO-END*/"));
    const {access, portPairs, Link, req} = runInNewContext(protocol+"\n"+bridge+
        "\n({access:skiffLocalAccess,portPairs,Link,req})", {window,setTimeout,clearTimeout});
    const pairs = portPairs(access);
    assert.equal(pairs.length,1);
    const [input,output] = pairs[0];
    const link = new Link(bytes => output.send(bytes), {onPush: f => pushes.push(f.cmd)});
    input.onmidimessage = e => link.receive(e.data);
    return {link,output,req,sent,pushes,receive:window.skiffReceive};
}

const a = instance(), b = instance();
const frame = (cmd, ...args) => [240,125,70,76,cmd,...args,247];
const awaiting = a.link.request(a.req.info());
assert.deepEqual(a.sent,[frame(1)]);
assert.deepEqual(b.sent,[]);
b.receive(frame(1,1));
a.receive(frame(23,1));
a.receive(frame(1,255));
assert.equal(a.link.idle,false);
a.receive(frame(1,7,5));
assert.deepEqual([...(await awaiting)],[7,5]);
assert.deepEqual(a.pushes,[23]);
assert.deepEqual(b.pushes,[]);
for(const wrong of [[144,60,99], frame(0),frame(65),frame(66),frame(67),frame(83),frame(84),
                    frame(1,128),frame(3,-1),frame(3,3.3),frame(2).slice(1)]) {
    assert.throws(()=>a.output.send(wrong));
}
assert.deepEqual(a.sent,[frame(1)]);
console.log("Offline SKIFF editor: packaging, SysEx transport, request/reply, pushes and isolation passed");
