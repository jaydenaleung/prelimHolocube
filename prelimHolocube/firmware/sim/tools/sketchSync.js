// Keeps the page and the sketch file on disk in step.
//   * watches the sketch's folder; when the .ino (or a header / .c / .cpp next to it) changes, every connected page
//     gets a server-sent event with the new text
//   * saves the page's editor back to the .ino, keeping the file's line endings, written atomically
//
// Text sent to the page always uses "\n" (a browser textarea does the same), so comparisons on the page are exact.
import fs from 'node:fs';
import path from 'node:path';

const SIBLING_RE = /\.(h|hh|hpp|c|cc|cpp)$/i;
const toLF = (s) => s.replace(/\r\n?/g, '\n');

export function createSketchSync(sketchPath, { debounceMs = 120 } = {}) {
  const dir = path.dirname(sketchPath);
  const base = path.basename(sketchPath);
  const clients = new Set();
  let last = safeRead();           // text last sent to pages / last known on disk
  let timer = null, siblingChanged = false, watcher = null;

  function safeRead() {
    try { return toLF(fs.readFileSync(sketchPath, 'utf8')); } catch { return null; }
  }

  function broadcast(msg) {
    const line = `data: ${JSON.stringify(msg)}\n\n`;
    for (const res of clients) { try { res.write(line); } catch { clients.delete(res); } }
  }

  // editors save in several steps (truncate + write, or write temp + rename): wait until the folder is quiet
  function onChange(_ev, name) {
    if (name && name !== base && !SIBLING_RE.test(name)) return;
    if (name && name !== base) siblingChanged = true;
    clearTimeout(timer);
    timer = setTimeout(() => {
      const text = safeRead();
      const sib = siblingChanged;
      siblingChanged = false;
      if (text == null) return;                               // mid-rename, or deleted: wait for the next event
      if (text === last && !sib) return;
      last = text;
      broadcast({ type: 'file', name: base, source: text, sibling: sib, t: Date.now() });
    }, debounceMs);
  }

  try { watcher = fs.watch(dir, { persistent: false }, onChange); } catch { watcher = null; }
  const ping = setInterval(() => { for (const res of clients) { try { res.write(': ping\n\n'); } catch { clients.delete(res); } } }, 25000);
  ping.unref();

  return {
    watching: !!watcher,
    read() { const t = safeRead(); if (t != null) last = t; return t ?? ''; },

    subscribe(res) {
      clients.add(res);
      res.write(`data: ${JSON.stringify({ type: 'hello', name: base, watching: !!watcher, source: this.read() })}\n\n`);
      res.on('close', () => clients.delete(res));
    },

    /** Write `source` to the sketch. Refuses (ok:false, conflict) if the file is no longer `baseText`, unless force. */
    save(source, baseText, force = false) {
      const raw = fs.readFileSync(sketchPath, 'utf8');
      const current = toLF(raw);
      if (!force && baseText != null && current !== toLF(baseText)) return { ok: false, conflict: true, source: current };
      const eol = /\r\n/.test(raw) ? '\r\n' : '\n';
      const out = toLF(source).replace(/\n/g, eol);
      const tmp = path.join(dir, `.${base}.${process.pid}.tmp`);
      fs.writeFileSync(tmp, out);
      try { fs.renameSync(tmp, sketchPath); } catch (e) {
        // Windows refuses to rename over a file another program holds open: fall back to writing in place
        fs.rmSync(tmp, { force: true });
        if (e.code !== 'EPERM' && e.code !== 'EBUSY' && e.code !== 'EACCES') throw e;
        fs.writeFileSync(sketchPath, out);
      }
      last = toLF(source);
      broadcast({ type: 'file', name: base, source: last, sibling: false, saved: true, t: Date.now() });
      return { ok: true, source: last };
    },

    stop() {
      clearInterval(ping); clearTimeout(timer);
      if (watcher) watcher.close();
      for (const res of clients) { try { res.end(); } catch { /* gone */ } }
      clients.clear();
    },
  };
}
