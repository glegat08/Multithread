#include "ai/mcts_transposition_table.h"

namespace mcts
{
	node* transposition_table::find(uint64_t hash)
	{
		shard& target = shard_of(hash);
		std::scoped_lock lock(target.mutex);
		const auto it = target.nodes.find(hash);
		return it == target.nodes.end() ? nullptr : it->second;
	}

	node* transposition_table::insert(uint64_t hash, std::unique_ptr<node> candidate)
	{
		shard& target = shard_of(hash);
		std::scoped_lock lock(target.mutex);
		const auto result = target.nodes.try_emplace(hash, candidate.get());
		if (result.second)
		{
			target.owned.push_back(std::move(candidate));
			m_size.fetch_add(1, std::memory_order_relaxed);
		}
		return result.first->second;
	}

	node* transposition_table::adopt(uint64_t hash, std::unique_ptr<node> unshared)
	{
		shard& target = shard_of(hash);
		std::scoped_lock lock(target.mutex);
		node* raw = unshared.get();
		target.owned.push_back(std::move(unshared));
		m_size.fetch_add(1, std::memory_order_relaxed);
		return raw;
	}

	uint64_t transposition_table::size() const
	{
		return m_size.load(std::memory_order_relaxed);
	}

	transposition_table::shard& transposition_table::shard_of(uint64_t hash)
	{
		return m_shards[(hash >> 32) % SHARD_COUNT];
	}
}
