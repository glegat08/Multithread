#include "rules/move_rules.h"

#include "rules/step_tables.h"

static constexpr uint64_t FIRST_COLUMN = 0x0101010101010101ull;
static constexpr uint64_t LAST_COLUMN = 0x8080808080808080ull;

bool move_rules::can_step(const board_state& board, int cell, int direction)
{
	uint64_t walls = is_blocked_by_horizontal_walls(direction) ? board.horizontal_walls : board.vertical_walls;

	return STEPS.neighbor[direction][cell] != NO_CELL && (walls & STEPS.blockers[direction][cell]) == 0;
}

void move_rules::add_pawn_moves(const board_state& board, move_list& list)
{
	int from = board.pawns[board.current_player];
	int opponent = board.pawns[1 - board.current_player];

	for (int direction = 0; direction < DIRECTION_COUNT; ++direction)
	{
		if (!can_step(board, from, direction))
			continue;

		int next = STEPS.neighbor[direction][from];

		// simple step
		if (next != opponent)
		{
			list.add(next);
			continue;
		}

		// straight jump
		if (can_step(board, opponent, direction))
		{
			list.add(STEPS.neighbor[direction][opponent]);
			continue;
		}

		// straight jump blocked => diagonal jumps
		int sides[2] = { turn_left(direction), turn_right(direction) };

		for (int side : sides)
			if (can_step(board, opponent, side))
				list.add(STEPS.neighbor[side][opponent]);
	}
}

uint64_t move_rules::free_horizontal_slots(const board_state& board)
{
	uint64_t walls = board.horizontal_walls;

	// same slot, left and right neighbors, crossing vertical wall
	uint64_t taken = walls | ((walls << 1) & ~FIRST_COLUMN) | ((walls >> 1) & ~LAST_COLUMN) | board.vertical_walls;

	return ~taken;
}

uint64_t move_rules::free_vertical_slots(const board_state& board)
{
	uint64_t walls = board.vertical_walls;

	// same slot, upper and lower neighbors, crossing horizontal wall
	uint64_t taken = walls | (walls << WALL_GRID_SIZE) | (walls >> WALL_GRID_SIZE) | board.horizontal_walls;

	return ~taken;
}
