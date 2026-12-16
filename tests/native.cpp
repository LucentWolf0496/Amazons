// Windows / MinGW-w64: see README. Compile the archived and GUI engines together.
#include "../Amazons-v4.0-gui.cpp"
#include <iostream>
#include <iomanip>
#include <thread>
#include <cassert>
namespace original {
#include "../versions/Amazons-v3.2-final.cpp"
}

int main() {
    using namespace game;
    Game g;
    g.start(Normal, Black);
    Board board = g.match.pos.board;
    // Compare the entire move list and all evaluation phases on a reproducible game.
    mt19937 rng(496);
    for (int round = 1; round <= 56; ++round) {
        int side = round % 2 ? Black : White;
        auto moves = engine::canMove(side, board);
        auto old = original::canMove(side, board);
        assert(moves.size() == old.size());
        for (size_t i = 0; i < moves.size(); ++i) {
            Move m = moves[i]; auto n = old[i];
            assert(m.x0 == n.x0 && m.x1 == n.x1 && m.x2 == n.x2 &&
                   m.y0 == n.y0 && m.y1 == n.y1 && m.y2 == n.y2);
        }
        for (int color : {Black, White})
            assert(engine::evaluate(board, color, round) == original::evaluate(board, color, round));
        if (moves.empty()) break;
        if (round == 1 || round == 20 || round == 35) {
            engine::Search ai{side, round};
            original::botColor = side;
            original::gameRound = round;
            original::startTime1 = ai.startTime1 = chrono::high_resolution_clock::now();
            auto copy = board;
            double value = ai.ABSearch(board, 1, -200000, 200000, true, round);
            assert(value == original::ABSearch(board, 1, -200000, 200000, true, round));
            assert(board == copy);
        }
        Move m = moves[rng() % moves.size()];
        cell(board, from(m)) = 0; cell(board, to(m)) = side; cell(board, block(m)) = Wall;
    }
    for (int side : {Black, White}) for (int s = 0; s < 64; ++s)
        assert(ui::squareAt(ui::center(s, side), side) == s);
    g.start(Magic, Black);
    assert(!g.click(58) && g.click(2) && g.click(26));
    assert(g.selectable(2) && g.match.pos.board == Match{}.pos.board);
    g.back();
    assert(g.click(26) && g.click(2) && g.phase == Phase::Clear);
    assert(g.click(2) && g.phase == Phase::Build && cell(g.match.pos.board, 2) == 0);
    g.match.spell(26, false);
    assert(cell(g.match.pos.board, 26) == Black && cell(g.match.pos.board, 27) == Wall);
    g.match.undo();
    assert(!g.match.canUndo && g.match.pos.clear && g.match.pos.build && g.match.pos.board == Match{}.pos.board);

    g.start(Easy, White);
    while (!g.humanTurn()) { this_thread::sleep_for(Ms(10)); g.tick(); }
    assert(g.match.pos.round == 2 && !g.canUndo());
    const Board before = g.match.pos.board;
    auto m = g.legal.front();
    assert(g.click(from(m)) && g.click(to(m)) && g.click(block(m)));
    while (!g.humanTurn()) { this_thread::sleep_for(Ms(10)); g.tick(); }
    auto file = fs::temp_directory_path() / ("amazons-test-" + to_string(GetCurrentProcessId()) + ".txt");
    Match copy;
    assert(save(file, g.match) && load(file, copy));
    assert(copy.pos.board == g.match.pos.board && copy.log.size() == 3);
    copy.undo(); assert(copy.pos.board == before);
    ifstream in(file); string text((istreambuf_iterator<char>(in)), {}); in.close();
    ofstream(file) << text.substr(0, text.find("V4")); // v3.2 without history
    assert(load(file, copy) && copy.log.empty() && copy.canUndo);
    ofstream(file) << "0 1 broken";
    assert(!load(file, copy) && copy.pos.board == g.match.pos.board);
    fs::remove(file);
    g.start(Challenge, Black);
    g.started -= Ms(30001);
    assert(g.tick() && g.phase == Phase::End && !g.canUndo());
    cout << "Desktop regression checks passed\n";
}
