#pragma once

#include <array>
#include <atomic>
#include <cstdint>
#include <memory>
#include <mutex>
#include <unordered_map>
#include <vector>

#include "ai/mcts_node.h"

namespace mcts
{
	class transposition_table
	{
	public:
		node* find(uint64_t hash);
		node* insert(uint64_t hash, std::unique_ptr<node> candidate);
		node* adopt(uint64_t hash, std::unique_ptr<node> unshared);
		uint64_t size() const;

	private:
		static constexpr size_t SHARD_COUNT = 64;

		struct alignas(64) shard
		{
			std::mutex mutex;
			std::unordered_map<uint64_t, node*> nodes;
			std::vector<std::unique_ptr<node>> owned;
		};

		shard& shard_of(uint64_t hash);

		std::array<shard, SHARD_COUNT> m_shards;
		std::atomic<uint64_t> m_size{ 0 };
	};
}
