#pragma once

#include <array>
#include <cstdint>
#include <string>

#include "rules/board_layout.h"

// 0 - 80 pawn, 81-144 horizontal wall, 145-208 vertical wall
using move_id = uint8_t;

constexpr int FIRST_HORIZONTAL_MOVE = CELL_COUNT;
constexpr int FIRST_VERTICAL_MOVE = FIRST_HORIZONTAL_MOVE + WALL_SLOT_COUNT;
constexpr int MOVE_ID_COUNT = FIRST_VERTICAL_MOVE + WALL_SLOT_COUNT;
constexpr int MAX_LEGAL_MOVES = 8 + 2 * WALL_SLOT_COUNT;

struct move_list
{
	std::array<move_id, MAX_LEGAL_MOVES> moves{};
	int count = 0;

	void add(int move);
};

class move_codec
{
public:
	static move_id pawn(int cell);
	static move_id horizontal(int slot);
	static move_id vertical(int slot);

	static bool is_pawn(move_id move);
	static bool is_horizontal(move_id move);
	static int slot_of(move_id move);

	static std::string to_text(move_id move); // "P 2 5", "H 0 1", "V 4 3"
	static bool try_parse(char type, int x, int y, move_id& move); // false if unknown
};