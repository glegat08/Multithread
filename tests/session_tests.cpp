#undef NDEBUG

#include <cassert>
#include <iostream>
#include <sstream>
#include <string>

#include "ai/greedy_player.h"
#include "app/referee_session.h"

// helpers

static std::string run_session(const std::string& input_text)
{
	greedy_player ai_player;
	referee_session session(ai_player);
	std::istringstream input(input_text);
	std::ostringstream output;
	session.run(input, output);
	return output.str();
}

// protocol

static void test_first_player_moves_after_start()
{
	assert(run_session("init 4 1000\nstart 0\n") == "P 4 1\n");
}

static void test_second_player_waits()
{
	assert(run_session("init 4 1000\nstart 1\n").empty());
}

static void test_move_with_keyword()
{
	assert(run_session("init 4 1000\nstart 1\nmove P 4 1\n") == "P 4 7\n");
}

static void test_move_without_keyword()
{
	assert(run_session("init 4 1000\nstart 1\nP 4 1\n") == "P 4 7\n");
}

static void test_windows_line_endings()
{
	assert(run_session("init 4 1000\r\nstart 1\r\nH 2 3\r\n") == "P 4 7\n");
}

static void test_invalid_lines_are_ignored()
{
	assert(run_session("init 4 1000\nstart 1\nhello\nmove X 1 1\nmove H 9 9\n\n").empty());
}

int main()
{
	test_first_player_moves_after_start();
	test_second_player_waits();
	test_move_with_keyword();
	test_move_without_keyword();
	test_windows_line_endings();
	test_invalid_lines_are_ignored();

	std::cout << "all session tests passed\n";
	return 0;
}
