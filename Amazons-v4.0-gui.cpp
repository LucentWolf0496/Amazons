// 8×8 亚马逊棋 · LEAF · v4.0 GUI
// 从 Amazons-v3.2-final.cpp 移植。仅 Windows 桌面版；双击 build.cmd 编译。
// 坐标沿用原版 grid[x][y]：x 是行，y 是列；显示时转成列字母 + 行号。
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#ifndef UNICODE
#define UNICODE
#define _UNICODE
#endif
#include <windows.h>
#include <windowsx.h>
#include <objidl.h>
#include <gdiplus.h>
#include <dwmapi.h>
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <future>
#include <memory>
#include <queue>
#include <random>
#include <string>
#include <vector>
using namespace std;
using Board = vector<vector<int>>;
using Clock = chrono::steady_clock;
using Ms = chrono::milliseconds;
namespace fs = std::filesystem;

struct Move {// 结构体打包一次行动
    int x0, y0;// 起点
    int x1, y1;// 终点
    int x2, y2;// 障碍位置
};
struct ScoredMove {// 辅助结构体：打包Move和分数，便于排序
    Move move;
    double score;
};

// ── v3.2 引擎 ──────────────────────────────────────────────────────
// 走法生成、三项估价、排序和递归剪枝均沿用原版。只把可变搜索状态
// 放进单次 Search，后台线程仅在一份棋盘副本上做原有的原地回溯。
namespace engine {
const auto TIME_LIMIT = std::chrono::milliseconds(970); // 0.97秒时间限制
const auto TIME_LIMIT1 = std::chrono::milliseconds(1970); // 1.97秒时间限制
constexpr int dx[8] = {-1 , -1 , -1 , 0 , 0 , 1 , 1 , 1};// 8个方向，原生数组压缩时间！！
constexpr int dy[8] = {-1 , 0 , 1 , -1 , 1 , -1 , 0 , 1};// 8个方向
random_device rd;
mt19937 gen(rd());// 随机数生成引擎
const vector<vector<double>> spec = {// 随对局更改的估价函数参数
    {20.0 , 1.0   , 0.5 } ,
    {5.0  , 15.0  , 10.0} ,
    {0.5  , 100.0 , 20.0}
};
struct bfs{// 用于KingMove中的bfs求解过程
    int x;
    int y;
    int dis;
};
struct ComponentInfo {// 用于精确的空格估价函数
    int size = 0;// 区域内的空方格数量
    int p1_queens = 0;// 区域内的P1棋子数量(这里P1是botColor)
    int p2_queens = 0;// 区域内的P2棋子数量(这里P2是humanColor)
};

bool inMap(int x , int y);// 函数18：inMap判断是否在地图内
vector<Move> canMove(int color , const vector<vector<int>> &table);// 函数19：canMove遍历求解所有可动的位置
int randomNum();// 函数20：生成1-10000随机整数
double evaluate(const vector<vector<int>> &table , int botColor , int round);// 函数21：评估函数中控模块
int QueenMove(const vector<vector<int>> &table , int botColor);// 函数22：QueenMove模块
int KingMove(const vector<vector<int>> &table , int botColor);// 函数23：KingMove模块
void dfs_partition(const vector<vector<int>>& table, bool visited[8][8],
                   int r, int c, int botColor, ComponentInfo& info);// 函数24：PartitionScore的DFS过程
int PartitionScore(const vector<vector<int>> &table , int botColor);// 函数25：PartitionScore模块
bool compareScoredMoves(const ScoredMove& a, const ScoredMove& b);// 函数27：结合辅助结构体的排序函数
// 函数18：inMap判断是否在地图内
bool inMap(int x , int y){
    if (x < 0 || x >= 8 || y < 0 || y >= 8)
        return false;
    return true;
}

// 函数19：canMove遍历求解所有可动的位置
vector<Move> canMove(int color , const vector<vector<int>> &table) {// 带入色号检查，黑子1，白子2；双变量便于搜索时不干扰现有棋盘
    vector<Move> moves;
    for (int x0 = 0 ; x0 < 8 ; x0 ++) {// 找到所有己方棋子(基于己方棋子行动)
        for (int y0 = 0 ; y0 < 8 ; y0 ++) {
            if (table[x0][y0] != color) continue;

            for (int dir = 0 ; dir < 8 ; dir ++) {// 枚举移动目标位置
                for (int step = 1 ; step < 8 ; step ++) {
                    int x1 = x0 + dx[dir] * step;
                    int y1 = y0 + dy[dir] * step;
                    if (!inMap(x1 , y1) || table[x1][y1] != 0) break; // 转换枚举方向，到此为止

                    for (int dir2 = 0 ; dir2 < 8 ; dir2++) {// 枚举障碍放置位置
                        for (int step2 = 1 ; step2 < 8 ; step2 ++) {
                            int x2 = x1 + dx[dir2] * step2;
                            int y2 = y1 + dy[dir2] * step2;
                            if (!inMap(x2 , y2)) break; // 转换枚举方向，到此为止(先判防止越界)
                            if (table[x2][y2] == 0 || (x2 == x0 && y2 == y0)) moves.push_back({x0 , y0 , x1 , y1 , x2 , y2});
                            // 障碍可以放在空位或自己的起点,加入可能的移动
                            if (table[x2][y2] != 0 && !(x2 == x0 && y2 == y0)) break;// 转换枚举方向，到此为止
                        }
                    }
                }
            }
        }
    }
    return moves;
}

// 函数20：生成1-10000随机整数
int randomNum(){
    static uniform_int_distribution<> dis(1, 10000);
    return dis(gen);
}

// 函数21：评估函数中控模块
double evaluate(const vector<vector<int>> &table , int botColor , int round){// 对于虚设棋盘+bot色号+轮次，进行基于bot的估价计算，保证bot行动最优
    int sum1 = QueenMove(table , botColor);// QueenMove：bot射线形移动直到遇到障碍，所能比人类多占位置的能力（最直接表征）
    int sum2 = KingMove(table , botColor);// KingMove：bot走周边8格bfs，到所有格子步数比人类小的程度的量化表征（机动性）
    int sum3 = PartitionScore(table , botColor);
    // 随轮次变化，QueenMove权重递增，KingMove和position递减
    if (round >= 1 && round <= 6) return sum1 * spec[0][0] + sum2 * spec[0][1] + sum3 * spec[0][2];
    else if (round >= 7 && round <= 18) return sum1 * spec[1][0] + sum2 * spec[1][1] + sum3 * spec[1][2];
    else return sum1 * spec[2][0] + sum2 * spec[2][1] + sum3 * spec[2][2];
}

// 函数22：QueenMove模块
int QueenMove(const vector<vector<int>> &table , int botColor){// 射线8方向遍历
    int color = 3 - botColor;
    bool canHuman[8][8] = {false};
    bool canBot[8][8] = {false};// 原生数组栈内存比vector要快
    for (int i = 0 ; i < 8 ; i ++){
        for (int j = 0 ; j < 8 ; j ++){
            if (table[i][j] != botColor) continue;// 找到bot棋子色号
            for (int dir = 0 ; dir < 8 ; dir ++) {
                for (int step = 1 ; step < 8 ; step ++) {// for循环+break机制，和while等价
                    int x = i + dx[dir] * step;
                    int y = j + dy[dir] * step;
                    if (!inMap(x , y) || table[x][y] != 0) break;// 先判断越界后标定canBot的值，由于inMap在前，故不会越界
                    canBot[x][y] = true;
                }
            }
        }
    }
    for (int i = 0 ; i < 8 ; i ++){
        for (int j = 0 ; j < 8 ; j ++){
            if (table[i][j] != color) continue;// 找到人类棋子色号
            for (int dir = 0 ; dir < 8 ; dir ++) {
                for (int step = 1 ; step < 8 ; step ++) {// for循环+break机制，和while等价
                    int x = i + dx[dir] * step;
                    int y = j + dy[dir] * step;
                    if (!inMap(x , y) || table[x][y] != 0) break;// 先判断越界后标定canBot的值，由于inMap在前，故不会越界
                    canHuman[x][y] = true;
                }
            }
        }
    }
    int result = 0;
    for (int i = 0 ; i < 8 ; i ++){// 更好的权重多样化处理：bot单占+3，人类单占-3，公用+1
        for (int j = 0 ; j < 8 ; j ++){
            if (canBot[i][j] && !canHuman[i][j]) result += 3;
            else if (canHuman[i][j] && !canBot[i][j]) result -= 3;
            else if (canBot[i][j] && canHuman[i][j]) result ++;
        }
    }
    return result;
}

// 函数23：KingMove模块
int KingMove(const vector<vector<int>> &table , int botColor){
    int color = 3 - botColor;
    int result = 0;
    int minBot[8][8];
    int minHuman[8][8];// 使用原生数组速度快
    for(int i = 0 ; i < 8 ; i ++) {// 初始化为 100，甚至可以省去visited数组，因为可以用100这个极大值表征visit情况
        for(int j = 0 ; j < 8 ; j ++) {
            minBot[i][j] = 100;
            minHuman[i][j] = 100;
        }
    }
    queue<bfs> bot;
    queue<bfs> human;
    for (int i = 0 ; i < 8 ; i ++){// 找出bot和人类的4个棋子从而初始化队列
        for (int j = 0 ; j < 8 ; j ++){
            if (table[i][j] == botColor){
                bot.push({i , j , 0});
                minBot[i][j] = 0;
            }
            else if (table[i][j] == color){
                human.push({i , j , 0});
                minHuman[i][j] = 0;
            }
        }
    }
    while(!bot.empty()){// 常规bfs模板，队列为空则停止，对bot和human分别标定后存数组
        bfs cur = bot.front();
        bot.pop();
        for (int i = 0 ; i < 8 ; i ++){
            int tx = cur.x + dx[i];
            int ty = cur.y + dy[i];
            if (inMap(tx , ty) && table[tx][ty] == 0){// 注意先检查越界！！！
                if (minBot[tx][ty] == 100){// 省去了visit数组
                    minBot[tx][ty] = cur.dis + 1;
                    bot.push({tx , ty , cur.dis + 1});
                }
            }
        }
    }
    while(!human.empty()){
        bfs cur = human.front();
        human.pop();
        for (int i = 0 ; i < 8 ; i ++){
            int tx = cur.x + dx[i];
            int ty = cur.y + dy[i];
            if (inMap(tx , ty) && table[tx][ty] == 0){// 注意先检查越界！！！
                if (minHuman[tx][ty] == 100){
                    minHuman[tx][ty] = cur.dis + 1;
                    human.push({tx , ty , cur.dis + 1});
                }
            }
        }
    }
    for (int i = 0 ; i < 8 ; i ++){// 利用bfs记录求得KingMove权重
        for (int j = 0 ; j < 8 ; j ++){
            if (table[i][j] != 0) continue;
            if (minBot[i][j] == 100 && minHuman[i][j] == 100) continue;
            if (minBot[i][j] < minHuman[i][j]) result ++;
            else if (minBot[i][j] > minHuman[i][j]) result --;
        }
    }
    return result;
}

// 函数24：PartitionScore的DFS过程
void dfs_partition(const vector<vector<int>>& table , bool visited[8][8] ,
                   int r , int c , int botColor , ComponentInfo& info) {
    if (!inMap(r, c) || visited[r][c] || table[r][c] == 3) return;
    if (table[r][c] == 0) info.size ++;// 更新组件信息
    else if (table[r][c] == botColor) info.p1_queens ++;
    else info.p2_queens ++;
    visited[r][c] = true;
    for (int i = 0; i < 8; ++i) {// 沿王步 8 个方向递归搜索
        dfs_partition(table, visited, r + dx[i], c + dy[i], botColor, info);
    }
}

// 函数25：PartitionScore模块
int PartitionScore(const vector<vector<int>> &table , int botColor) {
    bool visited[8][8] = { };
    double total_score = 0.0;
    for (int r = 0 ; r < 8 ; ++ r) {
        for (int c = 0 ; c < 8 ; ++ c) {
            if (!visited[r][c] && table[r][c] <= 2) { // 检查是否为未访问的非箭格子
                ComponentInfo component;
                dfs_partition(table , visited , r , c , botColor , component);
                double component_score = 0.0;// 连通组件评分启发式
                int p1_q = component.p1_queens; // bot棋子数
                int p2_q = component.p2_queens; // human棋子数
                int area_size = component.size;
                // 独占区域
                if (p1_q > 0 && p2_q == 0) component_score = area_size * 1.0;// bot 独占：所有空方格计入 bot
                else if (p2_q > 0 && p1_q == 0) component_score = area_size * (-1.0); // human 独占：所有空方格计入 human
                // 竞争区域
                else if (p1_q > 0 && p2_q > 0) component_score = (double)(p1_q - p2_q) * area_size * 0.2;// 双方棋子在同一区域，给予低权重
                total_score += component_score;
            }
        }
    }
    return (int)round(total_score);
}

// 函数27：结合辅助结构体的排序函数
bool compareScoredMoves(const ScoredMove& a, const ScoredMove& b) {
    return a.score > b.score;
}

struct Search {
    int botColor, gameRound;
    std::chrono::high_resolution_clock::time_point startTime1{};
    bool checkTime(int round) const;
    double ABSearch(Board &table, int depth, double alpha, double beta,
                    bool isMaximizing, int currentRound);
    Move singleTurnBot(Board gridInfo);
};

// 函数28：AB搜索超时检查
bool Search::checkTime(int round) const {
    auto now = std::chrono::high_resolution_clock::now();
    return std::chrono::duration_cast<std::chrono::milliseconds>(now - startTime1) >= (round >= 3 ? TIME_LIMIT : TIME_LIMIT1);
}

// 函数26：回溯式alpha-beta剪枝
double Search::ABSearch(vector<vector<int>> &table , int depth ,
    double alpha , double beta , bool isMaximizing , int currentRound) {// isMaxmizing：是bot就最大bot分数，是人类就最小bot分数
// α：MAX 方目前能找到的最佳值（下界）。在 MAX 节点，α 表示当前已知的最大值；
// 在 MIN 节点，α 继承自父节点，表示 MAX 方已经保证至少能得到 α。
// β：MIN 方目前能找到的最差值（上界）。在 MIN 节点，β 表示当前已知的最小值；
// 在 MAX 节点，β 继承自父节点，表示 MIN 方已经保证最多能让 MAX 得到 β。
    if(checkTime(gameRound)) return evaluate(table , botColor , currentRound);
    if (depth == 0) return evaluate(table , botColor , currentRound);// 截止条件
    int currentColor = (isMaximizing ? botColor : (3 - botColor));
    vector<Move> possibleMoves = canMove(currentColor, table);// 所有的棋盘都是基于gridInfo的传引用，避免复制浪费时间
    int n = possibleMoves.size();
    if (n == 0) return (isMaximizing ? -200000.0 : 200000.0);// 行动可能为0，取胜策略

    vector<ScoredMove> scoredMoves;
    for (int i = 0 ; i < n ; i ++) {// 实现排序
        Move m = possibleMoves[i];
        table[m.x0][m.y0] = 0;// 模拟行动
        table[m.x1][m.y1] = currentColor;
        table[m.x2][m.y2] = 3;
        double score = evaluate(table , botColor , currentRound + 1);// 评估分数
        table[m.x2][m.y2] = 0;// 回溯
        table[m.x1][m.y1] = 0;
        table[m.x0][m.y0] = currentColor;
        scoredMoves.push_back({m, score});
    }//下为排序的分类讨论
    if (isMaximizing) {// Max 层降序，bot希望找到分数最高的走法
        sort(scoredMoves.begin() , scoredMoves.end() , compareScoredMoves);
    }
    else {// Min 层升序，人类希望找到bot分数最低的走法————时刻注意评估函数是刻画**bot的优势**
        sort(scoredMoves.begin() , scoredMoves.end() , compareScoredMoves);
        reverse(scoredMoves.begin() , scoredMoves.end());
    }

    if (isMaximizing) {// bot行动，让bot分数最大化————MAX节点（注意：isMaxmizing交替轮换）
        double maxEval = -200000.0;// 虚设最小值取出最大值
        for (int i = 0 ; i < min(20 , n) ; i ++) {
            Move Amove = scoredMoves[i].move;
            table[Amove.x0][Amove.y0] = 0;// 模拟行动
            table[Amove.x1][Amove.y1] = currentColor;
            table[Amove.x2][Amove.y2] = 3;
            double eval = ABSearch(table , depth - 1 , alpha , beta , false , currentRound + 1);// 递归，下传alpha，beta
            table[Amove.x2][Amove.y2] = 0;// 回溯，不传棋盘，效率高
            table[Amove.x1][Amove.y1] = 0;
            table[Amove.x0][Amove.y0] = currentColor;
            maxEval = max(maxEval , eval);// 更新与剪枝
            alpha = max(alpha , eval);// 更新，MAX节点更新传上来的alpha，beta保持不变
            if (alpha >= beta) {// 剪枝
                break;
            }
        }
        return maxEval;
    }
    else {// 人类行动，让bot分数最小化————MIN节点
        double minEval = 200000.0;// 虚设最大值取出最小值
        for (int i = 0 ; i < min(20 , n) ; i ++) {
            Move Amove = scoredMoves[i].move;
            table[Amove.x0][Amove.y0] = 0;// 模拟行动
            table[Amove.x1][Amove.y1] = currentColor;
            table[Amove.x2][Amove.y2] = 3;
            double eval = ABSearch(table , depth - 1 , alpha , beta , true , currentRound + 1);// 递归，下传alpha，beta
            table[Amove.x2][Amove.y2] = 0;// 回溯
            table[Amove.x1][Amove.y1] = 0;
            table[Amove.x0][Amove.y0] = currentColor;
            minEval = min(minEval , eval);// 更新与剪枝
            beta = min(beta , eval);// 更新，MIN节点更新传上来的beta，alpha保持不变
            if (beta <= alpha) {// 剪枝
                break;
            }
        }
        return minEval;
    }
}

// 仅由有合法走法的局面发起搜索；把落子交给窗口线程。
Move Search::singleTurnBot(Board gridInfo) {
    int SEARCH_DEPTH = 3;
    startTime1 = std::chrono::high_resolution_clock::now();
    if (gameRound >= 15) SEARCH_DEPTH = 4;// 随棋局动态调整搜索深度，经过botzone测试在1s内行棋
    if (gameRound >= 25) SEARCH_DEPTH = 5;
    if (gameRound >= 35) SEARCH_DEPTH = 6;
    if (gameRound >= 45) SEARCH_DEPTH = 8;
    vector<Move> possibleMoves = canMove(botColor, gridInfo);
    int n = possibleMoves.size();
    Move bestMove{};

    vector<ScoredMove> scoredMoves;// 实现初始根节点的升序，便于高效剪枝
    for (int i = 0 ; i < n ; i ++) {
        Move m = possibleMoves[i];
        gridInfo[m.x0][m.y0] = 0;// 模拟棋盘
        gridInfo[m.x1][m.y1] = botColor;
        gridInfo[m.x2][m.y2] = 3;
        double score = evaluate(gridInfo, botColor, gameRound + 1);// 评估分数
        gridInfo[m.x2][m.y2] = 0;// 回溯
        gridInfo[m.x1][m.y1] = 0;
        gridInfo[m.x0][m.y0] = botColor;
        scoredMoves.push_back({m, score});
    }
    sort(scoredMoves.begin(), scoredMoves.end(), compareScoredMoves);// 降序，先找bot分数最高的，提高beta下限

    double bestValue = -200000.0;// 极小极大初始化，下为排序后的AB剪枝的概述思路：为什么排序剪枝能卡出最优解？
    double alpha = -200000.0;// beta永远传入基础的2e5，而alpha总是目前递归出最高的beta，故可以导致beta在递归中迅速剪枝，除非有更优解！！
    double beta = 200000.0;// 为了这更优解，递归里面也要排序各个Move，否则最优解在递归里面又只会暴力随机遍历！！
    if (n > 0) bestMove = possibleMoves[0];// 搜索起点
    for (int i = 0 ; i < min(20 , n) ; i ++) {
        if(checkTime(gameRound)) break;
        Move Amove = scoredMoves[i].move;
        gridInfo[Amove.x0][Amove.y0] = 0;// 真实棋盘模拟一次bot行动，避免复制棋盘，加速！
        gridInfo[Amove.x1][Amove.y1] = botColor;
        gridInfo[Amove.x2][Amove.y2] = 3;
        double tempValue = ABSearch(gridInfo , SEARCH_DEPTH - 1 ,// 搜索深度逐轮次递减直到0返回叶子节点，首个传递都是false模拟人类行动
             alpha , beta , false , gameRound + 1);// 递归搜索，直接改gridInfo，传给递归的就是改过的
        gridInfo[Amove.x2][Amove.y2] = 0;// 回溯真实棋盘，准备尝试下一种走法
        gridInfo[Amove.x1][Amove.y1] = 0;
        gridInfo[Amove.x0][Amove.y0] = botColor;
        if (tempValue > bestValue) {
            bestValue = tempValue;
            bestMove = Amove;
        }
        alpha = max(alpha, tempValue);// 记得更新alpha————alpha和beta不断水涨船高的过程，最终逼出最优解，而排序则是加速器！！
    }
    return bestMove;
}
} // namespace engine

// ── 对局与存档 ─────────────────────────────────────────────────────
namespace game {
constexpr int Black = 1, White = 2, Wall = 3;
enum Mode { Easy = 1, Magic, Normal, Challenge };
const wchar_t* const modeName[] = {L"", L"简单模式", L"魔法模式", L"正常模式", L"挑战模式"};
const wchar_t* const sideName[] = {L"", L"黑棋", L"白棋"};
constexpr int square(int x, int y) { return x * 8 + y; }
int from(Move m) { return square(m.x0, m.y0); }
int to(Move m) { return square(m.x1, m.y1); }
int block(Move m) { return square(m.x2, m.y2); }
int &cell(Board &b, int s) { return b[s / 8][s % 8]; }
wstring coord(int s) { return {wchar_t(L'A' + s % 8), wchar_t(L'1' + s / 8)}; }
wstring padded(int n) { return (n < 10 ? L"0" : L"") + to_wstring(n); }
Board emptyBoard() { return Board(8, vector<int>(8)); }

struct Position {
    Board board = emptyBoard();
    int round = 1;
    bool clear = true, build = true;
    int side() const { return round % 2 ? Black : White; }
    void play(Move m) {
        cell(board, from(m)) = 0;
        cell(board, to(m)) = side();
        cell(board, block(m)) = Wall;  // 可以封锁刚腾出的起点
    }
};
struct Entry { int round; Move move; };
struct Match {
    Position pos, prev;
    int human = Black, mode = Normal;
    bool canUndo = false;
    vector<Entry> log;

    Match() {
        for (int i : {2, 5, 16, 23}) cell(pos.board, i) = Black;
        for (int i : {40, 47, 58, 61}) cell(pos.board, i) = White;
    }
    void play(Move m) {
        if (pos.side() == human && mode != Challenge) {
            prev = pos;
            canUndo = true;
        }
        log.push_back({pos.round, m});
        pos.play(m);
    }
    void undo() {
        if (!canUndo) return;
        pos = prev;
        canUndo = false;
        while (!log.empty() && log.back().round >= pos.round) log.pop_back();
    }
    // 十字的中心和相邻四格，不能覆盖任何一方的棋子。
    bool affected(int center, int s) const {
        if (center < 0 || abs(s/8 - center/8) + abs(s%8 - center%8) > 1) return false;
        const int v = pos.board[s/8][s%8];
        return v == 0 || v == Wall;
    }
    void spell(int center, bool remove) {
        for (int s = 0; s < 64; ++s)
            if (affected(center, s)) cell(pos.board, s) = remove ? 0 : Wall;
        (remove ? pos.clear : pos.build) = false;
    }
};

void writeBoard(ostream &out, const Board &b) {
    for (auto &row : b) {
        for (int v : row) out << v << ' ';
        out << '\n';
    }
}
bool readBoard(istream &in, Board &b, bool live) {
    int counts[4]{};
    for (auto &row : b) for (int &v : row) {
        if (!(in >> v) || v < 0 || v > Wall) return false;
        ++counts[v];
    }
    return !live || (counts[Black] == 4 && counts[White] == 4);
}
// 前 138 个整数使用 v3.2 的 preservedN.txt 格式；尾部附带棋谱。
bool save(const fs::path &path, const Match &g) {
    auto temp = path;
    temp += L".tmp";
    ofstream f(temp);
    const auto &p = g.pos, &u = g.prev;
    writeBoard(f, p.board);
    f << g.human << '\n' << 3-g.human << '\n' << g.mode << '\n' << p.round << '\n'
      << p.clear << '\n' << p.build << '\n' << g.canUndo << '\n' << (g.canUndo ? u.round : -1) << '\n'
      << u.clear << '\n' << u.build << '\n';
    writeBoard(f, u.board);
    f << "V4 " << g.log.size() << '\n';
    for (auto &e : g.log) f << e.round << ' ' << from(e.move) << ' ' << to(e.move) << ' ' << block(e.move) << '\n';
    f.close();
    if (f && MoveFileExW(temp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) return true;
    DeleteFileW(temp.c_str());
    return false;
}
bool load(const fs::path &path, Match &target) {
    Match g;
    auto &p = g.pos, &u = g.prev;
    ifstream f(path);
    int bot;
    if (!readBoard(f, p.board, true) ||
        !(f >> g.human >> bot >> g.mode >> p.round >> p.clear >> p.build
            >> g.canUndo >> u.round >> u.clear >> u.build) ||
        (g.human != Black && g.human != White) || bot != 3-g.human ||
        g.mode < Easy || g.mode > Normal || p.round < 1 || p.round > 62 || p.side() != g.human ||
        (g.canUndo && (u.round != p.round - 2 || u.round < 1)) || !readBoard(f, u.board, g.canUndo)) return false;
    string mark;
    if (f >> mark) {
        int count;
        if (mark != "V4" || !(f >> count) || count < 0 || count >= p.round) return false;
        for (int i = 0; i < count; ++i) {
            int round, a, b, c;
            if (!(f >> round >> a >> b >> c) || round != p.round - count + i ||
                min({a,b,c}) < 0 || max({a,b,c}) >= 64 || a == b || b == c) return false;
            g.log.push_back({round, {a/8,a%8,b/8,b%8,c/8,c%8}});
        }
    }
    target = move(g);
    return true;
}

enum class Phase { Pick, MoveTo, Seal, Clear, Build, Thinking, Reply, End };
struct Game {
    Match match;
    Phase phase = Phase::Pick;
    vector<Move> legal;
    int source = -1, dest = -1, finalRound = 0;
    wstring result, reason;
    Clock::time_point started;
    future<Move> thinking;
    Move reply{};
    bool humanTurn() const { return phase == Phase::Pick || phase == Phase::MoveTo || phase == Phase::Seal; }
    bool magic() const { return phase == Phase::Clear || phase == Phase::Build; }
    bool challenge() const { return match.mode == Challenge && phase != Phase::End; }
    bool canArchive() const { return humanTurn() && !challenge(); }
    bool canUndo() const { return (humanTurn() || phase == Phase::End) && match.canUndo && match.mode != Challenge; }
    int elapsed() const { return int(chrono::duration_cast<Ms>(Clock::now()-started).count()); }
    void finish(wstring title, wstring why, bool timeout = false) {
        source = dest = -1;
        finalRound = max(1, match.pos.round - (timeout ? 0 : 1));
        phase = Phase::End;
        result = title;
        reason = why;
    }
    void beginTurn() {
        auto &p = match.pos;
        source = dest = -1;
        const int bot = 3-match.human;
        legal = engine::canMove(match.human, p.board);
        const auto replies = engine::canMove(bot, p.board);
        // 沿用 v3.2 endGame：每次完整行动后都检查双方。
        if (legal.empty() && replies.empty()) return finish(L"平局", L"双方都已无棋可走");
        if (legal.empty()) return finish(L"惜败", L"你的棋子已全部被困");
        if (replies.empty()) return finish(L"你赢了", L"电脑已无棋可走");
        started = Clock::now();
        if (p.side() == match.human) { phase = Phase::Pick; return; }
        phase = Phase::Thinking;
        if (match.mode == Easy) {
            reply = replies[engine::randomNum() % replies.size()];
        } else {
            thinking = async(launch::async, &engine::Search::singleTurnBot,
                             engine::Search{bot, p.round}, p.board);
        }
    }
    void start(int mode, int side) {
        match = Match{};
        match.mode = mode;
        match.human = side ? side : (engine::randomNum() <= 5000 ? Black : White);
        beginTurn();
    }
    void next() { ++match.pos.round; beginTurn(); }
    void skipSpell() {
        if (phase == Phase::Clear && match.pos.build) phase = Phase::Build;
        else next();
    }
    void back() {
        if (phase == Phase::Seal) { phase = Phase::MoveTo; dest = -1; }
        else if (phase == Phase::MoveTo) { phase = Phase::Pick; source = -1; }
    }
    bool selectable(int s) const {
        if (s < 0 || s >= 64 || (!humanTurn() && !magic())) return false;
        if (magic()) return true;
        for (auto &m : legal) {
            if (phase != Phase::Seal && from(m) == s) return true;
            if (from(m) != source) continue;
            if (phase == Phase::MoveTo && to(m) == s) return true;
            if (phase == Phase::Seal && to(m) == dest && block(m) == s) return true;
        }
        return false;
    }
    bool click(int s) {
        if (!selectable(s)) return false;
        if (magic()) {
            match.spell(s, phase == Phase::Clear);
            skipSpell();
        } else if (phase == Phase::Seal) {
            match.play({source/8, source%8, dest/8, dest%8, s/8, s%8});
            source = dest = -1;
            if (match.mode == Magic && (match.pos.clear || match.pos.build))
                phase = match.pos.clear ? Phase::Clear : Phase::Build;
            else next();
        } else if (cell(match.pos.board, s) == match.human) {
            if (source == s) back();
            else { source = s; phase = Phase::MoveTo; }
        } else {
            dest = s;
            phase = Phase::Seal;
            // 只移动显示的棋子，封锁前真实棋盘、存档和回合数不变。
        }
        return true;
    }
    bool tick() {
        if (challenge() && humanTurn() && elapsed() >= 30000) {
            finish(L"时间到了", L"未在 30 秒内完成本手，判负", true);
        } else if (phase == Phase::Thinking && elapsed() >= 460) {
            if (thinking.valid()) {
                if (thinking.wait_for(Ms(0)) != future_status::ready) return false;
                reply = thinking.get();
            }
            phase = Phase::Reply;
            started = Clock::now();
        } else if (phase == Phase::Reply && elapsed() >= 470) {
            match.play(reply);
            next();
        } else return false;
        return true;
    }
};
} // namespace game

// ── 绘图：所有图案均为程序绘制，无外部图片或字体文件 ──────────────
namespace ui {
using namespace game;
using namespace Gdiplus;
using P = PointF;
using R = RectF;
using Ink = ARGB;
constexpr Ink gold=0xfff2cf8d, ivory=0xfffff6e4, muted=0xffabc0c1, mint=0xff84d9c5,
    border=0xff33494e, panel=0xff172a30, dark=0xff101e24, coral=0xffffa184;
constexpr float W=1120, H=800, X=60, Y=124, step=78;
Ink alpha(Ink c, int a) { return (c & 0xffffff) | (Ink(a) << 24); }
P center(int s, int human) {
    if (human == White) s = 63-s;
    return {X+(s%8+.5f)*step, Y+(7-s/8+.5f)*step};
}
int squareAt(P at, int human) {
    if (!R(X,Y,8*step,8*step).Contains(at)) return -1;
    int s = square(7-int((at.Y-Y)/step), int((at.X-X)/step));
    return human == White ? 63-s : s;
}
void rounded(GraphicsPath &path, R r, float radius) {
    const float d = 2*radius;
    path.AddArc(r.X,r.Y,d,d,180,90);
    path.AddArc(r.GetRight()-d,r.Y,d,d,270,90);
    path.AddArc(r.GetRight()-d,r.GetBottom()-d,d,d,0,90);
    path.AddArc(r.X,r.GetBottom()-d,d,d,90,90);
    path.CloseFigure();
}
struct Canvas {
    Graphics &g;
    explicit Canvas(Graphics &graphics) : g(graphics) {
        g.SetSmoothingMode(SmoothingModeAntiAlias);
        g.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);
    }
    void rect(R r, Ink c) { SolidBrush b(c); g.FillRectangle(&b,r); }
    void box(R r, float radius, Ink fill, Ink edge=0, float width=1) {
        GraphicsPath path;
        rounded(path,r,radius);
        if (fill) { SolidBrush b(fill); g.FillPath(&b,&path); }
        if (edge) { Pen p(edge,width); g.DrawPath(&p,&path); }
    }
    void line(float x,float y,float u,float v, Ink c, float w=1) {
        Pen p(c,w); p.SetStartCap(LineCapRound); p.SetEndCap(LineCapRound);
        g.DrawLine(&p,x,y,u,v);
    }
    void ellipse(float x,float y,float rx,float ry,Ink c,Ink edge=0,float w=1) {
        if (c) { SolidBrush b(c); g.FillEllipse(&b,x-rx,y-ry,rx*2,ry*2); }
        if (edge) { Pen p(edge,w); g.DrawEllipse(&p,x-rx,y-ry,rx*2,ry*2); }
    }
    void dot(float x,float y,float r,Ink c,Ink edge=0,float w=1) { ellipse(x,y,r,r,c,edge,w); }
    void poly(initializer_list<P> pts, Ink c) {
        SolidBrush b(c); g.FillPolygon(&b,pts.begin(),int(pts.size()));
    }
    void diamond(float x,float y,float r,Ink c) { poly({{x,y-r},{x+r,y},{x,y+r},{x-r,y}},c); }
    void gradient(R r,Ink a,Ink b,bool horizontal=false) {
        LinearGradientBrush brush(r,a,b,horizontal?LinearGradientModeHorizontal:LinearGradientModeVertical);
        g.FillRectangle(&brush,r);
    }
    void text(wstring s,float x,float y,float size,Ink c,bool bold=false,
              int align=0,const wchar_t *face=L"Microsoft YaHei UI") {
        FontFamily fam(face);
        Font font(fam.GetLastStatus()==Ok ? &fam : FontFamily::GenericSansSerif(),size,
                  bold ? FontStyleBold : FontStyleRegular,UnitPixel);
        StringFormat fmt(StringFormat::GenericTypographic());
        fmt.SetAlignment(align==0 ? StringAlignmentNear : align==1 ? StringAlignmentCenter : StringAlignmentFar);
        fmt.SetLineAlignment(StringAlignmentCenter);
        fmt.SetFormatFlags(StringFormatFlagsNoWrap|StringFormatFlagsNoClip);
        SolidBrush brush(c);
        g.DrawString(s.c_str(),-1,&font,P(x,y),&fmt,&brush);
    }
    void arrow(P a,P b,Ink c,float width=2,float size=6) {
        float angle=atan2f(b.Y-a.Y,b.X-a.X);
        line(a.X,a.Y,b.X,b.Y,c,width);
        for (float sign : {-1.f,1.f}) {
            float t = angle+sign*.75f;
            line(b.X,b.Y,b.X-size*cosf(t),b.Y-size*sinf(t),c,width);
        }
    }
    void queen(float x,float y,float size,int side);
    void wall(float x,float y,float size);
    void landscape();
    void board();
};

// 五珠冠、双层底座；各段使用同一个横向明暗带，模拟雕刻后的反光。
void Canvas::queen(float x,float y,float size,int side) {
    auto old=g.Save();
    g.TranslateTransform(x-size/2,y-size/2); g.ScaleTransform(size/64,size/64);
    bool black = side==Black;
    Ink edge=black ? 0xff090f17 : 0xff665037;
    Ink gleam=black ? 0xff9ca9b2 : 0xfffffffe;
    Color body[6] = {Color(black?0xff121923:0xffb09870),Color(black?0xff465566:0xffffefc9),
        Color(black?0xff677787:0xffffffff),Color(black?0xff23303d:0xfffff8e8),
        Color(black?0xff0e1622:0xffd7c19e),Color(black?0xff384452:0xffffefd3)};
    float stops[] = {0,.14f,.23f,.43f,.80f,1};
    LinearGradientBrush finish(P(7,0),P(57,0),body[0],body[5]);
    finish.SetInterpolationColors(body,stops,6);
    Pen outline(edge,1.65f); outline.SetLineJoin(LineJoinRound);
    auto carve=[&](GraphicsPath &p) { p.CloseFigure(); g.FillPath(&finish,&p); g.DrawPath(&outline,&p); };
    ellipse(33,58,28,5,0x34231109); ellipse(32,57,25,4,0x55231109);
    GraphicsPath stem;
    stem.AddBezier(22,31,24,38,22,42,14,48);
    stem.AddLine(14,48,50,48);
    stem.AddBezier(50,48,42,42,42,38,42,31);
    carve(stem);
    GraphicsPath crown;
    P points[]={{8,16},{20,26},{19,10},{27,23},{32,5},{37,23},{45,10},{44,26},{56,16},{46,33},{18,33}};
    crown.AddPolygon(points,11); carve(crown);
    for (int i : {0,2,4,6,8}) {
        P a=points[i];
        dot(a.X,a.Y,3.35f,black?0xff283747:0xfffff4d5,edge,1.45f);
        dot(a.X-1,a.Y-1,1.35f,gleam);
    }
    diamond(32,26,2.65f,black?gold:0xffc69042);
    auto band=[&](float a,float b,float w,float h) {
        GraphicsPath p; rounded(p,R(a,b,w,h),h*.48f); carve(p);
        line(a+3,b+1.6f,a+w-4,b+1.6f,alpha(gleam,170),1);
    };
    band(15.5f,31,33,5.5f);
    line(21,38,43,38,black?0xffe9bd70:0xffa2783a,1.8f);
    band(12,46,40,6); band(8,51,48,7);
    line(12,55.6f,52,55.6f,black?0xffbe914f:0xffaf8450,1.4f);
    g.Restore(old);
}
void Canvas::wall(float x,float y,float size) {
    auto old=g.Save(); g.TranslateTransform(x,y); g.ScaleTransform(size/48,size/48);
    ellipse(0,7,23,18,0x50190702);
    P pts[]={{-10,-22},{10,-22},{22,-10},{22,10},{10,22},{-10,22},{-22,10},{-22,-10}};
    LinearGradientBrush b(P(0,-23),P(0,23),0xffaa5544,0xff672f2b);
    g.FillPolygon(&b,pts,8);
    Pen pen(0xff55251c,2); g.DrawPolygon(&pen,pts,8);
    line(-10,-20,10,-20,0xffd69266,1.5f);
    for (int i : {-1,1}) { line(-9,-9.f*i,9,9.f*i,0xff512921,6); line(-9,-9.f*i-1,9,9.f*i-1,0xffffd3a0,3.2f); }
    g.Restore(old);
}

// 月色、远山、廊柱。固定种子让重绘与缩放不改变风景。
void Canvas::landscape() {
    auto old=g.Save(); g.TranslateTransform(736,96);
    GraphicsPath clip; rounded(clip,R(0,0,352,230),16); g.SetClip(&clip);
    gradient({0,0,352,174},0xff184450,0xff80b6a3);
    mt19937 rand(496);
    for (int i=0;i<48;i++) dot(float(rand()%352),float(rand()%92),.75f,0x8cffecca);
    for (int i=7;i>=1;--i) dot(267,58,29+i*4.f,0x0cffe9ac);
    dot(267,58,29,0xffffdf9f);
    dot(267,58,36,0,0x65fff1b8);
    for (float x : {208,236,293,339}) {
        float y=31+float(rand()%45);
        ellipse(x,y,22,1,0x49fff5cf); ellipse(x+8,y+3,11,.6f,0x52fff5cf);
    }
    for (int i=0;i<3;i++) {
        vector<P> pts{{0,175}};
        for (int x=0;x<=356;x+=4) {
            float y=103+i*19+13*sinf(x*.045f+i*2)+4*sinf(x*.13f)+rand()%7;
            pts.push_back({float(x),y});
        }
        pts.push_back({356,175});
        SolidBrush b(i==0?0xff4e8582:i==1?0xff36666b:0xff254b54);
        g.FillPolygon(&b,pts.data(),int(pts.size()));
    }
    constexpr Ink ink=0xff142f38;
    poly({{186,174},{220,156},{242,149},{247,141},{263,139},{268,131},{292,129},
          {316,124},{352,119},{352,174}},ink);
    auto tree=[&](float x,float y,float h){
        ellipse(x,y-h*.43f,h*.085f,h*.44f,ink);
        poly({{x-h*.078f,y-h*.55f},{x,y-h},{x+h*.078f,y-h*.55f}},ink);
        line(x,y,x,y-h*.5f,ink,1.8f);
    };
    for(auto a : {P(240,35),P(248,49),P(256,28),P(329,55),P(338,76),P(348,42)})
        tree(a.X,a.X<300?148:129,a.Y);
    for(int i=0;i<4;i++) rect({260.f+i*2,132.f-i*3,66.f-i*4,3},ink);
    for (int i=0;i<6;i++) {
        float x=268+i*9.f;
        rect({x,94,5,30},ink); rect({x-1,94,7,3},ink); rect({x-1,121,7,3},ink);
        line(x,98,x,120,0xffc89357,.85f);
    }
    rect({264,88,58,6},ink); poly({{260,88},{293,73},{326,88}},ink);
    line(260,88,293,73,0xfff5d08c,1.5f); line(266,91,320,91,0xff906e48);
    for (P a : {P(200,66),P(217,56),P(223,70)}) {
        line(a.X-4,a.Y-2,a.X,a.Y,ink,1.4f); line(a.X,a.Y,a.X+4,a.Y-3,ink,1.4f);
    }
    gradient({0,0,260,174},0xff112e37,0x00122d34,true);
    gradient({0,109,352,65},0x00142c35,0xbd12272e);
    g.Restore(old);
}
void Canvas::board() {
    for (int i=7;i>0;--i) box({32.f-i,99.f-i,680.f+i*2,680.f+i*2},17,0x0c000000);
    box({32,96,680,680},14,0xff382822,0xffb99563,1.5f);
    box({36,100,672,672},11,0xff312521,0xff74583e);
    for(float x : {47.f,697.f}) for(float y : {111.f,761.f}) {
        diamond(x,y,5,0xffb3905c); diamond(x,y,2,0xff493329);
    }
    box({57,121,630,630},3,0xff1f1812,0xff99714a);
    // 按格子独立生成木纹，避免引入贴图。只在客户区尺寸改变时计算。
    constexpr int N=624;
    vector<Ink> wood(N*N);
    mt19937 rand(724);
    for (int y=0;y<N;y++) for (int x=0;x<N;x++) {
        bool light=((y/78+x/78)%2==0);
        int seed=y/78*8+x/78;
        float grain=y+seed*19+sinf(x*.035f+seed)*1.3f+sinf(x*.063f+y*.078f);
        int d=int(2.4f*sinf(grain*.28f)+1.9f*sinf(grain*1.1f)+1.6f*sinf(grain*2.5f)+
                  4*cosf(seed*37.f)+float(rand()%9)-4+(500-x-y)*.009f);
        if ((x%78==0 || y%78==0)) d+=8;
        if ((x%78==77 || y%78==77)) d-=13;
        wood[y*N+x]=(light?0xffebcea0:0xffa76d48)+0x10101*min(d,20);
    }
    Bitmap surface(N,N,4*N,PixelFormat32bppPARGB,(BYTE*)wood.data());
    g.DrawImage(&surface,R(X,Y,N,N));
}

enum Action { None, New, Rules, Pause, Undo, Save, Load, Close, Start, Skip, Older, Newer,
              Mode1, Mode2, Mode3, Mode4, RandomSide, PlayBlack, PlayWhite, Slot1, Slot2, Slot3, Confirm };
enum class Dialog { None, Setup, Rules, Pause, Save, Load, Confirm };
void icon(Canvas &c, int which, float x,float y,Ink ink) {
    auto s=c.g.Save(); c.g.TranslateTransform(x,y);
    auto l=[&](float a,float b,float u,float v){ c.line(a,b,u,v,ink,1.8f); };
    switch (which) {
    case New: l(-7,0,7,0); l(0,-7,0,7); break;
    case Rules:
        for (int i : {-1,1}) { l(0,-5,i*8,-7); l(i*8,-7,i*8,6); l(i*8,6,0,8); } l(0,-5,0,8); break;
    case Pause: for (int i : {-1,1}) c.box({i*4.f-1.6f,-7,3.2f,14},1,ink); break;
    case Undo: l(-8,-2,-3,-7); l(-8,-2,-3,3); l(-7,-2,3,-2);
        { Pen p(ink,1.8f); c.g.DrawArc(&p,-1.f,-2.f,9.f,9.f,-90.f,180.f); } l(3,7,-3,7); break;
    case Save: c.box({-7.5f,-7.5f,15,15},2,0,ink,1.7f); l(-3,-7,-3,-2); l(-3,-2,3,-2); l(3,-7,3,-2);
        l(-3,7,-3,2); l(-3,2,3,2); l(3,7,3,2); break;
    case Load: c.box({-8,-4,16,11},1.5f,0,ink,1.7f); l(-8,-3,-8,-7); l(-8,-7,-2,-7); l(-2,-7,1,-4); break;
    case Close: l(-5,-5,5,5); l(5,-5,-5,5); break;
    case Older: case Newer: {float t=which==Older?1:-1; l(-5,2*t,0,-3*t); l(0,-3*t,5,2*t); break;}
    case Start: c.arrow({-8,0},{8,0},ink,2,7); break;
    default: c.dot(0,0,8,0,ink,1.6f); l(0,-4,0,0); l(0,0,4,2);
    }
    c.g.Restore(s);
}
struct Window {
    HWND hwnd{};
    Game game;
    Dialog dialog=Dialog::None;
    int nextMode=Normal, nextSide=Black, offset=0, pending=0;
    struct Slot { fs::path path; bool exists=false, valid=false; Match match; };
    array<Slot,3> slots;
    struct Hit { R area; int action; };
    vector<Hit> buttons;
    unique_ptr<Bitmap> backdrop;
    float scale=1, ox=0, oy=0;
    P mouse{-100,-100};
    wstring notice;
    Clock::time_point until{};
    bool hovered(R r) const { return r.Contains(mouse); }
    int hit() const { for(auto &b:buttons) if (hovered(b.area)) return b.action; return None; }
    int hoveredCell() const { return dialog==Dialog::None ? squareAt(mouse,game.match.human) : -1; }
    void refresh() { InvalidateRect(hwnd,nullptr,FALSE); }
    void message(wstring s) { notice=s; until=Clock::now()+Ms(1750); }
    void button(Canvas &c,R r,int id,wstring label,bool enabled=true,bool accent=false,bool bare=false);
    void paint(HDC dc);
    void drawBoard(Canvas &c);
    void drawStatus(Canvas &c);
    void drawRecord(Canvas &c);
    void drawDialog(Canvas &c);
    void command(int id);
    void click();
    void back();
    void timer();
    void key(int code);
};
void Window::button(Canvas &c,R r,int id,wstring label,bool enabled,bool accent,bool bare) {
    bool hot=enabled && hovered(r);
    if(enabled) buttons.push_back({r,id});
    if (accent) c.box(r,9,hot?0xffffdb93:gold);
    else if (!bare || hot) c.box(r,9,hot?0xff2b454c:panel,hot?0xff59787c:border);
    Ink fg=!enabled ? 0xff708386 : accent ? dark : hot?gold:ivory;
    float x=r.X+r.Width/2,y=r.Y+r.Height/2;
    bool hasIcon=(id>=New && id<=Load) || (id==Close && label.empty()) || id==Older || id==Newer;
    if (hasIcon) icon(c,id,x-(label.size()?float(label.size()*8+6):0),y,fg);
    if (!label.empty()) c.text(label,x+(hasIcon?14:0),y,16,fg,accent,1);
}
void Window::paint(HDC dc) {
    RECT area; GetClientRect(hwnd,&area);
    int w=area.right,h=area.bottom;
    if (w<1 || h<1) return;
    scale=min(w/W,h/H); ox=(w-scale*W)/2; oy=(h-scale*H)/2;
    if (!backdrop || backdrop->GetWidth()!=UINT(w) || backdrop->GetHeight()!=UINT(h)) {
        backdrop.reset(new Bitmap(w,h,PixelFormat32bppPARGB));
        Graphics bg(backdrop.get()); Canvas c(bg);
        bg.Clear(dark);
        c.gradient({0,0,float(w),float(h)},0xff162930,0xff0c161c);
        bg.TranslateTransform(ox,oy); bg.ScaleTransform(scale,scale);
        c.line(32,76,1088,76,border);
        // 小皇冠与菱形印记
        c.poly({{33,29},{45,37},{53,21},{61,37},{73,29},{67,49},{39,49}},gold);
        c.diamond(53,40,4,0xff23333b); c.diamond(53,16,3.4f,gold);
        c.line(40,54,66,54,gold,3);
        for(float i : {32.f,74.f}) c.dot(i,25,2.1f,gold);
        c.text(L"AMAZONS",90,38,31,ivory,true,0,L"Georgia");
        c.line(284,25,284,52,0xff506064);
        c.text(L"亚马逊棋",304,39,20,gold,true);
        c.board();
        c.box({736,96,352,233},16,panel);
        c.landscape();
        c.box({736,96,352,233},16,0,0xff406166);
    }
    Bitmap frame(w,h,PixelFormat32bppPARGB);
    {
        Graphics fg(&frame); fg.DrawImage(backdrop.get(),0,0);
        fg.TranslateTransform(ox,oy); fg.ScaleTransform(scale,scale);
        Canvas c(fg); buttons.clear();
        bool busy=game.phase==Phase::Thinking || game.phase==Phase::Reply;
        button(c,{719,17,95,42},Pause,L"暂停",!busy && !game.challenge() && game.phase!=Phase::End,false,true);
        button(c,{821,17,127,42},Rules,L"玩法说明",true,false,true);
        button(c,{966,16,122,44},New,L"新对局",!busy,true);
        drawBoard(c); drawStatus(c); drawRecord(c);
        button(c,{736,724,110,52},Undo,L"悔棋",game.canUndo());
        button(c,{857,724,110,52},Save,L"存档",game.canArchive());
        button(c,{978,724,110,52},Load,L"读档",!busy && !game.challenge() && !game.magic());
        if(dialog!=Dialog::None) { buttons.clear(); drawDialog(c); }
        if(!notice.empty()) {
            float width=40+float(notice.size()*16);
            c.box({560-width/2,694,width,46},11,0xf014282e,gold);
            c.text(notice,560,717,16,ivory,false,1);
        }
    }
    Graphics out(dc); out.DrawImage(&frame,0,0);
}
void Window::drawBoard(Canvas &c) {
    const int side=game.match.human;
    const auto phase=game.phase;
    const auto &log=game.match.log;
    int hover=hoveredCell();
    auto pos=[&](int s) { return center(s,side); };
    for (int i=0;i<8;++i) {
        int n=side==Black ? i : 7-i;
        for (float y : {110.f,761.f}) c.text(wstring(1,wchar_t(L'A'+n)),X+(i+.5f)*step,y,14,gold,true,1,L"Georgia");
        for (float x : {46.f,698.f}) c.text(to_wstring(8-n),x,Y+(i+.5f)*step,14,gold,true,1,L"Segoe UI");
    }
    bool moving=phase==Phase::MoveTo, shooting=phase==Phase::Seal;
    int selected=shooting ? game.dest : game.source;
    auto mark=[&](int s,Ink ink) {
        P p=pos(s);
        c.rect({p.X-39,p.Y-39,78,78},alpha(ink,103));
        c.box({p.X-37,p.Y-37,74,74},3,0,ink,3);
    };
    if(!log.empty() && !moving && !shooting) {
        auto m=log.back().move;
        mark(from(m),0xffffcc59); mark(to(m),0xffffcc59);
        mark(block(m),0xffed8457);
    }
    if (selected>=0) mark(selected,0xff147968);
    if (hover>=0 && game.selectable(hover) && !game.magic()) mark(hover,shooting?0xffb04429:0xff49bfa2);
    for (int s=0;s<64;++s) {
        P p=pos(s);
        int v=cell(game.match.pos.board,s);
        if (shooting && s==game.source) v=0;
        if (shooting && s==game.dest) v=side;
        if (phase==Phase::Reply && s==from(game.reply)) v=0;
        if (game.magic() && game.match.affected(hover,s)) mark(s,phase==Phase::Clear?0xff1cb59e:0xffe15b38);
        if (v==Wall) c.wall(p.X,p.Y,47);
        else if(v) c.queen(p.X,p.Y,63,v);
        else if ((moving || shooting) && game.selectable(s)) {
            if (shooting) {
                c.dot(p.X,p.Y,12,0x30fff0c4,0xff9b3920,3);
                c.dot(p.X,p.Y,4,0xff9b3920);
            } else c.dot(p.X,p.Y,9,0xe4156656,0xaafff4cb,1.6f);
        }
    }
    if (phase==Phase::Reply) {
        Move m=game.reply;
        auto a=pos(from(m)),b=pos(to(m)),d=pos(block(m));
        float t=min(1.f,game.elapsed()/260.f); t=t*t*(3-2*t);
        c.queen(a.X+(b.X-a.X)*t,a.Y+(b.Y-a.Y)*t,63,3-side);
        if (t>=1) {
            float k=min(1.f,(game.elapsed()-260)/180.f);
            c.dot(b.X+(d.X-b.X)*k,b.Y+(d.Y-b.Y)*k,8,0xffa54027,gold,2);
        }
    }
}

void Window::drawStatus(Canvas &c) {
    auto &m=game.match;
    auto phase=game.phase;
    wstring title=L"轮到你了", hint;
    switch(phase) {
    case Phase::Pick: hint=wstring(L"请选择一枚")+sideName[m.human]; break;
    case Phase::MoveTo: title=L"移动棋子"; hint=coord(game.source)+L"  ·  点击绿色落点"; break;
    case Phase::Seal: title=L"射箭封路"; hint=coord(game.dest)+L"  ·  点击红色靶心"; break;
    case Phase::Clear: title=L"十字清除"; hint=L"点选中心，移除障碍"; break;
    case Phase::Build: title=L"十字筑墙"; hint=L"点选中心，增设障碍"; break;
    case Phase::Thinking: title=L"电脑思考中"; hint=m.mode==Easy?L"随机策略":L"Minimax  ·  α–β 剪枝"; break;
    case Phase::Reply: title=L"电脑落子"; hint=coord(from(game.reply))+L"  →  "+coord(to(game.reply))+L"   ·   封 "+coord(block(game.reply)); break;
    case Phase::End: title=game.result; hint=game.reason; break;
    }
    int round=phase==Phase::End ? game.finalRound : m.pos.round;
    c.diamond(763,128,4.4f,gold);
    c.text(wstring(modeName[m.mode])+L"   /   第 "+padded(max(1,round))+L" 手",777,128,14,gold,true);
    c.text(title,758,182,32,ivory,true);
    c.text(hint,760,225,16,ivory);
    if (game.challenge() && game.humanTurn()) {
        int left=max(0,30000-game.elapsed());
        Ink color=left>8000?gold:coral;
        c.box({1003,214,66,31},8,0xd013282d);
        c.text(to_wstring((left+999)/1000)+L" 秒",1036,229,16,color,true,1);
        c.rect({736,264,352*left/30000.f,4},color);
    }
    if (game.humanTurn()) {
        int stage=phase==Phase::Pick?0:phase==Phase::MoveTo?1:2;
        const wchar_t *steps[]={L"选棋",L"移动",L"射箭"};
        for(int i=0;i<3;i++) {
            float x=773+108.f*i;
            Ink color=stage==i ? gold : i<stage ? mint : muted;
            c.dot(x,298,12,i==stage?color:0,i==stage?0:color,1.3f);
            if (i<stage) { c.line(x-5,298,x-1,302,color,2); c.line(x-1,302,x+6,294,color,2); }
            else c.text(to_wstring(i+1),x,297.5f,14,i==stage?dark:color,true,1,L"Segoe UI");
            c.text(steps[i],x+22,298,16,color,i==stage);
            if(i<2) c.line(x+65,298,x+83,298,0xff496064,1.4f);
        }
    } else if (game.magic()) {
        c.text(L"每种魔法每局限用一次",757,298,14,muted);
        button(c,{961,279,108,38},Skip,L"暂不使用",true,true);
    } else if(phase==Phase::End) {
        button(c,{755,278,314,40},New,L"再来一局",true,true);
    } else {
        for (int i=0;i<3;i++) c.dot(899+i*13.f,299,3.8f,i==game.elapsed()/200%3?gold:border);
    }
    // 双方身份与执子颜色
    for(int i=0;i<2;i++) {
        int color=i==0 ? m.human : 3-m.human;
        bool active=phase!=Phase::End && m.pos.side()==color;
        float x=i==0?765:1059, tx=i==0?805:1019;
        c.dot(x,382,27,active?0xff29504e:0xff22353a,active?gold:0xff435358,1.5f);
        c.queen(x,382,39,color);
        c.text(i?L"电脑":L"你",tx,370,18,active?ivory:muted,true,i*2);
        c.text(color==Black?L"黑方 · 先手":L"白方 · 后手",tx,395,13,muted,false,i*2);
    }
    c.text(L"VS",912,382,17,gold,true,1,L"Georgia");
}
void Window::drawRecord(Canvas &c) {
    auto &log=game.match.log;
    c.box({736,434,352,270},14,panel,border);
    const bool guide=log.empty();
    icon(c,guide?Rules:None,765,465,gold);
    c.text(guide?L"走法示例":L"行棋记录",786,465,17,ivory,true);
    c.line(756,492,1068,492,border);
    if (guide) {
        // 示意图是合法的一手：竖直移动两格，从新位置斜向射箭。
        for(int i=0;i<4;i++) for(int j=0;j<4;j++)
            c.rect({757.f+33*i,513.f+33*j,33,33},(i+j)%2?0xff826148:0xffdab98b);
        c.queen(773.5f,628.5f,30,game.match.human);
        c.arrow({774,609},{774,576},0xff0a5949,3,7);
        c.dot(774,563,7,0xff0e7764,ivory,1.3f);
        c.arrow({784,573},{826,615},0xff9c3521,3,7);
        c.wall(839,629,23);
        c.dot(915,533,5,mint); c.text(L"移动",929,533,16,mint,true);
        c.text(L"横、竖或斜向走直线",910,560,15,ivory);
        c.dot(915,598,5,coral); c.text(L"射箭",929,598,16,coral,true);
        c.text(L"从新位置封锁一格",910,625,15,ivory);
        c.text(L"右键或 Esc 可撤回选点",912,674,14,muted,false,1);
    } else {
        int count=int(log.size());
        offset=clamp(offset,0,max(0,count-5));
        button(c,{994,448,35,34},Older,L"",offset<count-5,false,true);
        button(c,{1035,448,35,34},Newer,L"",offset>0,false,true);
        for(int j=max(0,count-offset-5),i=0;j<count-offset;++j,++i) {
            auto e=log[j]; float y=516+41.f*i;
            bool black=e.round%2==1;
            bool latest=j==count-1;
            if(latest) c.box({749,y-18,326,37},7,0xff243c40);
            c.text(padded(e.round),760,y,14,muted,false,0,L"Segoe UI");
            c.dot(805,y,8,black?0xff111820:ivory,0xffb7ac94);
            c.text(black==(game.match.human==Black)?L"你":L"电脑",823,y,15,muted);
            for(int k=0;k<3;k++) {
                int sq=k==0?from(e.move):k==1?to(e.move):block(e.move);
                c.text(coord(sq),888+k*78.f,y,16,k==2?coral:ivory,true,1,L"Segoe UI");
            }
            c.arrow({915,y},{939,y},latest?gold:muted,1.7f,6);
            c.dot(1010,y,7,0,coral,1.5f); c.dot(1010,y,2.4f,coral);
        }
    }
}
void Window::drawDialog(Canvas &c) {
    bool pause=dialog==Dialog::Pause;
    c.rect({-ox/scale,-oy/scale,W+2*ox/scale,H+2*oy/scale},pause?0xfc0e1c23:0xb6050e13);
    bool setup=dialog==Dialog::Setup, rules=dialog==Dialog::Rules;
    float height=pause || dialog==Dialog::Confirm?240:setup?500:rules?470:426;
    float y=(H-height)/2;
    c.box({280,y,560,height},20,panel,0xff547174);
    button(c,{778,y+17,44,44},Close,L"",true,false,true);
    wstring title=setup?L"新对局":rules?L"玩法说明":pause?L"已暂停":dialog==Dialog::Save?L"保存对局":
                  dialog==Dialog::Load?L"读取对局":L"覆盖存档";
    c.text(title,312,y+42,24,ivory,true);
    c.line(312,y+78,808,y+78,border);
    if (setup) {
        const wchar_t *desc[]={L"随机行棋，适合熟悉走法",L"两种十字魔法，各限一次",L"挑战 v3.2 搜索引擎",L"每手 30 秒，不可悔棋或存档"};
        for (int i=0;i<4;++i) {
            R r(312.f+254*(i%2),y+100+100*(i/2),242,88);
            bool active=nextMode==i+1;
            buttons.push_back({r,Mode1+i});
            c.box(r,10,active?0xff32433e:hovered(r)?0xff263f44:dark,active?gold:border,1.5f);
            c.text(modeName[i+1],r.X+16,r.Y+27,18,active?gold:ivory,true);
            c.text(desc[i],r.X+16,r.Y+59,14,muted);
            c.dot(r.X+218,r.Y+26,7,0,active?gold:muted,1.3f);
            if(active) c.dot(r.X+218,r.Y+26,3.8f,gold);
        }
        c.text(L"选择执子",312,y+323,16,ivory,true);
        button(c,{312,y+345,156,46},PlayBlack,L"黑棋 · 先手",true,nextSide==Black);
        button(c,{481,y+345,157,46},PlayWhite,L"白棋 · 后手",true,nextSide==White);
        button(c,{651,y+345,157,46},RandomSide,L"随机",true,nextSide==0);
        button(c,{312,y+420,496,50},Start,L"开始对局",true,true);
    } else if (rules) {
        const wchar_t *rows[][2]={{L"目标",L"黑棋先行。困住对方所有棋子即可获胜，双方都无路则和棋。"},
            {L"移动",L"选择己方棋子，沿横、竖、斜线移动任意格。不能越过棋子或障碍。"},
            {L"射箭",L"沿同样方向规则封锁一个空格。可以射回或穿过刚才的起点。"},
            {L"魔法",L"射箭后可移除或增设十字范围内的障碍。魔法不影响棋子。"}};
        for(int i=0;i<4;++i) {
            c.text(rows[i][0],314,y+110+i*69,16,gold,true);
            c.text(rows[i][1],314,y+138+i*69,14,ivory);
        }
        c.line(312,y+369,808,y+369,border);
        c.text(L"右键 / Esc  回退选点      空格  暂停      Ctrl + Z  悔棋",314,y+398,15,muted);
        c.text(L"AMAZONS    /    LEAF    ·    v4.0",314,y+436,14,gold,true,0,L"Georgia");
    } else if(pause || dialog==Dialog::Confirm) {
        c.text(pause ? wstring(L"棋局已暂停，按空格键继续。") : L"存档 "+to_wstring(pending+1)+L" 已有内容，确认替换？",312,y+113,17,ivory);
        button(c,{312,y+160,496,50},pause?Close:Confirm,pause?L"继续对局":L"确认覆盖",true,true);
    } else {
        bool saving=dialog==Dialog::Save;
        c.text(saving?L"保存当前回合开始时的局面，保留悔棋机会。":L"读取后将替换当前棋局。",312,y+108,15,muted);
        for (int i=0;i<3;++i) {
            auto &s=slots[i];
            R r(312,y+134+i*91,496,78);
            bool enabled=saving || s.valid;
            if(enabled) buttons.push_back({r,Slot1+i});
            c.box(r,10,enabled && hovered(r)?0xff284249:dark,enabled && hovered(r)?gold:border);
            c.text(L"存档 0"+to_wstring(i+1),329,r.Y+39,17,enabled?gold:muted,true);
            auto &g=s.match;
            wstring detail=s.valid ? wstring(modeName[g.mode])+L"  ·  "+sideName[g.human]+L"  ·  第 "+to_wstring(g.pos.round)+L" 手" : s.exists?L"存档格式错误":L"空存档";
            c.text(detail,447,r.Y+39,16,enabled?ivory:muted);
            if(enabled) icon(c,Start,773,r.Y+39,gold);
        }
    }
}

void Window::command(int id) {
    notice.clear();
    if (id==None) return;
    buttons.clear(); // 旧界面上的控件不应在下一次重绘前再次触发
    if (id==New) {
        nextMode=game.match.mode; nextSide=game.match.human; dialog=Dialog::Setup;
    } else if (id==Start) {
        game.start(nextMode,nextSide); offset=0; dialog=Dialog::None;
    } else if (id>=Mode1 && id<=Mode4) nextMode=id-Mode1+1;
    else if (id>=RandomSide && id<=PlayWhite) nextSide=id-RandomSide;
    else if (id==Rules) dialog=Dialog::Rules;
    else if (id==Pause) dialog=Dialog::Pause;
    else if (id==Close) dialog=Dialog::None;
    else if (id==Undo && game.canUndo()) {
        game.match.undo(); game.beginTurn(); offset=0; message(L"已回到上次行棋前");
    } else if (id==Skip && game.magic()) game.skipSpell();
    else if (id==Older || id==Newer) offset+=id==Older?1:-1;
    else if (id==Save || id==Load) {
        wchar_t path[32768]{};
        GetModuleFileNameW(nullptr,path,32768);
        auto dir=fs::path(path).parent_path();
        for(int i=0;i<3;i++) {
            auto &s=slots[i];
            s.path=dir/(L"preserved"+to_wstring(i+1)+L".txt");
            s.exists=GetFileAttributesW(s.path.c_str())!=INVALID_FILE_ATTRIBUTES;
            s.valid=s.exists && load(s.path,s.match);
        }
        dialog=id==Save?Dialog::Save:Dialog::Load;
    } else if ((id>=Slot1 && id<=Slot3) || id==Confirm) {
        if(id!=Confirm) pending=id-Slot1;
        auto &s=slots[pending];
        if(dialog==Dialog::Load && s.valid) {
            game.match=s.match; game.beginTurn(); offset=0; message(L"已读取存档");
            dialog=Dialog::None;
        } else if(dialog==Dialog::Save && s.exists) dialog=Dialog::Confirm;
        else if(game.canArchive()) {
            message(save(s.path,game.match)?L"已保存至存档 "+to_wstring(pending+1):L"写入失败，请检查目录权限");
            dialog=Dialog::None;
        }
    }
    refresh();
}
void Window::back() {
    if(dialog!=Dialog::None) command(Close);
    else { notice.clear(); game.back(); refresh(); }
}
void Window::click() {
    timer(); // 即使尚未收到 WM_TIMER，挑战超时后也不能落子。
    if (hit()!=None) { command(hit()); return; }
    const int s=hoveredCell();
    if (s<0 || (!game.humanTurn() && !game.magic())) return;
    notice.clear();
    if(!game.click(s)) message(game.phase==Phase::Pick?L"请选择可以移动的己方棋子":L"请选择标记的位置，右键可回退");
    else { offset=0; buttons.clear(); }
    refresh();
}
void Window::key(int code) {
    if (code==VK_ESCAPE) return back();
    bool ctrl=(GetKeyState(VK_CONTROL)&0x8000)!=0;
    int id=code==VK_SPACE ? (dialog==Dialog::Pause?Close:Pause) : code==VK_F1?Rules :
        code==VK_RETURN?Start : !ctrl?None : code=='N'?New : code=='S'?Save : code=='O'?Load : code=='Z'?Undo:None;
    if(any_of(buttons.begin(),buttons.end(),[id](const Hit &b){return b.action==id;})) command(id);
}
void Window::timer() {
    bool changed=game.tick();
    if(changed) buttons.clear();
    if(changed && game.phase==Phase::End) dialog=Dialog::None;
    if(!notice.empty() && Clock::now()>=until) { notice.clear(); changed=true; }
    if (changed || game.phase==Phase::Reply || (game.challenge() && game.humanTurn()) ||
        (game.phase==Phase::Thinking && game.elapsed()%200 < 40)) refresh();
}
LRESULT CALLBACK procedure(HWND hwnd,UINT msg,WPARAM w,LPARAM l) {
    auto *app=reinterpret_cast<Window*>(GetWindowLongPtrW(hwnd,GWLP_USERDATA));
    if (msg==WM_NCCREATE) {
        app=static_cast<Window*>(reinterpret_cast<CREATESTRUCTW*>(l)->lpCreateParams);
        app->hwnd=hwnd;
        SetWindowLongPtrW(hwnd,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(app));
    }
    if(!app) return DefWindowProcW(hwnd,msg,w,l);
    switch(msg) {
    case WM_ERASEBKGND: return 1;
    case WM_PRINTCLIENT: app->paint(reinterpret_cast<HDC>(w)); return 0;
    case WM_PAINT: {
        PAINTSTRUCT ps; HDC dc=BeginPaint(hwnd,&ps); app->paint(dc); EndPaint(hwnd,&ps); return 0;
    }
    case WM_SIZE: app->refresh(); return 0;
    case WM_GETMINMAXINFO: reinterpret_cast<MINMAXINFO*>(l)->ptMinTrackSize={765,580}; return 0;
    case WM_MOUSEMOVE: case WM_LBUTTONDOWN: {
        app->mouse={(GET_X_LPARAM(l)-app->ox)/app->scale,(GET_Y_LPARAM(l)-app->oy)/app->scale};
        if(msg==WM_LBUTTONDOWN) app->click();
        else {
            TRACKMOUSEEVENT tr{sizeof(tr),TME_LEAVE,hwnd,0}; TrackMouseEvent(&tr);
            bool hand=app->hit()!=None || app->game.selectable(app->hoveredCell());
            SetCursor(LoadCursorW(nullptr,hand?IDC_HAND:IDC_ARROW)); app->refresh();
        }
        return 0;
    }
    case WM_MOUSELEAVE: app->mouse={-100,-100}; app->refresh(); return 0;
    case WM_RBUTTONDOWN: app->back(); return 0;
    case WM_MOUSEWHEEL:
        if (app->dialog==Dialog::None && app->hovered({736,434,352,270})) {
            app->offset+=GET_WHEEL_DELTA_WPARAM(w)>0?1:-1; app->refresh();
        } return 0;
    case WM_KEYDOWN: if(!(l&(1<<30))) app->key(int(w)); return 0;
    case WM_TIMER: app->timer(); return 0;
    case WM_DESTROY: KillTimer(hwnd,1); PostQuitMessage(0); return 0;
    }
    return DefWindowProcW(hwnd,msg,w,l);
}
int run(HINSTANCE instance,int show) {
    Window app;
    app.game.start(Normal,Black);
    HICON iconHandle{};
    {
        Bitmap image(64,64,PixelFormat32bppPARGB);
        { Graphics g(&image); Canvas c(g); c.box({0,0,64,64},12,dark); c.queen(32,32,59,White); }
        image.GetHICON(&iconHandle);
    }
    WNDCLASSW wc{};
    wc.hInstance=instance; wc.hIcon=iconHandle; wc.hCursor=LoadCursorW(nullptr,IDC_ARROW);
    wc.lpszClassName=L"LEAF.Amazons.4"; wc.lpfnWndProc=procedure;
    if(!RegisterClassW(&wc)) return 1;
    RECT work; SystemParametersInfoW(SPI_GETWORKAREA,0,&work,0);
    const int width=work.right-work.left,height=work.bottom-work.top;
    float ratio=min({GetDpiForSystem()/96.f,(width-42)/W,(height-75)/H});
    RECT r{0,0,LONG(W*ratio),LONG(H*ratio)};
    AdjustWindowRect(&r,WS_OVERLAPPEDWINDOW,FALSE);
    int w=r.right-r.left, h=r.bottom-r.top;
    HWND hwnd=CreateWindowW(wc.lpszClassName,L"亚马逊棋    ·    Amazons v4.0    —    LEAF",WS_OVERLAPPEDWINDOW,
        work.left+(width-w)/2,work.top+(height-h)/2,w,h,nullptr,nullptr,instance,&app);
    if(!hwnd) return 1;
    BOOL darkMode=TRUE; DwmSetWindowAttribute(hwnd,20,&darkMode,sizeof(darkMode));
    SetTimer(hwnd,1,32,nullptr);
    ShowWindow(hwnd,show); UpdateWindow(hwnd);
    MSG msg;
    while(GetMessageW(&msg,nullptr,0,0)>0) { TranslateMessage(&msg); DispatchMessageW(&msg); }
    DestroyIcon(iconHandle);
    return int(msg.wParam);
}
} // namespace ui

int WINAPI wWinMain(HINSTANCE instance,HINSTANCE,PWSTR,int show) {
    SetProcessDPIAware();
    ULONG_PTR token;
    Gdiplus::GdiplusStartupInput input;
    if (Gdiplus::GdiplusStartup(&token,&input,nullptr)!=Gdiplus::Ok) return 1;
    int status=ui::run(instance,show);
    Gdiplus::GdiplusShutdown(token);
    return status;
}
