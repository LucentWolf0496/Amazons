# 亚马逊棋 · Amazons

**[在线对弈](https://lucentwolf0496.github.io/Amazons/)　·　[下载 Windows x64 版](https://github.com/LucentWolf0496/Amazons/releases/download/v4.0/Amazons-v4.0-gui.exe)　·　[发布说明](https://github.com/LucentWolf0496/Amazons/releases/tag/v4.0)**

这是 LEAF 在大一上学期写的 8×8 亚马逊棋。从第一个随机对手，到有走法排序、动态搜索深度和分阶段估价的 Minimax，每一代源码都保留在这里。v4.0 把最后一版命令行游戏搬进原生窗口；网页版则可以直接和各代程序对弈。

![Windows 版实机画面：木纹棋盘、当前回合和走法示例](docs/art/desktop.webp)

## 先走一手

黑棋先行。试试点 **C1 → C4 → C1**：把棋子从 C1 移到 C4，再向刚腾出来的 C1 射箭。每手分三步：

1. **选棋**：点自己的任意一枚可移动棋子。
2. **移动**：点绿色落点。可以沿横、竖或斜线走任意格，但不能越过棋子或障碍。
3. **射箭**：从新位置沿同样的规则选择一个红色靶心，将它变成障碍。可以射回或穿过原来的起点。

先困住对方四枚棋子即获胜。沿用 v3.2 的判定：完整行动结束后双方都无路可走则为和棋。选白棋时棋盘自动旋转，坐标不变。

## 怎么玩

- **网页版**：电脑、手机均可直接打开。点「切换难度」从十个历史版本中选对手，经典和魔法模式可在自己的回合中途换对手，不用重开。对方在浏览器的 Web Worker 内计算，不需要账号或服务器推理。刷新网页会结束当前棋局。
- **Windows 版**：把 `Amazons-v4.0-gui.exe` 放到可写目录，双击运行，无需安装 Qt。默认执黑对阵 v3.2；点「新对局」可选简单（随机）、魔法、正常或挑战，支持执黑、执白和随机分配。存档保存在程序同目录的 `preserved1.txt` 至 `preserved3.txt`，可读入 v3.2 的对局。旧存档没有棋谱，读入后从当前局面开始记录。
- **魔法**：射箭后可以先清除、再增设十字范围的障碍，各限一次，也可以留到下一手。魔法不改变棋子。
- **限时挑战**：玩家每手 30 秒，超时判负。不可暂停或悔棋，桌面端也不能存读档；打开说明不会停止倒计时。

发射前可用右键或 `Esc` 逐步取消选点，手机上点「回退选点」。电脑走完后可用 `Ctrl+Z` 悔棋到上一次自己行棋前，不能连续悔棋。Windows 版另支持 `空格` 暂停、`F1` 玩法、`Ctrl+N` 新局、`Ctrl+S` 存档和 `Ctrl+O` 读档。

## 从随机到剪枝

| 版本 | 当时的主要变化 |
| --- | --- |
| [v0.0](versions/Amazons-v0.0-example.cpp) | Botzone 交互样例，随机取一个合法走法。样例作者和修改者见原文件头。 |
| [v1.0](versions/Amazons-v1.0-random.cpp) | 自写命令行棋盘、合法走法生成与随机策略。 |
| [v2.0](versions/Amazons-v2.0-evaluate.cpp) | 从随机过渡到单层估价：后步、王步和棋子位置。 |
| [v2.5](versions/Amazons-v2.5-completion.cpp) | 增加多存档、悔棋，完善输入处理。 |
| [v2.7](versions/Amazons-v2.7-old.cpp) | 早期对局流程与字符棋盘的整合版本。 |
| [v2.8](versions/Amazons-v2.8-pro.cpp) | 魔法与限时挑战，更早切换估价阶段。 |
| [v2.9](versions/Amazons-v2.9-basis.cpp) | 完成命令行交互，调整中后盘权重。 |
| [v3.0](versions/Amazons-v3.0-basicAB.cpp) | 双层 Minimax + Alpha-Beta 剪枝。 |
| [v3.1](versions/Amazons-v3.1-orderedAB.cpp) | 候选走法预排序，每层至多搜索 20 个，按进度调整深度。 |
| [v3.2](versions/Amazons-v3.2-final.cpp) | 连通区估价、权重调参、限时搜索。 |
| [v4.0](Amazons-v4.0-gui.cpp) | 沿用 v3.2 引擎，改为原生窗口、后台搜索、落子动画与可滚动棋谱。 |

**版本并非严格的棋力排名。** 有些迭代主要完善交互，可能会走出完全相同的一手。想比较算法，可以在同一局面悔棋后切换 v1.0、v2.9、v3.0、v3.1、v3.2，重复同一个开局。v3.1 没有 v3.2 的搜索时限，复杂局面可能需要等得更久。

[BotZone/](BotZone/) 单独保留五个比赛提交版本。网页对手取自 [versions/](versions/) 下的十份源码，不是把同一个算法加上不同延迟。构建脚本只在临时目录中提取函数、适配坐标和输入输出，并将 v0.0 中的一处数组访问移到边界检查之后。历史文件保持原样。

## 构建与回归测试

**Windows**：使用带 C++17 和线程支持的 MinGW-w64 g++（本项目使用 GCC 13.1）。在仓库根目录双击 `build.cmd` 编译并运行，或在 PowerShell 中执行：

```powershell
.\build.cmd --quiet
.\Amazons-v4.0-gui.exe
```

**Web**：仓库已包含 `docs/engines.wasm`，普通运行不需要编译。不要直接双击 HTML；请从仓库根目录启动本地静态服务器，再打开 `http://127.0.0.1:8000/`。

```sh
python -m http.server 8000 --bind 127.0.0.1 --directory docs
```

如需重建十个对手，准备 Python 3 和 Zig 0.14.1，执行 `python tools/build_wasm.py`。也可以通过 `--zig` 指定编译器路径。GitHub Pages 发布源是 `main` 的 `/docs`。

```powershell
# Windows：与 v3.2 逐项对照合法走法、估价和剪枝分数，并检查魔法、存档、悔棋、超时
g++ -std=c++17 -O2 -static tests/native.cpp -o native-test.exe -lgdiplus -lgdi32 -ldwmapi
.\native-test.exe

# Node.js 22+：检查十代对手执黑、执白、无路可走和完整自对弈
node tests/web.mjs
```
