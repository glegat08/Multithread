#include "ai/mcts_player.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <iostream>
#include <limits>
#include <memory>
#include <mutex>
#include <random>
#include <vector>

namespace
{
	using clock_type = std::chrono::steady_clock;

	constexpr int NO_PLAYER_ID = -1;

	uint32_t random_below(std::mt19937& rng, uint32_t n)
	{
		return static_cast<uint32_t>((static_cast<uint64_t>(rng()) * n) >> 32);
	}

	struct node
	{
		node(move_id node_move, int player)
			: move(node_move)
			, player_just_moved(player)
		{}

		const move_id move;
		const int player_just_moved;
		bool terminal = false;

		std::atomic<int32_t> visits{ 0 };
		std::atomic<int32_t> wins{ 0 };

		std::mutex mutex;
		move_list untried;
		std::vector<std::unique_ptr<node>> children;
	};

	class mcts_search
	{
	public:
		mcts_search(const mcts_config& config, const game_state& root_state)
			: m_config(config)
			, m_root_state(root_state)
			, m_root(std::make_unique<node>(move_id{ 0 }, NO_PLAYER_ID))
			, m_iterations(0)
		{
			m_root->terminal = root_state.is_terminal();
			if (!m_root->terminal)
				root_state.generate_legal_moves(m_root->untried);
		}

		move_id run(int budget_milliseconds, uint64_t seed)
		{
			const auto start = clock_type::now();
			const int usable = std::max(1, budget_milliseconds - m_config.time_margin_milliseconds);
			const auto deadline = start + std::chrono::milliseconds(usable);

			std::atomic<bool> stop{ false };
			std::mt19937 rng(static_cast<std::mt19937::result_type>(seed));
			m_iterations = run_worker(rng, deadline, stop);

			const move_id best = best_move();

			if (m_config.log_stats)
				print_stats(start);

			return best;
		}

	private:
		uint64_t run_worker(std::mt19937& rng, clock_type::time_point deadline, const std::atomic<bool>& stop)
		{
			uint64_t iterations = 0;
			do
			{
				run_iteration(rng);
				++iterations;
			} while (!stop.load(std::memory_order_relaxed) && clock_type::now() < deadline);
			return iterations;
		}

		void run_iteration(std::mt19937& rng)
		{
			game_state state = m_root_state;

			std::vector<node*> path;
			path.reserve(64);
			descend(state, rng, path);

			const int result_for_player0 = playout(state, rng);

			backpropagate(path, result_for_player0);
		}

		void descend(game_state& state, std::mt19937& rng, std::vector<node*>& path)
		{
			node* current = m_root.get();
			apply_virtual_loss(*current);
			path.push_back(current);

			while (true)
			{
				node* next = nullptr;
				bool expanded = false;
				{
					std::scoped_lock lock(current->mutex);

					if (current->terminal)
						return;

					if (current->untried.count > 0)
					{
						next = expand(*current, state, rng);
						expanded = true;
					}
					else
					{
						next = select_child(*current);
						state.play(next->move);
					}
					apply_virtual_loss(*next);
				}

				path.push_back(next);
				if (expanded)
					return;
				current = next;
			}
		}

		node* expand(node& parent, game_state& state, std::mt19937& rng)
		{
			const uint32_t index = random_below(rng, static_cast<uint32_t>(parent.untried.count));
			const move_id move = parent.untried.moves[index];
			parent.untried.moves[index] = parent.untried.moves[parent.untried.count - 1];
			--parent.untried.count;

			const int mover = state.get_current_player();
			state.play(move);

			auto child = std::make_unique<node>(move, mover);
			child->terminal = state.is_terminal();
			if (!child->terminal)
				state.generate_legal_moves(child->untried);

			node* raw = child.get();
			parent.children.push_back(std::move(child));
			return raw;
		}

		node* select_child(node& parent) const
		{
			const int parent_visits = std::max(1, parent.visits.load(std::memory_order_relaxed));
			const double log_parent = std::log(static_cast<double>(parent_visits));

			node* best = nullptr;
			double best_score = -std::numeric_limits<double>::infinity();
			for (auto& child : parent.children)
			{
				const int visits = child->visits.load(std::memory_order_relaxed);
				if (visits <= 0)
					return child.get();

				const int wins = child->wins.load(std::memory_order_relaxed);
				const double score = static_cast<double>(wins) / visits
					+ m_config.exploration * std::sqrt(log_parent / visits);
				if (score > best_score)
				{
					best_score = score;
					best = child.get();
				}
			}
			return best;
		}

		int playout(game_state& state, std::mt19937& rng) const
		{
			move_list moves;
			for (int depth = 0; depth < m_config.max_playout_depth && !state.is_terminal(); ++depth)
			{
				state.generate_legal_moves(moves);
				state.play(moves.moves[random_below(rng, static_cast<uint32_t>(moves.count))]);
			}

			if (state.is_terminal())
			{
				const float result = state.result_for(0);
				if (result > 0.5f)
					return 1;
				if (result < 0.5f)
					return -1;
				return 0;
			}

			const int distance_player0 = state.distance_to_goal(0);
			const int distance_player1 = state.distance_to_goal(1);
			if (distance_player1 > distance_player0)
				return 1;
			if (distance_player1 < distance_player0)
				return -1;
			return 0;
		}

		void backpropagate(const std::vector<node*>& path, int result_for_player0)
		{
			for (node* current : path)
			{
				const bool has_mover = current->player_just_moved != NO_PLAYER_ID;
				int result = 0;
				if (has_mover)
					result = current->player_just_moved == 0 ? result_for_player0 : -result_for_player0;

				if (m_config.virtual_loss)
				{
					if (has_mover)
						current->wins.fetch_add(1 + result, std::memory_order_relaxed);
				}
				else
				{
					current->visits.fetch_add(1, std::memory_order_relaxed);
					if (has_mover)
						current->wins.fetch_add(result, std::memory_order_relaxed);
				}
			}
		}

		void apply_virtual_loss(node& target) const
		{
			if (!m_config.virtual_loss)
				return;
			target.visits.fetch_add(1, std::memory_order_relaxed);
			if (target.player_just_moved != NO_PLAYER_ID)
				target.wins.fetch_sub(1, std::memory_order_relaxed);
		}

		const node* best_child() const
		{
			const node* best = nullptr;
			int best_visits = -1;
			for (const auto& child : m_root->children)
			{
				const int visits = child->visits.load();
				if (visits > best_visits)
				{
					best_visits = visits;
					best = child.get();
				}
			}
			return best;
		}

		move_id best_move() const
		{
			if (const node* best = best_child())
				return best->move;

			move_list moves;
			m_root_state.generate_legal_moves(moves);
			return moves.moves[0];
		}

		void print_stats(clock_type::time_point start) const
		{
			const double elapsed = std::chrono::duration<double, std::milli>(clock_type::now() - start).count();
			const node* best = best_child();
			const int best_visits = best ? best->visits.load() : 0;
			const double win_rate = (best && best_visits > 0) ? static_cast<double>(best->wins.load()) / best_visits : 0.0;

			std::cerr << "mcts: " << m_iterations << " iterations ("
				<< static_cast<uint64_t>(m_iterations / std::max(1.0, elapsed) * 1000.0) << "/s), best "
				<< (best ? move_codec::to_text(best->move) : std::string("none"))
				<< " visits=" << best_visits << " w/n=" << win_rate
				<< " in " << elapsed << " ms" << std::endl;
		}

		mcts_config m_config;
		game_state m_root_state;
		std::unique_ptr<node> m_root;
		uint64_t m_iterations;
	};
}

mcts_player::mcts_player(mcts_config config)
	: m_config(config)
	, m_search_count(0)
{}

move_id mcts_player::choose_move(const game_state& state, const search_limits& limits)
{
	mcts_search search(m_config, state);
	return search.run(limits.budget_milliseconds, m_config.seed + m_search_count++);
}