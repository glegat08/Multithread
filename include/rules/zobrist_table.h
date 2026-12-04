#pragma once

#include <array>
#include <cstdint>

#include "rules/board_layout.h"

struct zobrist_table
{
	std::array<std::array<uint64_t, CELL_COUNT>, PLAYER_COUNT> pawn{};
	std::array<uint64_t, WALL_SLOT_COUNT> horizontal{};
	std::array<uint64_t, WALL_SLOT_COUNT> vertical{};
	std::array<std::array<uint64_t, WALLS_PER_PLAYER + 1>, PLAYER_COUNT> walls_left{};
	uint64_t side_to_move = 0;
};

extern const zobrist_table ZOBRIST;