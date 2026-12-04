#pragma once

#include <cstdint>

#include "rules/board_state.h"
#include "rules/move_codec.h"

class move_rules
{
public:
	static bool can_step(const board_state& board, int cell, int direction); // false on a wall or the border
	static void add_pawn_moves(const board_state& board, move_list& list);
	static uint64_t free_horizontal_slots(const board_state& board); // one bit per slot without overlap
	static uint64_t free_vertical_slots(const board_state& board);
};