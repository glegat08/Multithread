#pragma once

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <iostream>
#include <limits>
#include <memory>
#include <mutex>
#include <random>
#include <vector>

namespace ai
{

    using Rng = std::mt19937;

    inline std::uint32_t RandomBelow(Rng& rng, std::uint32_t n)
    {
        return static_cast<std::uint32_t>((static_cast<std::uint64_t>(rng()) * n) >> 32);
    }

    struct MctsConfig
    {
        double        exploration = 1.41421356237;
        int           maxPlayoutDepth = 200;
        int           timeMarginMs = 15;
        int           clockCheckEvery = 16;
        bool          virtualLoss = false;
        std::uint64_t seed = 12345;
        bool          logStats = false;
    };

    struct SearchStats
    {
        std::uint64_t iterations = 0;
        int           rootVisits = 0;
        int           bestVisits = 0;
        double        bestWinRate = 0.0;
        double        elapsedMs = 0.0;
    };

    template <class State>
    class Mcts
    {
    public:
        using Move = typename State::Move;
        using Clock = std::chrono::steady_clock;

        explicit Mcts(MctsConfig config = {}) : m_cfg(config) {}

        Move Search(const State& rootState, std::chrono::milliseconds budget)
        {
            const auto start = Clock::now();
            const auto deadline = start + budget - std::chrono::milliseconds(m_cfg.timeMarginMs);

            Reset(rootState);

            std::atomic<bool> stop{ false };
            Rng rng(static_cast<Rng::result_type>(m_cfg.seed));
            m_stats = {};
            m_stats.iterations = RunWorker(rootState, rng, deadline, stop);

            const Move best = BestMove();

            m_stats.elapsedMs = std::chrono::duration<double, std::milli>(Clock::now() - start).count();
            FillStats();
            if (m_cfg.logStats) PrintStats();
            return best;
        }

        const SearchStats& LastStats() const { return m_stats; }

    private:
        struct Node
        {
            Node(Move m, int player) : move(m), playerJustMoved(player) {}

            const Move move;
            const int  playerJustMoved;
            bool       terminal = false;

            std::atomic<std::int32_t> visits{ 0 };
            std::atomic<std::int32_t> wins{ 0 };

            std::mutex mutex;
            std::vector<Move>                  untried;
            std::vector<std::unique_ptr<Node>> children;
        };

        std::uint64_t RunWorker(const State& rootState, Rng& rng,
            Clock::time_point deadline,
            const std::atomic<bool>& stop)
        {
            std::uint64_t it = 0;
            do
            {
                RunIteration(rootState, rng);
                ++it;
                if (stop.load(std::memory_order_relaxed)) break;
                if (it % static_cast<std::uint64_t>(m_cfg.clockCheckEvery) == 0 &&
                    Clock::now() >= deadline) break;
            } while (true);
            return it;
        }

        void RunIteration(const State& rootState, Rng& rng)
        {
            State state = rootState;

            std::vector<Node*> path;
            path.reserve(64);
            Descend(state, rng, path);

            const bool finished = Playout(state, rng);

            Backpropagate(path, state, finished);
        }

        void Descend(State& state, Rng& rng, std::vector<Node*>& path)
        {
            Node* node = m_root.get();
            ApplyVirtualLoss(*node);
            path.push_back(node);

            while (true)
            {
                Node* next = nullptr;
                bool  expanded = false;
                {
                    std::scoped_lock lock(node->mutex);

                    if (node->terminal) return;

                    if (!node->untried.empty())
                    {
                        next = Expand(*node, state, rng);
                        expanded = true;
                    }
                    else
                    {
                        next = SelectChild(*node);
                        state.Play(next->move);
                    }
                    ApplyVirtualLoss(*next);
                }

                path.push_back(next);
                if (expanded) return;
                node = next;
            }
        }

        Node* Expand(Node& node, State& state, Rng& rng)
        {
            const std::uint32_t idx = RandomBelow(rng, static_cast<std::uint32_t>(node.untried.size()));
            const Move move = node.untried[idx];
            node.untried[idx] = node.untried.back();
            node.untried.pop_back();

            const int mover = state.GetCurrentPlayer();
            state.Play(move);

            auto child = std::make_unique<Node>(move, mover);
            child->terminal = state.IsTerminal();
            if (!child->terminal)
            {
                const auto moves = state.GetLegalMoves();
                child->untried.assign(moves.begin(), moves.end());
            }
            Node* raw = child.get();
            node.children.push_back(std::move(child));
            return raw;
        }

        Node* SelectChild(Node& node) const
        {
            const int    parentN = std::max(1, node.visits.load(std::memory_order_relaxed));
            const double logN = std::log(static_cast<double>(parentN));

            Node* best = nullptr;
            double bestScore = -std::numeric_limits<double>::infinity();
            for (auto& c : node.children)
            {
                const int n = c->visits.load(std::memory_order_relaxed);
                if (n <= 0) return c.get();

                const int    w = c->wins.load(std::memory_order_relaxed);
                const double score = static_cast<double>(w) / n
                    + m_cfg.exploration * std::sqrt(logN / n);
                if (score > bestScore) { bestScore = score; best = c.get(); }
            }
            return best;
        }

        bool Playout(State& state, Rng& rng) const
        {
            for (int depth = 0; depth < m_cfg.maxPlayoutDepth; ++depth)
            {
                if (state.IsTerminal()) return true;
                const auto moves = state.GetLegalMoves();
                state.Play(moves[RandomBelow(rng, static_cast<std::uint32_t>(moves.size()))]);
            }
            return state.IsTerminal();
        }

        void Backpropagate(const std::vector<Node*>& path, const State& state, bool finished)
        {
            for (Node* n : path)
            {
                const bool hasMover = n->playerJustMoved >= 0;
                const int  result = (finished && hasMover) ? state.ResultFor(n->playerJustMoved) : 0;

                if (m_cfg.virtualLoss)
                {
                    if (hasMover) n->wins.fetch_add(1 + result, std::memory_order_relaxed);
                }
                else
                {
                    n->visits.fetch_add(1, std::memory_order_relaxed);
                    if (hasMover) n->wins.fetch_add(result, std::memory_order_relaxed);
                }
            }
        }

        void ApplyVirtualLoss(Node& n) const
        {
            if (!m_cfg.virtualLoss) return;
            n.visits.fetch_add(1, std::memory_order_relaxed);
            if (n.playerJustMoved >= 0) n.wins.fetch_sub(1, std::memory_order_relaxed);
        }

        void Reset(const State& rootState)
        {
            m_root = std::make_unique<Node>(Move{}, -1);
            m_root->terminal = rootState.IsTerminal();
            if (!m_root->terminal)
            {
                const auto moves = rootState.GetLegalMoves();
                m_root->untried.assign(moves.begin(), moves.end());
            }
        }

        const Node* BestChild() const
        {
            const Node* best = nullptr;
            int bestN = -1;
            for (const auto& c : m_root->children)
            {
                const int n = c->visits.load();
                if (n > bestN) { bestN = n; best = c.get(); }
            }
            return best;
        }

        Move BestMove() const
        {
            const Node* best = BestChild();
            return best ? best->move : Move{};
        }

        void FillStats()
        {
            m_stats.rootVisits = m_root->visits.load();
            if (const Node* b = BestChild())
            {
                m_stats.bestVisits = b->visits.load();
                m_stats.bestWinRate = m_stats.bestVisits > 0
                    ? static_cast<double>(b->wins.load()) / m_stats.bestVisits : 0.0;
            }
        }

        void PrintStats() const
        {
            std::cerr << "[mcts] it=" << m_stats.iterations
                << " (" << static_cast<std::uint64_t>(m_stats.iterations / std::max(1.0, m_stats.elapsedMs) * 1000.0) << "/s)"
                << " best N=" << m_stats.bestVisits
                << " W/N=" << m_stats.bestWinRate
                << " t=" << m_stats.elapsedMs << "ms\n";
        }

        MctsConfig            m_cfg;
        std::unique_ptr<Node> m_root;
        SearchStats           m_stats;
    };

}