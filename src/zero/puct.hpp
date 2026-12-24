#pragma once

// Zero's standalone PUCT core.
// This header intentionally has no Stockfish/StockZero search, Position, NNUE,
// transposition-table, thread-pool, or UCI dependencies.
//
// Game adapter contract:
//   using State, Move;
//   std::vector<Move> legal_moves(const State&) const;
//   Evaluation evaluate(const State&, const std::vector<Move>&) const;
//   State apply(const State&, const Move&) const;
//   std::optional<double> terminal_value(const State&) const;
//
// Evaluation.value is from the current side-to-move's perspective in [-1, 1].
// Evaluation.priors must contain one non-negative prior per legal move.

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <memory>
#include <optional>
#include <stdexcept>
#include <utility>
#include <vector>

namespace zero {

struct Evaluation {
    double value = 0.0;
    std::vector<double> priors;
};

struct SearchConfig {
    double cpuct = 1.5;
    double fpu_reduction = 0.20;
    double prior_epsilon = 1e-8;
    std::size_t simulations = 800;
};

struct SearchStats {
    std::size_t simulations = 0;
    std::size_t expansions = 0;
};

template <class Move>
struct Node;

template <class Move>
struct Edge {
    Move move;
    double prior = 0.0;
    std::size_t visits = 0;
    double value_sum = 0.0;
    std::unique_ptr<Node<Move>> child;

    double mean_value() const {
        return visits ? value_sum / static_cast<double>(visits) : 0.0;
    }
};

template <class Move>
struct Node {
    std::size_t visits = 0;
    double value_sum = 0.0;
    bool expanded = false;
    std::vector<Edge<Move>> edges;

    double mean_value() const {
        return visits ? value_sum / static_cast<double>(visits) : 0.0;
    }
};

template <class Game>
class PUCT {
public:
    using State = typename Game::State;
    using Move = typename Game::Move;

    explicit PUCT(SearchConfig config = {}) : config_(config) {
        if (config_.cpuct < 0.0 || config_.simulations == 0)
            throw std::invalid_argument("invalid Zero PUCT configuration");
    }

    const SearchStats& run(const Game& game, const State& root_state) {
        root_ = std::make_unique<Node<Move>>();
        stats_ = {};
        for (std::size_t i = 0; i < config_.simulations; ++i) {
            State state = root_state;
            simulate(game, state, *root_);
            ++stats_.simulations;
        }
        return stats_;
    }

    const Node<Move>* root() const { return root_.get(); }

    const Edge<Move>* best_move() const {
        if (!root_ || root_->edges.empty()) return nullptr;
        return &*std::max_element(root_->edges.begin(), root_->edges.end(),
            [](const Edge<Move>& a, const Edge<Move>& b) {
                if (a.visits != b.visits) return a.visits < b.visits;
                return a.mean_value() < b.mean_value();
            });
    }

private:
    SearchConfig config_;
    SearchStats stats_;
    std::unique_ptr<Node<Move>> root_;

    static double clamp_value(double value) {
        return std::max(-1.0, std::min(1.0, value));
    }

    double simulate(const Game& game, State& state, Node<Move>& node) {
        if (const auto terminal = game.terminal_value(state)) {
            const double value = clamp_value(*terminal);
            ++node.visits;
            node.value_sum += value;
            return value;
        }

        if (!node.expanded) {
            const auto moves = game.legal_moves(state);
            if (moves.empty()) {
                ++node.visits;
                return 0.0;
            }

            Evaluation evaluation = game.evaluate(state, moves);
            if (evaluation.priors.size() != moves.size())
                throw std::logic_error("Zero evaluator returned wrong prior count");

            double prior_sum = 0.0;
            for (double p : evaluation.priors)
                prior_sum += std::max(0.0, p);

            node.edges.reserve(moves.size());
            for (std::size_t i = 0; i < moves.size(); ++i) {
                const double raw = std::max(0.0, evaluation.priors[i]);
                const double prior = prior_sum > config_.prior_epsilon
                    ? raw / prior_sum
                    : 1.0 / static_cast<double>(moves.size());
                node.edges.push_back(Edge<Move>{moves[i], prior, 0, 0.0, nullptr});
            }
            node.expanded = true;
            ++stats_.expansions;

            const double value = clamp_value(evaluation.value);
            ++node.visits;
            node.value_sum += value;
            return value;
        }

        Edge<Move>* selected = nullptr;
        double best_score = -1e100;
        const double parent_visits = static_cast<double>(node.visits);
        const double fpu = node.mean_value() - config_.fpu_reduction;

        for (auto& edge : node.edges) {
            const double q = edge.visits ? edge.mean_value() : fpu;
            const double u = config_.cpuct * edge.prior *
                std::sqrt(parent_visits + 1.0) /
                (1.0 + static_cast<double>(edge.visits));
            const double score = q + u;
            if (!selected || score > best_score) {
                selected = &edge;
                best_score = score;
            }
        }

        state = game.apply(state, selected->move);
        if (!selected->child)
            selected->child = std::make_unique<Node<Move>>();

        const double child_value = simulate(game, state, *selected->child);
        const double value = -child_value;
        ++selected->visits;
        selected->value_sum += value;
        ++node.visits;
        node.value_sum += value;
        return value;
    }
};

} // namespace zero
