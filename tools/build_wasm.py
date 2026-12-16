"""Build the playable opponents directly from the archived sources (Zig 0.14.1)."""
import argparse
from pathlib import Path
import re
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
VERSIONS = (0, 10, 20, 25, 27, 28, 29, 30, 31, 32)
HEAD = """
#include <algorithm>
#include <chrono>
#include <cmath>
#include <queue>
#include <random>
#include <vector>
using namespace std;
unsigned char board[64];
extern "C" unsigned char *cells() { return board; }
int pack(int a, int b, int c) { return (a << 12) | (b << 6) | c; }
"""


def example(src):
    """v0.0 uses a transposed grid and 1/-1/2 instead of 1/2/3."""
    helpers = src[src.index('#define GRIDSIZE'):src.index('int main()')]
    loop = src[src.index('int beginPos'):src.index('int startX,')]
    # Bounds before access. The archive itself remains byte-for-byte unchanged.
    loop = loop.replace('gridInfo[xx][yy] != 0 || !inMap(xx, yy)',
                        '!inMap(xx, yy) || gridInfo[xx][yy] != 0')
    return helpers + """
    int choose(int side, int turn, unsigned seed) {
        currBotColor = side == 1 ? 1 : -1;
        const int values[] = {0, 1, -1, 2};
        for(int s=0; s<64; ++s) gridInfo[s%8][s/8] = values[board[s]];
    """ + loop + """
        if (!posCount) return -1;
        srand(seed);
        choice = rand() % posCount;
        auto sq = [](int p[2]) { return 8*p[1]+p[0]; };
        return pack(sq(beginPos[choice]), sq(possiblePos[choice]), sq(obstaclePos[choice]));
    }
    #undef GRIDSIZE
    #undef OBSTACLE
    #undef judge_black
    #undef judge_white
    #undef grid_black
    #undef grid_white
    """


def engine(version, src):
    # Preserve each version's declarations, evaluation parameters and search.
    prefix = src.split('using namespace std;', 1)[1].split('// 函数声明', 1)[0]
    prefix = prefix.replace('random_device rd;', '').replace('mt19937 gen(rd());', 'mt19937 gen;')
    functions = ['inMap', 'canMove', 'randomNum']
    if version >= 20:
        functions += ['QueenMove', 'KingMove']
        functions += ['dfs_partition', 'PartitionScore'] if version == 32 else ['position']
        functions += ['evaluate']
    if version >= 31:
        functions += ['compareScoredMoves']
    if version == 32:
        functions += ['checkTime']
    if version >= 30:
        functions += ['ABSearch']
    code = [prefix]
    for fn in functions:
        args = 'int round' if fn == 'checkTime' else r'[^;{}]*'
        definition = rf'^\w+(?:<Move>)? {fn}\({args}\)\s*\{{.*?^\}}'
        body, = re.findall(definition, src, re.M | re.S)
        code.append(body)

    # Replace the console I/O around singleTurnBot with a flat 64-cell API.
    root = re.search(r'^void singleTurnBot\(\)\s*\{(.*?)^\}', src, re.M | re.S)[1]
    result = 'move' if version == 10 else 'bestMove'
    root, _ = root.split(f'gridInfo[{result}.x0]', 1)
    root = re.sub(r'^\s*cout << .*?;', '', root, flags=re.M)
    code.append('''
    int choose(int side, int turn, unsigned seed) {
        for(int s=0; s<64; ++s) gridInfo[s/8][s%8] = board[s];
        botColor=side; color=3-side; gameRound=turn;
        if(canMove(side,gridInfo).empty()) return -1;
    ''')
    if version == 10:
        code.append('gen.seed(seed);')
    if version >= 31:
        code.append('SEARCH_DEPTH=3;')
    code += [root, f'auto m={result};',
             'return pack(m.x0*8+m.y0,m.x1*8+m.y1,m.x2*8+m.y2);\n}']
    return '\n'.join(code)


def build(zig):
    code = [HEAD]
    for v in VERSIONS:
        file, = (ROOT / 'versions').glob(f'Amazons-v{v//10}.{v%10}-*.cpp')
        src = file.read_text(encoding='utf8')
        code.extend([f'namespace v{v} {{', engine(v, src) if v else example(src), '}'])
    code.append('''extern "C" int choose(int version, int side, int turn, unsigned seed) {
        if (side!=1 && side!=2) return -1;
        int queens[4]={};
        for(int v : board) { if (v>3) return -1; ++queens[v]; }
        if (queens[1]!=4 || queens[2]!=4) return -1;
        switch (version) {''')
    code += [f'case {v}: return v{v}::choose(side, turn, seed);' for v in VERSIONS]
    code.append('default: return -1; } }')
    with tempfile.TemporaryDirectory() as tmp:
        source = Path(tmp) / 'engines.cpp'
        source.write_text('\n'.join(code), encoding='utf8')
        subprocess.run([zig, 'c++', '-target', 'wasm32-wasi', '-O3', '-std=c++17',
                        '-mexec-model=reactor', '-fno-exceptions', '-s',
                        '-Wl,--export=cells', '-Wl,--export=choose', str(source),
                        '-o', str(ROOT / 'docs' / 'engines.wasm')], check=True)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--zig', default='zig')
    build(parser.parse_args().zig)
