// Freestanding ABI for the archived C++ opponents. No files or network in WASM.
export async function createEngine(bytes) {
  let api;
  const wasi = {
    clock_time_get(_clock, _precision, ptr) {
      const ns = BigInt(Math.round(performance.now() * 1e6));
      new DataView(api.memory.buffer).setBigUint64(ptr, ns, true);
      return 0;
    },
    fd_seek: () => 8, fd_write: () => 8, fd_close: () => 8, // WASI EBADF
  };
  const { instance } = await WebAssembly.instantiate(bytes, { wasi_snapshot_preview1: wasi });
  api = instance.exports;
  api._initialize();
  return (version, board, side, turn) => {
    if (board.length !== 64) throw new Error('Invalid board');
    new Uint8Array(api.memory.buffer, api.cells(), 64).set(board);
    const packed = api.choose(version, side, turn, crypto.getRandomValues(new Uint32Array(1))[0]);
    return packed < 0 ? null : [packed >> 12, (packed >> 6) & 63, packed & 63];
  };
}
