import { initial, legal, rays, play, cross, outcome, coord, sideName, versions } from './rules.mjs';

const $ = id => document.getElementById(id);
const modal = $('modal');
const pieces = ['', 'black', 'white', 'block'];
const modes = {
  classic: ['经典模式', '每手移动一枚棋子并射箭，困住对方全部棋子即可获胜。'],
  magic: ['魔法模式', '射箭后可清除或增设十字形障碍，每种魔法每局限用一次。'],
  timed: ['限时挑战', '每手限时 30 秒，不能悔棋、暂停。打开菜单时仍然计时。'],
};
let match, undo, worker, deadline, toastId;
let phase, source, dest, message;
let difficulty = versions[0];
const humanTurn = () => phase === 'human';
const isSpell = () => phase === 'clear' || phase === 'build';
const timed = () => match.mode === 'timed';
const pad = n => String(n).padStart(2, '0');
const step = () => dest >= 0 ? 2 : source >= 0 ? 1 : 0;
const cells = Array.from({ length: 64 }, (_, s) => {
  const button = document.createElement('button');
  button.dataset.square = coord(s);
  button.addEventListener('click', () => click(s));
  button.addEventListener('pointerenter', () => {
    if (isSpell()) for (const i of cross(match.board, s)) cells[i].classList.add('preview');
  });
  button.addEventListener('pointerleave', () => cells.forEach(c => c.classList.remove('preview')));
  return button;
});
function orient() {
  const white = match.human === 2;
  const order = Array.from({length:64}, (_, i) => white ? (i ^ 7) : (i ^ 56));
  $('board').replaceChildren(...order.map(s => cells[s]));
  for (const axis of document.querySelectorAll('.coords')) {
    const columns = axis.classList.contains('top') || axis.classList.contains('bottom');
    const values = [...(columns ? 'ABCDEFGH' : '87654321')];
    if (white) values.reverse();
    axis.innerHTML = values.map(v => `<span>${v}</span>`).join('');
  }
  $('guide').querySelector('img').src = `art/${pieces[match.human]}.png`;
  $('botPiece').src = `art/${pieces[3-match.human]}.png`;
}
function resetSelection() { source = dest = -1; }
function start(mode, side, version) {
  worker?.terminate();
  worker = undo = null;
  difficulty = versions.find(v => v.id === version);
  match = { board: initial(), human: side || (Math.random() < .5 ? 1 : 2), mode,
    turn: 1, clear: true, build: true, history: [] };
  $('toast').hidden = true;
  orient();
  begin();
}
function begin() {
  resetSelection();
  const end = outcome(match.board, match.human);
  if (end) return finish(end);
  if ((match.turn % 2 ? 1 : 2) === match.human) {
    phase = 'human';
    deadline = performance.now() + 30000;
    render();
  } else think();
}
function finish(result) {
  phase = 'end';
  message = result;
  resetSelection();
  if (modal.open) modal.close();
  render();
}
function clock() {
  if (!timed() || !humanTurn()) return true;
  const left = Math.ceil((deadline - performance.now()) / 1000);
  if (left <= 0) {
    finish(['时间到了', '未在 30 秒内完成本手，判负']);
    return false;
  }
  if ($('timer').textContent !== left + ' 秒') $('timer').textContent = left + ' 秒';
  $('timer').classList.toggle('urgent', left <= 8);
  return true;
}
function record(side, move, ms) {
  play(match.board, side, move);
  match.history.push({ side, move, ms, version: difficulty.label, spells: [] });
}
function next() { match.turn++; begin(); }
function skipSpell() {
  if (phase === 'clear' && match.build) { phase = 'build'; render(); }
  else next();
}
function click(s) {
  if (modal.open || !clock()) return;
  $('toast').hidden = true;
  const { board, human } = match;
  if (isSpell()) {
    for (const i of cross(board, s)) board[i] = phase === 'clear' ? 0 : 3;
    match.history.at(-1).spells.push((phase === 'clear' ? '清除 ' : '筑墙 ') + coord(s));
    match[phase] = false;
    skipSpell();
    return;
  }
  if (!humanTurn()) return;
  if (dest < 0 && board[s] === human) {
    if (!rays(board, s).length) return toast('这枚棋子已被困住');
    source = source === s ? -1 : s;
  } else if (source < 0) return toast(`请选择自己的${sideName(human)}`);
  else if (dest < 0) {
    if (!rays(board, source).includes(s)) return toast('请选择绿色落点');
    dest = s;
  } else {
    const move = [source, dest, s];
    if (!legal(board, human, move)) return toast('请选择红色靶心');
    if (!timed()) undo = structuredClone(match);
    record(human, move);
    resetSelection();
    if (match.mode === 'magic' && (match.clear || match.build)) phase = match.clear ? 'clear' : 'build';
    else return next();
  }
  render();
}
function back() {
  if (!humanTurn() || modal.open) return;
  if (dest >= 0) dest = -1;
  else source = -1;
  render();
}
function toast(text) {
  clearTimeout(toastId);
  $('toast').textContent = text;
  $('toast').hidden = false;
  toastId = setTimeout(() => $('toast').hidden = true, 1600);
}

// A new game terminates the old worker. Check the identity after all asynchronous
// delays, too: a completed reply may already be waiting for its animation.
const sleep = ms => new Promise(resolve => setTimeout(resolve, ms));
function think() {
  phase = 'thinking';
  render();
  const side = 3 - match.human;
  const started = performance.now();
  function failed(reason) {
    console.error(reason);
    worker?.terminate(); worker = null;
    phase = 'error'; render();
  }
  try {
    worker ??= new Worker(new URL('./worker.mjs', import.meta.url), { type: 'module' });
    const active = worker;
    active.onerror = e => { if (worker === active) failed(e.message); };
    active.onmessage = async ({ data: { move, ms, error } }) => {
      if (worker !== active) return;
      if (error || !move || !legal(match.board, side, move)) return failed(error || 'Invalid reply');
      await sleep(Math.max(0, 440 - (performance.now() - started)));
      if (worker !== active) return;
      if (!matchMedia('(prefers-reduced-motion: reduce)').matches && !document.hidden) {
        const a = cells[move[0]], b = cells[move[1]];
        const x = b.offsetLeft - a.offsetLeft, y = b.offsetTop - a.offsetTop;
        const piece = a.querySelector('img');
        $('title').textContent = '电脑落子';
        $('hint').textContent = `${coord(move[0])} → ${coord(move[1])}  ·  封 ${coord(move[2])}`;
        a.style.zIndex = 2;
        piece.animate([{ transform: 'none' }, { transform: `translate(${x}px,${y}px)` }],
          { duration: 290, easing: 'ease-in-out', fill: 'forwards' });
        await sleep(300);
        if (worker !== active) return;
      }
      record(side, move, ms);
      next();
    };
    active.postMessage({ board: match.board, side, turn: match.turn, version: difficulty.id });
  } catch (err) { failed(err); }
}

function renderBoard() {
  const { board, history, human } = match;
  const last = history.at(-1)?.move;
  const targets = dest >= 0 ? rays(board, dest, source) : source >= 0 ? rays(board, source) : [];
  const labels = ['空格', '黑棋', '白棋', '障碍'];
  cells.forEach((cell, s) => {
    const value = dest >= 0 && s === source ? 0 : s === dest ? human : board[s];
    const classes = [];
    if (last && source < 0 && last.includes(s)) classes.push(last[2] === s ? 'impact' : 'last');
    if ((dest >= 0 ? dest : source) === s) classes.push('selected');
    if (isSpell()) classes.push('can', phase === 'clear' ? 'clear' : 'seal');
    if (humanTurn() && dest < 0 && value === human && rays(board, s).length) classes.push('can');
    if (targets.includes(s)) classes.push('can', 'target', dest >= 0 ? 'aim' : 'landing');
    cell.className = classes.join(' ');
    cell.style.zIndex = '';
    const what = targets.includes(s) ? dest >= 0 ? '可射箭' : '可移动' : labels[value];
    cell.setAttribute('aria-label', `${coord(s)} ${what}`);
    cell.innerHTML = value ? `<img class="${value === 3 ? 'wall' : 'queen'}" draggable="false" alt="" src="art/${pieces[value]}.png">` : '';
  });
}
function renderStatus() {
  const { mode, turn, human, history } = match;
  const titles = ['轮到你了', '移动棋子', '射箭封路'];
  const hints = [`请选择一枚${sideName(human)}`, source >= 0 && `${coord(source)} · 点击绿色落点`, dest >= 0 && `${coord(dest)} · 点击红色靶心`];
  const statuses = {
    human: [titles[step()], hints[step()]],
    thinking: ['电脑思考中', `${difficulty.label}  ·  ${difficulty.name}`],
    clear: ['十字清除', '点选中心，移除障碍'], build: ['十字筑墙', '点选中心，增设障碍'],
    end: message, error: ['引擎未就绪', '请检查网络后重试'],
  };
  $('meta').textContent = `${modes[mode][0]}　/　第 ${pad(phase === 'end' ? Math.max(1,history.length) : turn)} 手`;
  [$('title').textContent, $('hint').textContent] = statuses[phase];
  $('timer').hidden = !timed() || !humanTurn();
  clock();
  $('steps').hidden = isSpell() || phase === 'end' || phase === 'error';
  [...$('steps').children].forEach((el, i) => el.className = humanTurn() ? i === step() ? 'current' : i < step() ? 'done' : '' : 'done');
  $('proceed').hidden = !$('steps').hidden;
  $('proceed').textContent = phase === 'end' ? '再来一局' : phase === 'error' ? '重新加载电脑' : '暂不使用，保留到下一手';
  $('opponent').disabled = !humanTurn() || timed();
  $('botSide').textContent = `电脑 · ${sideName(3 - human)}`;
  $('difficulty').textContent = `${difficulty.label}  ${difficulty.name}`;
  $('cancel').disabled = !humanTurn() || source < 0;
  $('undo').disabled = !undo || timed() || isSpell() || phase === 'thinking';
  $('pause').disabled = timed() || (!humanTurn() && !isSpell());
}
function renderLog() {
  const { history, human } = match;
  const list = $('moves');
  const empty = !history.length;
  $('guide').hidden = !empty;
  list.hidden = empty;
  $('logTitle').textContent = empty ? '走法示例' : '行棋记录';
  $('logIcon').setAttribute('href', empty ? '#book' : '#time');
  const ai = history.findLast(e => e.side !== human);
  $('logCount').textContent = ai ? `电脑用时 ${(ai.ms/1000).toFixed(2)} 秒` : '';
  list.replaceChildren(...history.map(({ side, move, version, spells }, i) => {
    const el = document.createElement('li');
    el.title = side === human ? spells.join(' · ') : version;
    const [a,b,c] = move.map(coord);
    el.innerHTML = `<small>${pad(i+1)}</small><small><i class="${pieces[side]}"></i>${side===human?'你':'电脑'}</small>
      <span>${a}</span><svg><use href="#back"/></svg><span>${b}</span><em>◎</em><em>${c}</em>`;
    return el;
  }));
  list.scrollTop = list.scrollHeight;
}
function render() { renderBoard(); renderStatus(); renderLog(); }

const settings = $('settings');
function show(panel, title) {
  for (const key of ['settings', 'levels', 'rules', 'paused']) $(key).hidden = panel !== key;
  $('dialogTitle').textContent = title;
  modal.showModal();
  modal.scrollTop = 0;
}
function showMode() { $('modeInfo').textContent = modes[settings.elements.mode.value][1]; }
function setup() {
  settings.elements.mode.value = match.mode;
  settings.elements.side.value = match.human;
  settings.elements.version.value = difficulty.id;
  showMode();
  show('settings', '新对局');
}
for (const v of versions) {
  const title = `${v.label}　${v.name}`;
  $('version').add(new Option(title, v.id));
  const button = document.createElement('button');
  button.innerHTML = `<b>${title}</b><small>${v.note}</small>`;
  button.onclick = () => { difficulty = v; modal.close(); renderStatus(); };
  $('levelList').append(button);
}
$('opponent').onclick = () => {
  [...$('levelList').children].forEach((b, i) => b.setAttribute('aria-pressed', versions[i] === difficulty));
  show('levels','切换电脑难度');
};
settings.onchange = showMode;
settings.onsubmit = e => {
  e.preventDefault();
  const { mode, side, version } = settings.elements;
  modal.close();
  start(mode.value, Number(side.value), Number(version.value));
};
$('new').onclick = setup;
$('help').onclick = () => show('rules', '玩法说明');
$('pause').onclick = () => show('paused','暂停对局');
$('close').onclick = $('resume').onclick = () => modal.close();
modal.onclick = e => {
  const r = modal.getBoundingClientRect();
  if (e.target === modal && (e.clientX < r.left || e.clientY < r.top || e.clientX > r.right || e.clientY > r.bottom)) modal.close();
};
$('cancel').onclick = back;
$('board').oncontextmenu = e => { e.preventDefault(); back(); };
$('proceed').onclick = () => {
  if (phase === 'end') setup();
  else if (isSpell()) skipSpell();
  else if (phase === 'error') think();
};
$('undo').onclick = () => {
  match = undo;
  undo = null;
  begin();
  toast('已回到上次行棋前');
};
document.addEventListener('keydown', e => {
  if (modal.open || e.repeat) return;
  if (e.key === 'Escape') back();
  if ((e.ctrlKey || e.metaKey) && e.key.toLowerCase() === 'z') { e.preventDefault(); $('undo').click(); }
});
start('classic', 1, 32);
setInterval(clock, 150);
document.addEventListener('visibilitychange', clock);
