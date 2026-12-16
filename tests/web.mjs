import { strict as assert } from 'node:assert';
import { readFile } from 'node:fs/promises';
import { createEngine } from '../docs/engine.mjs';
import { initial, versions, rays, legal, play, cross, outcome } from '../docs/rules.mjs';

const choose = await createEngine(await readFile(new URL('../docs/engines.wasm', import.meta.url)));
const board = initial();
assert.equal(board.reduce((n, v, a) => v !== 1 ? n : n + rays(board, a)
  .reduce((count, b) => count + rays(board, b, a).length, 0), 0), 1232);
assert(legal(board, 1, [2, 26, 2]));
assert(legal(board, 1, [16, 24, 8]));
assert(!legal(board, 1, [2, 58, 2]));
assert.deepEqual(cross(board, 7), [7, 6, 15]);
const blocked = board.map(v => v || 3);
assert.equal(outcome(blocked, 1)[0], '平局');
for (const { id, label } of versions) {
  const start = performance.now();
  for (const side of [1, 2]) {
    const current = initial();
    if (side === 2) play(current, 1, [2, 26, 2]);
    const move = choose(id, current, side, side);
    assert(legal(current, side, move), `${label}: illegal move ${move}`);
    assert.equal(choose(id, blocked, side, 57), null);
  }
  console.log(`${label} — legal as both sides (${Math.round(performance.now()-start)} ms)`);
}
for (let turn = 1; !outcome(board, 1); turn++) {
  const side = turn % 2 ? 1 : 2;
  const move = choose(turn % 2 ? 20 : 10, board, side, turn);
  assert(legal(board, side, move));
  play(board, side, move);
  assert.equal(board.filter(v => v === 3).length, turn);
  assert(turn <= 56);
}
console.log('Full game completed.');
