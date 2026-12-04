#pragma once

#include "ai/search_limits.h"
#include "rules/game_state.h"

class player
{
public:
	virtual ~player() = default;

	virtual move_id choose_move(const game_state& state, const search_limits& limits) = 0; // a legal move for the current player
};