#pragma once

#include <array>
#include <cstdint>

#include "rules/board_layout.h"

struct board_state
{
	uint64_t horizontal_walls = 0;
	uint64_t vertical_walls = 0;
	uint64_t hash = 0;
	std::array<uint8_t, PLAYER_COUNT> pawns{};
	std::array<uint8_t, PLAYER_COUNT> walls_left{};
	uint8_t current_player = 0;
	uint8_t move_count = 0; // for both players
};