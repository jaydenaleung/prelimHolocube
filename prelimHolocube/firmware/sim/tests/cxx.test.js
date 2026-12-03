// The C++ standard library: libc++ built for the simulator, the same language level and flags as arduino-esp32 3.x.
import test from 'node:test';
import assert from 'node:assert/strict';
import { HAVE_ZIG, FIX, runSketch } from './helpers.js';

const skip = HAVE_ZIG ? false : 'zig not installed';

test('STL containers, iostream, chrono, random, regex, std::function, unique_ptr work in a sketch', { skip }, async () => {
  const run = await runSketch(FIX('cxx_std.ino'), { untilS: 2 });
  const lines = run.serial.map((s) => s.line);
  const kv = Object.fromEntries(lines.flatMap((l) => [...l.matchAll(/(\w+)=(\S+)/g)].map((m) => [m[1], m[2]])));
  assert.equal(kv.cout, '42', 'std::cout reaches Serial');
  assert.equal(kv.fmt, '3.5,ff');
  assert.ok(Math.abs(+kv.chrono - 250) <= 2, `steady_clock follows virtual time (${kv.chrono} ms)`);
  assert.equal(kv.dice, '1');
  assert.equal(kv.sorted, '1259');
  assert.equal(kv.map, 'a');
  assert.equal(kv.area, '9');
  assert.equal(kv.fn, '42');
  assert.deepEqual([kv.opt, kv.var, kv.sum, kv.set, kv.um, kv.dq, kv.pq, kv.sv, kv.at, kv.bits, kv.stoi, kv.min],
    ['5', '2.5', '6', '1', '9', '2', '8', '4', '4', '10100101', '-17', '3']);
  assert.equal(kv.regex, '1,123');
  // a throw ends the run with the exception's type and what(); catch blocks cannot run in the simulator
  assert.ok(lines.includes('THROW'));
  assert.ok(!lines.includes('caught') && !lines.includes('not reached'));
  assert.equal(run.result.reason, 'crash');
  assert.match(run.result.message, /C\+\+ exception thrown: std::out_of_range \("vector"\)/);
  assert.match(run.result.message, /cannot run catch blocks/);
});
