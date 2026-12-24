#include "puct.hpp"

#include <cassert>
#include <optional>
#include <string>
#include <vector>

struct TinyGame {
    using State = int;
    using Move = int;

    std::vector<Move> legal_moves(const State& state) const {
        return state >= 2 ? std::vector<Move>{} : std::vector<Move>{0, 1};
    }

    zero::Evaluation evaluate(const State&, const std::vector<Move>& moves) const {
        return {0.0, std::vector<double>(moves.size(), 1.0)};
    }

    State apply(const State& state, const Move& move) const {
        return state + 1 + move;
    }

    std::optional<double> terminal_value(const State& state) const {
        if (state >= 2) return state == 2 ? 1.0 : -1.0;
        return std::nullopt;
    }
};

int main() {
    TinyGame game;
    zero::PUCT<TinyGame> search({1.5, 0.2, 1e-8, 64});
    const auto& stats = search.run(game, 0);
    assert(stats.simulations == 64);
    assert(search.root() != nullptr);
    assert(search.root()->expanded);
    assert(!search.root()->edges.empty());
    assert(search.best_move() != nullptr);
}
