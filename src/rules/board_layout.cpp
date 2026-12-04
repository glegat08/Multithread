#include "rules/board_layout.h"

int cell_index(int x, int y)
{
	return y * BOARD_SIZE + x;
}

int cell_x(int cell)
{
	return cell % BOARD_SIZE;
}

int cell_y(int cell)
{
	return cell / BOARD_SIZE;
}

int slot_index(int x, int y)
{
	return y * WALL_GRID_SIZE + x;
}

int slot_x(int slot)
{
	return slot % WALL_GRID_SIZE;
}

int slot_y(int slot)
{
	return slot / WALL_GRID_SIZE;
}

uint64_t slot_bit(int slot)
{
	return uint64_t{ 1 } << slot;
}
