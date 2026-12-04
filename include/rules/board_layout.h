#pragma once

#include <cstdint>

constexpr int BOARD_SIZE = 9;
constexpr int CELL_COUNT = BOARD_SIZE * BOARD_SIZE;
constexpr int WALL_GRID_SIZE = BOARD_SIZE - 1;
constexpr int WALL_SLOT_COUNT = WALL_GRID_SIZE * WALL_GRID_SIZE;
constexpr int WALLS_PER_PLAYER = 10;
constexpr int PLAYER_COUNT = 2;
constexpr int MAX_MOVE_COUNT = 100; // for both players
constexpr uint8_t NO_CELL = 255;

// cells: index y * 9 + x
int cell_index(int x, int y);
int cell_x(int cell);
int cell_y(int cell);

// wall slots: index y * 8 + x, one bit per slot
int slot_index(int x, int y);
int slot_x(int slot);
int slot_y(int slot);
uint64_t slot_bit(int slot);