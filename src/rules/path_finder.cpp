#include "rules/path_finder.h"

#include "rules/move_rules.h"
#include "rules/step_tables.h"

using cell_queue = std::array<uint8_t, CELL_COUNT>;

// helpers

static void visit_neighbors(const board_state& board, int cell, distance_map& distances, cell_queue& queue, int& tail)
{
	for (int direction = 0; direction < DIRECTION_COUNT; ++direction)
	{
		if (!move_rules::can_step(board, cell, direction))
			continue;

		int next = STEPS.neighbor[direction][cell];

		if (distances[next] != UNREACHABLE)
			continue;

		distances[next] = static_cast<uint8_t>(distances[cell] + 1);
		queue[tail++] = static_cast<uint8_t>(next);
	}
}

// path finder

int path_finder::goal_row(int player)
{
	return player == 0 ? BOARD_SIZE - 1 : 0;
}

int path_finder::start_cell(int player)
{
	return cell_index(BOARD_SIZE / 2, BOARD_SIZE - 1 - goal_row(player));
}

void path_finder::compute_distances(const board_state& board, int player, distance_map& distances)
{
	cell_queue queue{};
	int head = 0;
	int tail = 0;
	distances.fill(UNREACHABLE);

	// the whole goal row starts at distance 0
	for (int x = 0; x < BOARD_SIZE; ++x)
	{
		int cell = cell_index(x, goal_row(player));
		distances[cell] = 0;
		queue[tail++] = static_cast<uint8_t>(cell);
	}

	while (head < tail)
		visit_neighbors(board, queue[head++], distances, queue, tail);
}

int path_finder::distance_to_goal(const board_state& board, int player)
{
	cell_queue queue{};
	distance_map distances;
	int head = 0;
	int tail = 0;
	int start = board.pawns[player];
	distances.fill(UNREACHABLE);

	distances[start] = 0;
	queue[tail++] = static_cast<uint8_t>(start);

	while (head < tail)
	{
		int cell = queue[head++];

		if (cell_y(cell) == goal_row(player))
			return distances[cell];

		visit_neighbors(board, cell, distances, queue, tail);
	}

	return UNREACHABLE;
}

bool path_finder::has_path(const board_state& board, int player)
{
	return distance_to_goal(board, player) != UNREACHABLE;
}

void path_finder::collect_path_blockers(const board_state& board, int player, const distance_map& distances, uint64_t& horizontal, uint64_t& vertical)
{
	int cell = board.pawns[player];

	// follows decreasing distances down to the goal row
	while (distances[cell] != 0 && distances[cell] != UNREACHABLE)
	{
		for (int direction = 0; direction < DIRECTION_COUNT; ++direction)
		{
			if (!move_rules::can_step(board, cell, direction))
				continue;

			int next = STEPS.neighbor[direction][cell];

			if (distances[next] + 1 != distances[cell])
				continue;

			uint64_t& blockers = is_blocked_by_horizontal_walls(direction) ? horizontal : vertical;
			blockers |= STEPS.blockers[direction][cell];
			cell = next;
			break;
		}
	}
}
