#pragma once

struct mcts_config
{
	static constexpr double exploration = 1.0;
	static constexpr int time_margin_milliseconds = 100;
	static constexpr bool virtual_loss = false;
	static constexpr bool use_transposition_table = true;
	static constexpr bool progressive_widening = true;
	static constexpr int widening_base = 2;
	static constexpr double widening_scale = 1.0;
	static constexpr bool root_guards = true;
	static constexpr bool forward_pawn_moves_only = true;
	static constexpr int wall_min_net_gain = 1;
	static constexpr bool wall_prep_moves = true;
	static constexpr int pawn_priority = 5;
	static constexpr double eval_scale = 4.0;
	static constexpr double eval_wall_weight = 0.25;
	static constexpr bool log_stats = false;
};
