#pragma once

#include <array>
#include <cstdint>

#include "rules/board_state.h"

using distance_map = std::array<uint8_t, CELL_COUNT>;

constexpr uint8_t UNREACHABLE = 255;

class path_finder
{
public:
	static int goal_row(int player);
	static int start_cell(int player);

	static void compute_distances(const board_state& board, int player, distance_map& distances); // distance of every cell to the goal row
	static int distance_to_goal(const board_state& board, int player); // UNREACHABLE if no path
	static bool has_path(const board_state& board, int player);
	static void collect_path_blockers(const board_state& board, int player, const distance_map& distances,
		uint64_t& horizontal, uint64_t& vertical); // wall slots that cut one shortest path
};