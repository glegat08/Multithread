#pragma once

#include "ai/player.h"

class mcts_player : public player
{
public:
	move_id choose_move(const game_state& state, const search_limits& limits) override;

private:
};