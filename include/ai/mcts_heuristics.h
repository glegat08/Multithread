#pragma once

#include "rules/game_state.h"
#include "rules/move_codec.h"

namespace mcts
{
	void generate_candidate_moves(const game_state& state, move_list& moves);
	void prioritize_pawn_moves(move_list& moves);
	bool can_win_next_move(const game_state& state, int player);
	int evaluate_leaf(const game_state& state);
}
