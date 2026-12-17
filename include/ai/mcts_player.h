#pragma once

#include <cstdint>
#include <memory>

#include "ai/player.h"

class mcts_worker_pool;

struct mcts_config
{
	static constexpr double exploration = 1.41421356237;
	static constexpr int max_playout_depth = 120;
	static constexpr int time_margin_milliseconds = 150;
	static constexpr bool virtual_loss = false;
	static constexpr bool forward_pawn_moves_only = true;
	static constexpr int wall_radius = 9;
	static constexpr bool useful_walls_only = true;
	static constexpr int wall_min_net_gain = 1;
	static constexpr int pawn_probability_percent = 80;
	static constexpr bool greedy_pawn_moves = true;
	static constexpr bool use_transposition_table = true;
	static constexpr bool log_stats = false;
};

class mcts_player : public player
{
public:
	mcts_player();
	~mcts_player() override;

	move_id choose_move(const game_state& state, const search_limits& limits) override;

private:
	uint64_t m_seed;
	uint64_t m_search_count;
	std::unique_ptr<mcts_worker_pool> m_pool;
};