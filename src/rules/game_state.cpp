#include "rules/game_state.h"

#include "rules/bits.h"
#include "rules/move_rules.h"
#include "rules/path_finder.h"
#include "rules/zobrist_table.h"

// helpers

static bool keeps_all_paths(const board_state& candidate)
{
	return path_finder::has_path(candidate, 0) && path_finder::has_path(candidate, 1);
}

// game state

game_state::game_state()
	: m_board()
{
	for (int player = 0; player < PLAYER_COUNT; ++player)
	{
		m_board.pawns[player] = static_cast<uint8_t>(path_finder::start_cell(player));
		m_board.walls_left[player] = WALLS_PER_PLAYER;
	}

	m_board.hash = compute_hash(m_board);
}

void game_state::generate_legal_moves(move_list& list) const
{
	list.count = 0;
	move_rules::add_pawn_moves(m_board, list);

	if (m_board.walls_left[m_board.current_player] > 0)
		add_wall_moves(list);
}

bool game_state::is_legal(move_id move) const
{
	move_list list;
	generate_legal_moves(list);

	for (int index = 0; index < list.count; ++index)
		if (list.moves[index] == move)
			return true;

	return false;
}

void game_state::play(move_id move)
{
	int player = m_board.current_player;

	if (move_codec::is_pawn(move))
	{
		m_board.hash ^= ZOBRIST.pawn[player][m_board.pawns[player]];
		m_board.pawns[player] = move;
		m_board.hash ^= ZOBRIST.pawn[player][move];
	}
	else
	{
		int slot = move_codec::slot_of(move);

		if (move_codec::is_horizontal(move))
		{
			m_board.horizontal_walls |= slot_bit(slot);
			m_board.hash ^= ZOBRIST.horizontal[slot];
		}
		else
		{
			m_board.vertical_walls |= slot_bit(slot);
			m_board.hash ^= ZOBRIST.vertical[slot];
		}

		m_board.hash ^= ZOBRIST.walls_left[player][m_board.walls_left[player]];
		--m_board.walls_left[player];
		m_board.hash ^= ZOBRIST.walls_left[player][m_board.walls_left[player]];
	}

	m_board.current_player = static_cast<uint8_t>(1 - player);
	m_board.hash ^= ZOBRIST.side_to_move;
	++m_board.move_count;
}

bool game_state::is_terminal() const
{
	return get_winner() != NO_WINNER || m_board.move_count >= MAX_MOVE_COUNT;
}

bool game_state::is_draw() const
{
	return get_winner() == NO_WINNER && m_board.move_count >= MAX_MOVE_COUNT;
}

int game_state::get_winner() const
{
	for (int player = 0; player < PLAYER_COUNT; ++player)
		if (cell_y(m_board.pawns[player]) == path_finder::goal_row(player))
			return player;

	return NO_WINNER;
}

float game_state::result_for(int player) const
{
	if (is_draw())
		return 0.5f;

	return get_winner() == player ? 1.0f : 0.0f;
}

int game_state::get_current_player() const
{
	return m_board.current_player;
}

int game_state::distance_to_goal(int player) const
{
	return path_finder::distance_to_goal(m_board, player);
}

uint64_t game_state::get_hash() const
{
	return m_board.hash;
}

const board_state& game_state::get_board() const
{
	return m_board;
}

uint64_t game_state::compute_hash(const board_state& board)
{
	uint64_t hash = 0;

	for (int player = 0; player < PLAYER_COUNT; ++player)
	{
		hash ^= ZOBRIST.pawn[player][board.pawns[player]];
		hash ^= ZOBRIST.walls_left[player][board.walls_left[player]];
	}

	for (int slot = 0; slot < WALL_SLOT_COUNT; ++slot)
	{
		if (board.horizontal_walls & slot_bit(slot))
			hash ^= ZOBRIST.horizontal[slot];

		if (board.vertical_walls & slot_bit(slot))
			hash ^= ZOBRIST.vertical[slot];
	}

	if (board.current_player == 1)
		hash ^= ZOBRIST.side_to_move;

	return hash;
}

void game_state::add_wall_moves(move_list& list) const
{
	uint64_t dangerous_horizontal = 0;
	uint64_t dangerous_vertical = 0;
	distance_map distances;

	for (int player = 0; player < PLAYER_COUNT; ++player)
	{
		path_finder::compute_distances(m_board, player, distances);
		path_finder::collect_path_blockers(m_board, player, distances, dangerous_horizontal, dangerous_vertical);
	}

	// horizontal walls
	uint64_t free_slots = move_rules::free_horizontal_slots(m_board);

	while (free_slots != 0)
	{
		int slot = pop_lowest_bit(free_slots);
		board_state candidate = m_board;
		candidate.horizontal_walls |= slot_bit(slot);

		// outside both shortest paths => no search needed
		if ((dangerous_horizontal & slot_bit(slot)) == 0 || keeps_all_paths(candidate))
			list.add(move_codec::horizontal(slot));
	}

	// vertical walls
	free_slots = move_rules::free_vertical_slots(m_board);

	while (free_slots != 0)
	{
		int slot = pop_lowest_bit(free_slots);
		board_state candidate = m_board;
		candidate.vertical_walls |= slot_bit(slot);

		if ((dangerous_vertical & slot_bit(slot)) == 0 || keeps_all_paths(candidate))
			list.add(move_codec::vertical(slot));
	}
}
