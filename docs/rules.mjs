// Cell = row * 8 + column, as in gridInfo[x][y]. Only display coordinates rotate.
export const versions = [
  [32, '限时搜索', '分阶段估价、区域划分与动态搜索深度'],
  [31, '排序剪枝', '先评估再排序，每层最多搜索 20 手'],
  [30, '基础剪枝', '双层 Minimax 与 Alpha-Beta 剪枝'],
  [29, '权重优化', '加强中后盘的区域控制权重'],
  [28, '分段估价', '提前切换中盘和残局的权重'],
  [27, '早期整合', '单层估价，保留 v2.7 的走法生成'],
  [25, '交互完善', '沿用早期估价，原版加入多存档'],
  [20, '单层估价', '综合后步、王步和棋子位置选择落点'],
  [10, '随机走法', '从全部合法走法中随机选择'],
  [0, '示例策略', '最早的 Botzone 随机对局样例'],
].map(([id, name, note]) => ({ id, label: `v${(id / 10).toFixed(1)}`, name, note }));

export const coord = s => 'ABCDEFGH'[s % 8] + (1 + (s >> 3));
export const sideName = side => side === 1 ? '黑棋' : '白棋';
export function initial() {
  const board = Array(64).fill(0);
  for (const s of [2, 5, 16, 23]) board[s] = 1;
  for (const s of [40, 47, 58, 61]) board[s] = 2;
  return board;
}
export function rays(board, source, empty = -1) {
  const points = [];
  for (let dr = -1; dr <= 1; dr++) for (let dc = -1; dc <= 1; dc++) {
    if (!dr && !dc) continue;
    let r = (source >> 3) + dr, c = source % 8 + dc;
    while (r >= 0 && r < 8 && c >= 0 && c < 8) {
      const s = r * 8 + c;
      if (s !== empty && board[s]) break;
      points.push(s);
      r += dr; c += dc;
    }
  }
  return points;
}
export function legal(board, side, [a, b, c]) {
  return board[a] === side && rays(board, a).includes(b) && rays(board, b, a).includes(c);
}
export function play(board, side, [a, b, c]) {
  board[a] = 0;
  board[b] = side;
  board[c] = 3;
}
export function cross(board, center) {
  return [center, center + 1, center - 1, center + 8, center - 8].filter(s =>
    (board[s] === 0 || board[s] === 3) && Math.abs(s % 8 - center % 8) <= 1);
}
export function outcome(board, human) {
  const canMove = side => board.some((v, s) => v === side && rays(board, s).length);
  const us = canMove(human), them = canMove(3 - human);
  if (!us && !them) return ['平局', '双方都已无棋可走'];
  if (!us) return ['惜败', '你的棋子已全部被困'];
  if (!them) return ['你赢了', '电脑已无棋可走'];
  return null;
}
