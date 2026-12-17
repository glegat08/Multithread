#include "ai/mcts_player.h"

#include "ai/mcts_search.h"
#include "ai/mcts_worker_pool.h"

#include <algorithm>

mcts_player::mcts_player() = default;

mcts_player::~mcts_player()
{
	if (m_cleanup_thread.joinable())
		m_cleanup_thread.join();
}

move_id mcts_player::choose_move(const game_state& state, const search_limits& limits)
{
	const mcts::clock_type::time_point start = mcts::clock_type::now();

	if (m_cleanup_thread.joinable())
		m_cleanup_thread.join();

	const int thread_count = std::max(1, limits.core_count);

	if (thread_count == 1)
		m_pool.reset();
	else if (!m_pool || m_pool->thread_count() != thread_count)
		m_pool = std::make_unique<mcts::worker_pool>(thread_count);

	auto tree = std::make_shared<mcts::search_tree>(state);
	const move_id move = tree->run(start, limits.budget_milliseconds, m_pool.get(), thread_count);

	m_cleanup_thread = std::thread([retired = std::move(tree)]() mutable { retired.reset(); });
	return move;
}