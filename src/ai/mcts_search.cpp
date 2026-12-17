#include "ai/mcts_search.h"

#include "ai/mcts_config.h"
#include "ai/mcts_heuristics.h"
#include "ai/mcts_worker_pool.h"
#include "rules/move_rules.h"
#include "rules/path_finder.h"

#include <algorithm>
#include <cmath>
#include <functional>
#include <iostream>
#include <limits>
#include <string>

namespace mcts
{
	namespace
	{
		size_t allowed_children(int visits)
		{
			return static_cast<size_t>(mcts_config::widening_base
				+ mcts_config::widening_scale * std::sqrt(static_cast<double>(std::max(visits, 0))));
		}

		bool contains(const std::vector<node*>& path, const node* target)
		{
			return std::find(path.begin(), path.end(), target) != path.end();
		}
	}

	search_tree::search_tree(const game_state& root_state)
		: m_root_state(root_state)
	{
		const uint64_t hash = root_state.get_hash();
		if constexpr (mcts_config::use_transposition_table)
			m_root = m_table.insert(hash, make_node(root_state, NO_PLAYER_ID));
		else
			m_root = m_table.adopt(hash, make_node(root_state, NO_PLAYER_ID));

		if (!m_root->terminal)
			prepare(*m_root, root_state);

		apply_root_guards();
	}

	move_id search_tree::run(clock_type::time_point start, int budget_milliseconds, worker_pool* pool, int thread_count)
	{
		if (m_has_forced_move)
			return m_forced_move;

		const int usable = std::max(1, budget_milliseconds - mcts_config::time_margin_milliseconds);
		const auto deadline = start + std::chrono::milliseconds(usable);

		m_virtual_loss = mcts_config::virtual_loss || thread_count > 1;

		std::atomic<bool> stop{ false };
		const std::function<void(int)> job = [&](int)
		{
			uint64_t depth_sum = 0;
			const uint64_t done = run_worker(deadline, stop, depth_sum);
			m_iterations.fetch_add(done, std::memory_order_relaxed);
			m_depth_total.fetch_add(depth_sum, std::memory_order_relaxed);
		};

		if (pool != nullptr && thread_count > 1)
			pool->run(job, stop);
		else
			job(0);

		const move_id best = best_move();

		if constexpr (mcts_config::log_stats)
			print_stats(start, thread_count);

		return best;
	}

	uint64_t search_tree::run_worker(clock_type::time_point deadline, const std::atomic<bool>& stop, uint64_t& depth_sum)
	{
		uint64_t iterations = 0;
		clock_type::duration longest_iteration{};
		clock_type::time_point previous = clock_type::now();

		while (true)
		{
			depth_sum += run_iteration();
			++iterations;

			const clock_type::time_point now = clock_type::now();
			longest_iteration = std::max(longest_iteration, now - previous);
			previous = now;

			if (stop.load(std::memory_order_relaxed) || now + longest_iteration >= deadline)
				break;
		}
		return iterations;
	}

	size_t search_tree::run_iteration()
	{
		game_state state = m_root_state;

		std::vector<node*> path;
		path.reserve(64);
		descend(state, path);

		backpropagate(path, evaluate_leaf(state));
		return path.size();
	}

	void search_tree::descend(game_state& state, std::vector<node*>& path)
	{
		node* current = m_root;
		apply_virtual_loss(*current);
		path.push_back(current);

		while (true)
		{
			node* next = nullptr;
			bool expanded = false;
			{
				std::scoped_lock lock(current->mutex);

				if (current->terminal || state.is_terminal())
					return;

				if (!current->moves_ready)
					prepare(*current, state);

				if (can_expand(*current))
				{
					next = expand(*current, state, path);
					expanded = true;
				}
				else
				{
					const edge* chosen = select_child(*current);
					if (chosen == nullptr)
						return;
					state.play(chosen->move);
					next = chosen->target;
					if (contains(path, next))
						return;
				}

				apply_virtual_loss(*next);
			}

			path.push_back(next);
			if (expanded)
				return;
			current = next;
		}
	}

	bool search_tree::can_expand(const node& parent) const
	{
		if (parent.untried.count == 0)
			return false;
		if constexpr (!mcts_config::progressive_widening)
			return true;
		return parent.children.size() < allowed_children(parent.visits.load(std::memory_order_relaxed));
	}

	node* search_tree::expand(node& parent, game_state& state, const std::vector<node*>& path)
	{
		const move_id move = parent.untried.moves[--parent.untried.count];

		const int mover = state.get_current_player();
		state.play(move);
		const uint64_t hash = state.get_hash();

		node* child = nullptr;
		if constexpr (mcts_config::use_transposition_table)
		{
			child = m_table.find(hash);
			if (child == nullptr)
				child = m_table.insert(hash, make_node(state, mover));
			else
				m_hits.fetch_add(1, std::memory_order_relaxed);

			if (child->player_just_moved != mover || contains(path, child))
				child = m_table.adopt(hash, make_node(state, mover));
		}
		else
		{
			child = m_table.adopt(hash, make_node(state, mover));
		}

		parent.children.push_back(edge{ move, child });
		return child;
	}

	const edge* search_tree::select_child(const node& parent) const
	{
		const int parent_visits = std::max(1, parent.visits.load(std::memory_order_relaxed));
		const double log_parent = std::log(static_cast<double>(parent_visits));

		const edge* best = nullptr;
		double best_score = -std::numeric_limits<double>::infinity();
		for (const edge& candidate : parent.children)
		{
			const int visits = candidate.target->visits.load(std::memory_order_relaxed);
			if (visits <= 0)
				return &candidate;

			const int64_t wins = candidate.target->wins.load(std::memory_order_relaxed);
			const double score = static_cast<double>(wins) / (static_cast<double>(visits) * RESULT_SCALE)
				+ mcts_config::exploration * std::sqrt(log_parent / visits);
			if (score > best_score)
			{
				best_score = score;
				best = &candidate;
			}
		}
		return best;
	}

	void search_tree::backpropagate(const std::vector<node*>& path, int value_for_player0)
	{
		for (node* current : path)
		{
			const bool has_mover = current->player_just_moved != NO_PLAYER_ID;
			int result = 0;
			if (has_mover)
				result = current->player_just_moved == 0 ? value_for_player0 : -value_for_player0;

			if (m_virtual_loss)
			{
				if (has_mover)
					current->wins.fetch_add(RESULT_SCALE + result, std::memory_order_relaxed);
			}
			else
			{
				current->visits.fetch_add(1, std::memory_order_relaxed);
				if (has_mover)
					current->wins.fetch_add(result, std::memory_order_relaxed);
			}
		}
	}

	void search_tree::apply_virtual_loss(node& target) const
	{
		if (!m_virtual_loss)
			return;
		target.visits.fetch_add(1, std::memory_order_relaxed);
		if (target.player_just_moved != NO_PLAYER_ID)
			target.wins.fetch_sub(RESULT_SCALE, std::memory_order_relaxed);
	}

	void search_tree::apply_root_guards()
	{
		if constexpr (!mcts_config::root_guards)
			return;

		if (m_root->terminal)
			return;

		const board_state& board = m_root_state.get_board();
		const int player = m_root_state.get_current_player();
		const int opponent = 1 - player;

		move_list pawn_moves;
		move_rules::add_pawn_moves(board, pawn_moves);
		for (int i = 0; i < pawn_moves.count; ++i)
		{
			game_state next = m_root_state;
			next.play(pawn_moves.moves[i]);
			if (next.get_winner() == player)
			{
				m_forced_move = pawn_moves.moves[i];
				m_has_forced_move = true;
				return;
			}
		}

		if (path_finder::distance_to_goal(board, opponent) > 1)
			return;

		move_list legal;
		m_root_state.generate_legal_moves(legal);

		move_list safe;
		for (int i = 0; i < legal.count; ++i)
		{
			game_state next = m_root_state;
			next.play(legal.moves[i]);
			if (!can_win_next_move(next, opponent))
				safe.moves[safe.count++] = legal.moves[i];
		}

		if (safe.count > 0 && safe.count < legal.count)
		{
			prioritize_pawn_moves(safe);
			m_root->untried = safe;
		}
	}

	const edge* search_tree::best_child() const
	{
		const edge* best = nullptr;
		int best_visits = -1;
		for (const edge& candidate : m_root->children)
		{
			const int visits = candidate.target->visits.load();
			if (visits > best_visits)
			{
				best_visits = visits;
				best = &candidate;
			}
		}
		return best;
	}

	move_id search_tree::best_move() const
	{
		if (const edge* best = best_child())
			return best->move;

		move_list moves;
		m_root_state.generate_legal_moves(moves);
		return moves.moves[0];
	}

	void search_tree::print_stats(clock_type::time_point start, int thread_count) const
	{
		const double elapsed = std::chrono::duration<double, std::milli>(clock_type::now() - start).count();
		const edge* best = best_child();
		const int best_visits = best ? best->target->visits.load() : 0;
		const double value = (best && best_visits > 0) ? static_cast<double>(best->target->wins.load()) / best_visits / RESULT_SCALE : 0.0;

		const uint64_t iterations = m_iterations.load();
		const double average_depth = iterations > 0 ? static_cast<double>(m_depth_total.load()) / iterations : 0.0;

		int wall_children = 0;
		for (const edge& candidate : m_root->children)
		{
			if (!move_codec::is_pawn(candidate.move))
				++wall_children;
		}

		std::cerr << "mcts: " << thread_count << " threads, " << iterations << " iterations ("
			<< static_cast<uint64_t>(iterations / std::max(1.0, elapsed) * 1000.0) << "/s), best "
			<< (best ? move_codec::to_text(best->move) : std::string("none"))
			<< " visits=" << best_visits << " value=" << value
			<< " depth " << average_depth << " root " << m_root->children.size() << " children (" << wall_children << " walls)"
			<< " in " << elapsed << " ms, tt " << m_table.size() << " nodes "
			<< m_hits.load() << " hits" << std::endl;
	}

	std::unique_ptr<node> search_tree::make_node(const game_state& state, int mover)
	{
		auto created = std::make_unique<node>(mover);
		created->terminal = state.is_terminal();
		return created;
	}

	void search_tree::prepare(node& target, const game_state& state)
	{
		generate_candidate_moves(state, target.untried);
		target.moves_ready = true;
	}
}
