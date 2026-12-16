import { createEngine } from './engine.mjs';

let choose;
self.onmessage = async ({ data: { version, board, side, turn } }) => {
  try {
    if (!choose) {
      const res = await fetch(new URL('./engines.wasm', import.meta.url));
      if (!res.ok) throw new Error(`Engine HTTP ${res.status}`);
      choose = await createEngine(await res.arrayBuffer());
    }
    const start = performance.now();
    const move = choose(version, board, side, turn);
    self.postMessage({ move, ms: Math.round(performance.now() - start) });
  } catch (error) {
    self.postMessage({ error: error.message });
  }
};
