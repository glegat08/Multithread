#include "rules/zobrist_table.h"

static constexpr uint64_t ZOBRIST_SEED = 0x51C0D0A5EEDull;

// splitmix64 generator
static uint64_t next_random(uint64_t& state)
{
	state += 0x9E3779B97F4A7C15ull;
	uint64_t value = state;
	value = (value ^ (value >> 30)) * 0xBF58476D1CE4E5B9ull;
	value = (value ^ (value >> 27)) * 0x94D049BB133111EBull;
	return value ^ (value >> 31);
}

static zobrist_table build_zobrist_table()
{
	zobrist_table table;
	uint64_t state = ZOBRIST_SEED;

	for (int player = 0; player < PLAYER_COUNT; ++player)
	{
		for (int cell = 0; cell < CELL_COUNT; ++cell)
			table.pawn[player][cell] = next_random(state);

		for (int count = 0; count <= WALLS_PER_PLAYER; ++count)
			table.walls_left[player][count] = next_random(state);
	}

	for (int slot = 0; slot < WALL_SLOT_COUNT; ++slot)
	{
		table.horizontal[slot] = next_random(state);
		table.vertical[slot] = next_random(state);
	}

	table.side_to_move = next_random(state);
	return table;
}

const zobrist_table ZOBRIST = build_zobrist_table();