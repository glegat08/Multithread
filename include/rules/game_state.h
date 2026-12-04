#pragma once

#include <cstdint>

#include "rules/board_state.h"
#include "rules/move_codec.h"

class game_state
{
public:
	static constexpr int NO_WINNER = -1;

	game_state();

	void generate_legal_moves(move_list& list) const;
	bool is_legal(move_id move) const; // search in the generated moves
	void play(move_id move); // no legality check

	bool is_terminal() const; // win or draw
	bool is_draw() const;
	int get_winner() const; // NO_WINNER while the game runs or on a draw
	float result_for(int player) const; // 1 win, 0.5 draw, 0 loss
	int get_current_player() const;
	int distance_to_goal(int player) const;
	uint64_t get_hash() const;
	const board_state& get_board() const;

	static uint64_t compute_hash(const board_state& board); // full hash, without the incremental one

private:
	void add_wall_moves(move_list& list) const;

	board_state m_board;
};