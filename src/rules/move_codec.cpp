#include "rules/move_codec.h"

void move_list::add(int move)
{
	moves[count++] = static_cast<move_id>(move);
}

move_id move_codec::pawn(int cell)
{
	return static_cast<move_id>(cell);
}

move_id move_codec::horizontal(int slot)
{
	return static_cast<move_id>(FIRST_HORIZONTAL_MOVE + slot);
}

move_id move_codec::vertical(int slot)
{
	return static_cast<move_id>(FIRST_VERTICAL_MOVE + slot);
}

bool move_codec::is_pawn(move_id move)
{
	return move < FIRST_HORIZONTAL_MOVE;
}

bool move_codec::is_horizontal(move_id move)
{
	return move >= FIRST_HORIZONTAL_MOVE && move < FIRST_VERTICAL_MOVE;
}

int move_codec::slot_of(move_id move)
{
	if (is_horizontal(move))
		return move - FIRST_HORIZONTAL_MOVE;

	return move - FIRST_VERTICAL_MOVE;
}

std::string move_codec::to_text(move_id move)
{
	if (is_pawn(move))
		return "P " + std::to_string(cell_x(move)) + " " + std::to_string(cell_y(move));

	int slot = slot_of(move);
	std::string type = is_horizontal(move) ? "H" : "V";
	
	return type + " " + std::to_string(slot_x(slot)) + " " + std::to_string(slot_y(slot));
}

bool move_codec::try_parse(char type, int x, int y, move_id& move)
{
	if (type == 'P')
	{
		if (x < 0 || x >= BOARD_SIZE || y < 0 || y >= BOARD_SIZE)
			return false;

		move = pawn(cell_index(x, y));
		return true;
	}

	if (x < 0 || x >= WALL_GRID_SIZE || y < 0 || y >= WALL_GRID_SIZE)
		return false;

	if (type == 'H')
	{
		move = horizontal(slot_index(x, y));
		return true;
	}

	if (type == 'V')
	{
		move = vertical(slot_index(x, y));
		return true;
	}

	return false;
}
