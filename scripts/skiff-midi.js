// SPDX-License-Identifier: GPL-3.0-only
// One private MIDI pair per WKWebView. Never open or enumerate a system port.
const skiffLocalAccess = (() => {
  const valid = a => Array.isArray(a) && a.length >= 6 && a.length <= 4096 &&
    a[0] === 240 && a[1] === 125 && a[2] === 70 && a[3] === 76 && a[a.length - 1] === 247 &&
    a.slice(4, -1).every(b => Number.isInteger(b) && b >= 0 && b <= 127);
  const input = {name: "Virtual FM-1", id: "local-in", state: "connected", type: "input", onmidimessage: null};
  const output = {
    name: input.name, id: "local-out", state: "connected", type: "output",
    send(data) {
      const frame = Array.from(data);
      if (!valid(frame) || !((frame[4] >= 1 && frame[4] <= 39) || frame[4] === 64 ||
          (frame[4] >= 68 && frame[4] <= 82))) throw new Error("Unsupported local editor command");
      window.webkit.messageHandlers.skiff.postMessage(frame);
    }
  };
  window.skiffReceive = frame => {
    if (valid(frame) && input.onmidimessage) input.onmidimessage({data: Uint8Array.from(frame)});
  };
  return {sysexEnabled: true, inputs: new Map([[input.id,input]]), outputs: new Map([[output.id,output]])};
})();
