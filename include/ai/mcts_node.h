#pragma once

#include <atomic>
#include <cstdint>
#include <mutex>
#include <vector>

#include "rules/move_codec.h"

namespace mcts
{
	constexpr int NO_PLAYER_ID = -1;
	constexpr int RESULT_SCALE = 1024;

	struct node;

	struct edge
	{
		move_id move;
		node* target;
	};

	struct node
	{
		explicit node(int player)
			: player_just_moved(player)
		{
		}

		const int player_just_moved;
		bool terminal = false;
		bool moves_ready = false;

		std::atomic<int32_t> visits{ 0 };
		std::atomic<int64_t> wins{ 0 };

		std::mutex mutex;
		move_list untried;
		std::vector<edge> children;
	};
}
