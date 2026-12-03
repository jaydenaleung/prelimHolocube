// The C++ standard library (libc++ + libc++abi) for sketches, built from the sources that ship with Zig.
//
// `zig c++` would normally build this itself at link time, but Zig 0.13 fails for wasm32-wasi (it compiles
// shared_mutex.cpp, which needs threads). So the simulator builds its own archive, once, from Zig's lib/libcxx and
// lib/libcxxabi, leaving out what needs threads (WASI has none) or a stack unwinder (WebAssembly exceptions are not
// available here: shim/cxxabi_sim.cpp provides __cxa_throw and friends instead).
//
// Headers come from `zig c++` itself, so the defines (ABI namespace, no-threads, ...) are the same for the sketch and
// for this archive.
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import crypto from 'node:crypto';

// thread / synchronisation code (no threads on WASI), and the parts of libc++abi that need an unwinder
const SKIP = new Set([
  'libcxx/atomic', 'libcxx/barrier', 'libcxx/condition_variable', 'libcxx/condition_variable_destructor', 'libcxx/future',
  'libcxx/mutex', 'libcxx/mutex_destructor', 'libcxx/shared_mutex', 'libcxx/thread',
  'libcxxabi/cxa_exception', 'libcxxabi/cxa_personality', 'libcxxabi/cxa_thread_atexit', 'libcxxabi/cxa_noexception',
]);

export function libcxxPaths(zig) {
  const lib = path.join(path.dirname(zig), 'lib');
  return { lib, cxx: path.join(lib, 'libcxx'), abi: path.join(lib, 'libcxxabi') };
}

function sources(zig) {
  const { cxx, abi } = libcxxPaths(zig);
  const list = [];
  const add = (dir, tag) => {
    for (const f of fs.readdirSync(dir).filter((x) => x.endsWith('.cpp')).sort()) {
      const id = `${tag}/${f.replace(/\.cpp$/, '')}`;
      if (!SKIP.has(id)) list.push({ id, file: path.join(dir, f) });
    }
  };
  add(path.join(cxx, 'src'), 'libcxx');
  add(path.join(cxx, 'src', 'ryu'), 'libcxx/ryu');
  add(path.join(abi, 'src'), 'libcxxabi');
  return list;
}

/** Flags for the archive. RTTI on (libc++abi needs it, and the ESP32's own libstdc++ is built with it too). */
export function libcxxFlags(zig) {
  const { cxx, abi } = libcxxPaths(zig);
  return ['-x', 'c++', '-target', 'wasm32-wasi', '-std=gnu++2a', '-O2', '-fexceptions', '-frtti', '-w',
    '-ffunction-sections', '-fdata-sections', '-DNDEBUG',
    '-D_LIBCPP_BUILDING_LIBRARY', '-DLIBCXX_BUILDING_LIBCXXABI', '-D_LIBCXXABI_BUILDING_LIBRARY', '-D_LIBCXXABI_HAS_NO_THREADS',
    '-I', path.join(cxx, 'src'), '-I', path.join(abi, 'src')];
}

async function pool(items, n, fn) {
  const results = new Array(items.length);
  let next = 0;
  const worker = async () => { while (next < items.length) { const i = next++; results[i] = await fn(items[i], i); } };
  await Promise.all(Array.from({ length: Math.min(n, items.length) }, worker));
  return results;
}

/** Build (or reuse) libcxx-sim.a. @returns {Promise<{ok, archive?, log, cached, ms}>} */
export async function buildLibcxx({ zig, run, env, buildDir, onProgress = () => {} }) {
  const t0 = Date.now();
  const files = sources(zig);
  const flags = libcxxFlags(zig);
  let zigStamp = '';
  try { zigStamp = String(fs.statSync(zig).size) + ':' + String(fs.statSync(zig).mtimeMs); } catch { /* ignore */ }
  const key = crypto.createHash('sha256').update([zig, zigStamp, flags.join(' '), ...files.map((f) => f.id)].join('\n')).digest('hex').slice(0, 16);
  const outDir = path.join(buildDir, `lib-cxx-${key}`);
  const archive = path.join(outDir, 'libcxx-sim.a');
  if (fs.existsSync(archive)) return { ok: true, archive, log: '', cached: true, ms: Date.now() - t0 };

  // private directory, renamed into place when complete (parallel builds never see a partial archive)
  const work = `${outDir}.${process.pid}-${Math.random().toString(36).slice(2, 8)}.tmp`;
  const rmWork = () => { try { fs.rmSync(work, { recursive: true, force: true }); } catch { /* ignore */ } };
  fs.mkdirSync(work, { recursive: true });
  onProgress(`building the C++ standard library (one-time, ${files.length} files) ...`);
  let done = 0;
  const results = await pool(files, Math.max(2, Math.min(8, os.cpus().length)), async (f) => {
    const obj = path.join(work, f.id.replace(/\//g, '_') + '.o');
    const r = await run(zig, ['c++', ...flags, '-c', f.file, '-o', obj], { env, cwd: work });
    done++;
    if (done % 15 === 0 || done === files.length) onProgress(`building the C++ standard library: ${done}/${files.length}`);
    return { ...f, obj, ...r };
  });
  const failed = results.filter((r) => r.code !== 0);
  if (failed.length) {
    rmWork();
    return { ok: false, log: `the C++ standard library failed to build (${failed.length} files):\n` + failed.map((f) => `--- ${f.id}\n${f.out}`).join('\n'), cached: false, ms: Date.now() - t0 };
  }
  const ar = await run(zig, ['ar', 'rcs', path.join(work, 'libcxx-sim.a'), ...results.map((r) => r.obj)], { env, cwd: work });
  if (ar.code !== 0) { rmWork(); return { ok: false, log: ar.out, cached: false, ms: Date.now() - t0 }; }
  try { fs.renameSync(work, outDir); } catch (e) {
    if (fs.existsSync(archive)) rmWork();
    else { fs.rmSync(outDir, { recursive: true, force: true }); fs.renameSync(work, outDir); }
  }
  onProgress(`C++ standard library built in ${((Date.now() - t0) / 1000).toFixed(1)} s`);
  return { ok: true, archive, log: '', cached: false, ms: Date.now() - t0 };
}
