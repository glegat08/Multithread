#pragma once

#include <array>
#include <cstdint>

#include "rules/board_layout.h"

constexpr int UP = 0;
constexpr int RIGHT = 1;
constexpr int DOWN = 2;
constexpr int LEFT = 3;
constexpr int DIRECTION_COUNT = 4;

struct step_tables
{
	std::array<std::array<uint8_t, CELL_COUNT>, DIRECTION_COUNT> neighbor{}; // NO_CELL outside the board
	std::array<std::array<uint64_t, CELL_COUNT>, DIRECTION_COUNT> blockers{}; // wall slots that cut the step
};

extern const step_tables STEPS;

int turn_left(int direction);
int turn_right(int direction);
bool is_blocked_by_horizontal_walls(int direction);