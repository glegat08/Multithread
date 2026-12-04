#pragma once

#include <cstdint>

#include "rules/board_state.h"
#include "rules/move_codec.h"

class naive_move_generator
{
public:
	static void generate(const board_state& board, move_list& list); // one search per free wall

private:
	static bool has_wall(uint64_t walls, int x, int y); // false outside the wall grid
	static bool overlaps_existing_wall(const board_state& board, bool horizontal, int x, int y);
};