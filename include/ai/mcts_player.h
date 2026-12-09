#pragma once

#include <cstdint>
#include <memory>
#include "ai/player.h"

class mcts_worker_pool;
struct mcts_config
{
	double exploration = 1.41421356237;
	int max_playout_depth = 120;
	int time_margin_milliseconds = 20;
	bool virtual_loss = false;
	bool forward_pawn_moves_only = true;
	int wall_radius = 2;
	int pawn_probability_percent = 70;
	bool greedy_pawn_moves = true;
	uint64_t seed = 0;
	bool log_stats = false;
};

class mcts_player : public player
{
public:
	explicit mcts_player(mcts_config config = {});

	move_id choose_move(const game_state& state, const search_limits& limits) override;
	~mcts_player() override;

private:
	mcts_config m_config;
	uint64_t m_search_count;
	std::unique_ptr<mcts_worker_pool> m_pool;
};