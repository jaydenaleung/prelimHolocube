// File <-> page sync: disk changes reach the page as events, Save writes back (keeping line endings), conflicts refused.
import test from 'node:test';
import assert from 'node:assert/strict';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import { startServer } from '../tools/server.js';
import { PINS } from './helpers.js';

const V1 = 'void setup() {\r\n  Serial.println("v1");\r\n}\r\nvoid loop() { delay(10); }\r\n';   // CRLF, like a Windows IDE

async function withServer(fn) {
  const dir = fs.mkdtempSync(path.join(os.tmpdir(), 'holo-sync-'));
  const sketchPath = path.join(dir, 'sync.ino');
  fs.writeFileSync(sketchPath, V1);
  const srv = await startServer({ sketchPath, pins: PINS, pinsSource: 'test', pinsFile: null, layerPitch: 2.5, port: 0 });
  const base = srv.url.slice(0, -1);
  try { await fn({ dir, sketchPath, base }); } finally { srv.server.close(); fs.rmSync(dir, { recursive: true, force: true }); }
}

/** Subscribe to /api/events; returns next(pred) that resolves with the first event matching pred. */
async function events(base) {
  const ctrl = new AbortController();
  const res = await fetch(base + '/api/events', { signal: ctrl.signal });
  assert.equal(res.headers.get('content-type'), 'text/event-stream');
  const reader = res.body.getReader();
  const dec = new TextDecoder();
  let buf = '';
  const queue = [];
  const next = async (pred = () => true, ms = 4000) => {
    const until = Date.now() + ms;
    for (;;) {
      const i = queue.findIndex(pred);
      if (i >= 0) return queue.splice(i, 1)[0];
      if (Date.now() > until) throw new Error('no matching event; got ' + JSON.stringify(queue));
      const r = await Promise.race([reader.read(), new Promise((ok) => setTimeout(() => ok({ timeout: true }), until - Date.now()))]);
      if (r.timeout) continue;
      if (r.done) throw new Error('event stream ended');
      buf += dec.decode(r.value, { stream: true });
      let k;
      while ((k = buf.indexOf('\n\n')) >= 0) {
        const chunk = buf.slice(0, k); buf = buf.slice(k + 2);
        const data = chunk.split('\n').filter((l) => l.startsWith('data: ')).map((l) => l.slice(6)).join('\n');
        if (data) queue.push(JSON.parse(data));
      }
    }
  };
  return { next, close: () => ctrl.abort() };
}

const put = (base, body) => fetch(base + '/api/sketch', { method: 'PUT', headers: { 'Content-Type': 'application/json' }, body: JSON.stringify(body) });

test('the page gets the sketch with \\n line endings and an event when the file changes on disk', async () => {
  await withServer(async ({ sketchPath, base }) => {
    const cfg = await (await fetch(base + '/api/config')).json();
    assert.equal(cfg.source, V1.replace(/\r\n/g, '\n'));
    const ev = await events(base);
    const hello = await ev.next((e) => e.type === 'hello');
    assert.equal(hello.source, cfg.source);
    const v2 = V1.replace('v1', 'v2');
    fs.writeFileSync(sketchPath, v2);                             // e.g. saved from the Arduino IDE
    const e = await ev.next((x) => x.type === 'file');
    assert.equal(e.source, v2.replace(/\r\n/g, '\n'));
    assert.equal(e.sibling, false);
    ev.close();
  });
});

test('a header next to the sketch changing is reported (so the page can rebuild)', async () => {
  await withServer(async ({ dir, base }) => {
    const ev = await events(base);
    await ev.next((e) => e.type === 'hello');
    fs.writeFileSync(path.join(dir, 'config.h'), '#define N 3\n');
    const e = await ev.next((x) => x.type === 'file');
    assert.equal(e.sibling, true);
    fs.writeFileSync(path.join(dir, 'notes.txt'), 'ignored');
    await assert.rejects(ev.next((x) => x.type === 'file', 600), /no matching event/, 'unrelated files are ignored');
    ev.close();
  });
});

test('Save writes the editor back, keeping CRLF, and refuses to overwrite a change made on disk meanwhile', async () => {
  await withServer(async ({ sketchPath, base }) => {
    const loaded = V1.replace(/\r\n/g, '\n');
    const edited = loaded.replace('v1', 'edited in the page');
    const r = await put(base, { source: edited, base: loaded });
    assert.equal(r.status, 200);
    assert.equal(fs.readFileSync(sketchPath, 'utf8'), edited.replace(/\n/g, '\r\n'), 'line endings of the file are kept');

    // someone edits the file on disk; the page still thinks the file is `edited`
    fs.writeFileSync(sketchPath, 'void setup() {}\nvoid loop() {}\n');
    const stale = await put(base, { source: edited + '// more\n', base: edited });
    assert.equal(stale.status, 409);
    const j = await stale.json();
    assert.equal(j.conflict, true);
    assert.equal(j.source, 'void setup() {}\nvoid loop() {}\n', 'the current file comes back');
    assert.equal(fs.readFileSync(sketchPath, 'utf8'), 'void setup() {}\nvoid loop() {}\n', 'nothing was written');

    const forced = await put(base, { source: 'X\n', base: edited, force: true });
    assert.equal(forced.status, 200);
    assert.equal(fs.readFileSync(sketchPath, 'utf8'), 'X\n');
    assert.deepEqual(fs.readdirSync(path.dirname(sketchPath)).filter((f) => f.endsWith('.tmp')), [], 'no temp files left');
  });
});
