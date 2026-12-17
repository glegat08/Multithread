#pragma once

#include <memory>
#include <thread>

#include "ai/player.h"

namespace mcts
{
	class worker_pool;
}

class mcts_player : public player
{
public:
	mcts_player();
	~mcts_player() override;

	move_id choose_move(const game_state& state, const search_limits& limits) override;

private:
	std::unique_ptr<mcts::worker_pool> m_pool;
	std::thread m_cleanup_thread;
};