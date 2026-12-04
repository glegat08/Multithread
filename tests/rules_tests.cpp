#undef NDEBUG

#include <algorithm>
#include <cassert>
#include <chrono>
#include <cstdint>
#include <iostream>
#include <random>
#include <utility>
#include <vector>

#include "naive_move_generator.h"
#include "rules/game_state.h"
#include "rules/path_finder.h"

// helpers

static std::vector<move_id> sorted_moves(const move_list& list)
{
	std::vector<move_id> moves(list.moves.begin(), list.moves.begin() + list.count);
	std::sort(moves.begin(), moves.end());
	return moves;
}

static std::vector<move_id> pawn_moves_of(const game_state& state)
{
	move_list list;
	state.generate_legal_moves(list);
	std::vector<move_id> pawn_moves;

	for (int index = 0; index < list.count; ++index)
		if (move_codec::is_pawn(list.moves[index]))
			pawn_moves.push_back(list.moves[index]);

	std::sort(pawn_moves.begin(), pawn_moves.end());
	return pawn_moves;
}

static std::vector<move_id> cells(const std::vector<std::pair<int, int>>& coordinates)
{
	std::vector<move_id> moves;

	for (const std::pair<int, int>& coordinate : coordinates)
		moves.push_back(move_codec::pawn(cell_index(coordinate.first, coordinate.second)));

	std::sort(moves.begin(), moves.end());
	return moves;
}

static move_id pawn_to(int x, int y)
{
	return move_codec::pawn(cell_index(x, y));
}

static move_id horizontal_wall(int x, int y)
{
	return move_codec::horizontal(slot_index(x, y));
}

static move_id vertical_wall(int x, int y)
{
	return move_codec::vertical(slot_index(x, y));
}

// rules

static void test_initial_position()
{
	game_state state;
	move_list list;
	state.generate_legal_moves(list);

	assert(list.count == 3 + 2 * WALL_SLOT_COUNT);
	assert(state.get_current_player() == 0);
	assert(state.distance_to_goal(0) == 8);
	assert(state.distance_to_goal(1) == 8);
	assert(!state.is_terminal());
	assert(pawn_moves_of(state) == cells({ { 3, 0 }, { 5, 0 }, { 4, 1 } }));
}

static void test_wall_overlaps()
{
	game_state state;
	state.play(horizontal_wall(3, 3));
	state.play(pawn_to(4, 7));

	assert(!state.is_legal(horizontal_wall(3, 3)));
	assert(!state.is_legal(horizontal_wall(2, 3)));
	assert(!state.is_legal(horizontal_wall(4, 3)));
	assert(!state.is_legal(vertical_wall(3, 3)));
	assert(state.is_legal(horizontal_wall(1, 3)));
	assert(state.is_legal(horizontal_wall(5, 3)));
	assert(state.is_legal(horizontal_wall(3, 2)));
	assert(state.is_legal(vertical_wall(3, 2)));
	assert(state.is_legal(vertical_wall(3, 4)));
}

static void test_straight_jump()
{
	game_state state;
	state.play(pawn_to(4, 4));
	state.play(pawn_to(4, 5));

	assert(pawn_moves_of(state) == cells({ { 4, 3 }, { 3, 4 }, { 5, 4 }, { 4, 6 } }));
}

static void test_diagonal_jump()
{
	game_state state;
	state.play(pawn_to(4, 4));
	state.play(pawn_to(4, 5));
	state.play(horizontal_wall(4, 5));
	state.play(pawn_to(4, 5));

	assert(pawn_moves_of(state) == cells({ { 4, 3 }, { 3, 4 }, { 5, 4 }, { 3, 5 }, { 5, 5 } }));
}

static void test_jump_against_border()
{
	game_state state;
	state.play(pawn_to(1, 3));
	state.play(pawn_to(0, 3));

	assert(pawn_moves_of(state) == cells({ { 1, 2 }, { 1, 4 }, { 2, 3 }, { 0, 2 }, { 0, 4 } }));
}

static void test_wall_cannot_close_last_path()
{
	game_state state;
	state.play(horizontal_wall(1, 0));
	state.play(horizontal_wall(3, 0));
	state.play(horizontal_wall(5, 0));
	state.play(horizontal_wall(7, 0));

	assert(state.distance_to_goal(0) == 12);
	assert(!state.is_legal(vertical_wall(0, 0)));
	assert(state.is_legal(vertical_wall(0, 1)));
}

static void test_winner()
{
	game_state state;
	state.play(pawn_to(4, 8));

	assert(state.is_terminal());
	assert(state.get_winner() == 0);
	assert(state.result_for(0) == 1.0f);
	assert(state.result_for(1) == 0.0f);
}

static void test_draw_after_max_moves()
{
	game_state state;

	// pawns go back and forth
	for (int move = 0; move < MAX_MOVE_COUNT - 1; ++move)
	{
		int x = (move / 2) % 2 == 0 ? 3 : 4;
		state.play(pawn_to(x, move % 2 == 0 ? 4 : 6));
	}

	assert(!state.is_terminal());

	game_state draw = state;
	draw.play(pawn_to(4, 6));

	assert(draw.is_terminal());
	assert(draw.is_draw());
	assert(draw.get_winner() == game_state::NO_WINNER);
	assert(draw.result_for(0) == 0.5f);
	assert(draw.result_for(1) == 0.5f);

	// a win on the last move is still a win
	game_state win = state;
	win.play(pawn_to(4, 0));

	assert(win.is_terminal());
	assert(!win.is_draw());
	assert(win.get_winner() == 1);
	assert(win.result_for(1) == 1.0f);
	assert(win.result_for(0) == 0.0f);
}

static void test_hashes()
{
	game_state first;
	first.play(horizontal_wall(0, 0));
	first.play(pawn_to(4, 7));
	first.play(vertical_wall(5, 5));

	game_state second;
	second.play(vertical_wall(5, 5));
	second.play(pawn_to(4, 7));
	second.play(horizontal_wall(0, 0));

	assert(first.get_hash() == second.get_hash());
	assert(first.get_hash() == game_state::compute_hash(first.get_board()));

	// same walls, other owners and pawn
	game_state third;
	third.play(horizontal_wall(0, 0));
	third.play(vertical_wall(5, 5));
	third.play(pawn_to(4, 1));

	assert(third.get_hash() != first.get_hash());
}

static void test_codec()
{
	move_id move = 0;

	assert(move_codec::try_parse('P', 2, 5, move) && move == pawn_to(2, 5));
	assert(move_codec::try_parse('H', 0, 1, move) && move == horizontal_wall(0, 1));
	assert(move_codec::try_parse('V', 4, 3, move) && move == vertical_wall(4, 3));
	assert(!move_codec::try_parse('H', 8, 0, move));
	assert(!move_codec::try_parse('X', 0, 0, move));
	assert(move_codec::to_text(pawn_to(2, 5)) == "P 2 5");
	assert(move_codec::to_text(horizontal_wall(0, 1)) == "H 0 1");
	assert(move_codec::to_text(vertical_wall(4, 3)) == "V 4 3");
}

// naive comparison

static void test_random_games_against_naive()
{
	std::mt19937 generator(1234);
	int position_count = 0;

	for (int game = 0; game < 300; ++game)
	{
		game_state state;

		for (int ply = 0; ply < 200 && !state.is_terminal(); ++ply)
		{
			move_list fast_moves;
			move_list naive_moves;
			state.generate_legal_moves(fast_moves);
			naive_move_generator::generate(state.get_board(), naive_moves);

			assert(sorted_moves(fast_moves) == sorted_moves(naive_moves));
			assert(state.get_hash() == game_state::compute_hash(state.get_board()));
			assert(state.distance_to_goal(0) != UNREACHABLE);
			assert(state.distance_to_goal(1) != UNREACHABLE);

			std::uniform_int_distribution<int> distribution(0, fast_moves.count - 1);
			state.play(fast_moves.moves[distribution(generator)]);
			++position_count;
		}
	}

	std::cout << "random games: " << position_count << " positions identical\n";
}

// perft

static uint64_t perft_fast(const game_state& state, int depth)
{
	if (state.is_terminal())
		return 1;

	move_list list;
	state.generate_legal_moves(list);

	if (depth == 1)
		return static_cast<uint64_t>(list.count);

	uint64_t node_count = 0;

	for (int index = 0; index < list.count; ++index)
	{
		game_state child = state;
		child.play(list.moves[index]);
		node_count += perft_fast(child, depth - 1);
	}

	return node_count;
}

static uint64_t perft_naive(const game_state& state, int depth)
{
	if (state.is_terminal())
		return 1;

	move_list list;
	naive_move_generator::generate(state.get_board(), list);

	if (depth == 1)
		return static_cast<uint64_t>(list.count);

	uint64_t node_count = 0;

	for (int index = 0; index < list.count; ++index)
	{
		game_state child = state;
		child.play(list.moves[index]);
		node_count += perft_naive(child, depth - 1);
	}

	return node_count;
}

template <typename function_type>
static double measure_milliseconds(function_type function)
{
	std::chrono::steady_clock::time_point start = std::chrono::steady_clock::now();
	function();
	std::chrono::steady_clock::time_point end = std::chrono::steady_clock::now();
	return std::chrono::duration<double, std::milli>(end - start).count();
}

static void test_perft()
{
	game_state state;

	for (int depth = 1; depth <= 3; ++depth)
	{
		uint64_t fast_count = 0;
		uint64_t naive_count = 0;
		double fast_time = measure_milliseconds([&] { fast_count = perft_fast(state, depth); });
		double naive_time = measure_milliseconds([&] { naive_count = perft_naive(state, depth); });

		std::cout << "perft " << depth << ": " << fast_count << " (fast " << fast_time << " ms, naive " << naive_time << " ms)\n";
		assert(fast_count == naive_count);
	}
}

int main()
{
	test_initial_position();
	test_wall_overlaps();
	test_straight_jump();
	test_diagonal_jump();
	test_jump_against_border();
	test_wall_cannot_close_last_path();
	test_winner();
	test_draw_after_max_moves();
	test_hashes();
	test_codec();
	test_random_games_against_naive();
	test_perft();

	std::cout << "all tests passed\n";
	return 0;
}