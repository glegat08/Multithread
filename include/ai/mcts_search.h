#pragma once

#include <atomic>
#include <chrono>
#include <cstdint>
#include <memory>
#include <vector>

#include "ai/mcts_node.h"
#include "ai/mcts_transposition_table.h"
#include "rules/game_state.h"

namespace mcts
{
	class worker_pool;

	using clock_type = std::chrono::steady_clock;

	class search_tree
	{
	public:
		explicit search_tree(const game_state& root_state);

		move_id run(clock_type::time_point start, int budget_milliseconds, worker_pool* pool, int thread_count);

	private:
		uint64_t run_worker(clock_type::time_point deadline, const std::atomic<bool>& stop, uint64_t& depth_sum);
		size_t run_iteration();
		void descend(game_state& state, std::vector<node*>& path);
		bool can_expand(const node& parent) const;
		node* expand(node& parent, game_state& state, const std::vector<node*>& path);
		const edge* select_child(const node& parent) const;
		void backpropagate(const std::vector<node*>& path, int value_for_player0);
		void apply_virtual_loss(node& target) const;
		void apply_root_guards();
		const edge* best_child() const;
		move_id best_move() const;
		void print_stats(clock_type::time_point start, int thread_count) const;

		static std::unique_ptr<node> make_node(const game_state& state, int mover);
		static void prepare(node& target, const game_state& state);

		game_state m_root_state;
		transposition_table m_table;
		node* m_root = nullptr;
		std::atomic<uint64_t> m_iterations{ 0 };
		std::atomic<uint64_t> m_hits{ 0 };
		std::atomic<uint64_t> m_depth_total{ 0 };
		bool m_virtual_loss = false;
		move_id m_forced_move = 0;
		bool m_has_forced_move = false;
	};
}
