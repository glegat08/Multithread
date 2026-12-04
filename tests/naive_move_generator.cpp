#include "naive_move_generator.h"

#include "rules/move_rules.h"
#include "rules/path_finder.h"

void naive_move_generator::generate(const board_state& board, move_list& list)
{
	list.count = 0;
	move_rules::add_pawn_moves(board, list);

	if (board.walls_left[board.current_player] == 0)
		return;

	for (int orientation = 0; orientation < 2; ++orientation)
	{
		bool horizontal = orientation == 0;

		for (int y = 0; y < WALL_GRID_SIZE; ++y)
		{
			for (int x = 0; x < WALL_GRID_SIZE; ++x)
			{
				if (overlaps_existing_wall(board, horizontal, x, y))
					continue;

				int slot = slot_index(x, y);
				board_state candidate = board;
				uint64_t& walls = horizontal ? candidate.horizontal_walls : candidate.vertical_walls;
				walls |= slot_bit(slot);

				if (path_finder::has_path(candidate, 0) && path_finder::has_path(candidate, 1))
					list.add(horizontal ? move_codec::horizontal(slot) : move_codec::vertical(slot));
			}
		}
	}
}

bool naive_move_generator::has_wall(uint64_t walls, int x, int y)
{
	if (x < 0 || x >= WALL_GRID_SIZE || y < 0 || y >= WALL_GRID_SIZE)
		return false;

	return (walls & slot_bit(slot_index(x, y))) != 0;
}

bool naive_move_generator::overlaps_existing_wall(const board_state& board, bool horizontal, int x, int y)
{
	// same slot or crossing wall
	if (has_wall(board.horizontal_walls, x, y) || has_wall(board.vertical_walls, x, y))
		return true;

	if (horizontal)
		return has_wall(board.horizontal_walls, x - 1, y) || has_wall(board.horizontal_walls, x + 1, y);

	return has_wall(board.vertical_walls, x, y - 1) || has_wall(board.vertical_walls, x, y + 1);
}
