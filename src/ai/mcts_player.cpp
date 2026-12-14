#include "ai/mcts_player.h"

#include "rules/bits.h"
#include "rules/move_rules.h"
#include "rules/path_finder.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cstdlib>
#include <cmath>
#include <condition_variable>
#include <functional>
#include <iostream>
#include <limits>
#include <memory>
#include <mutex>
#include <random>
#include <thread>
#include <unordered_map>
#include <vector>

class mcts_worker_pool
{
public:
	explicit mcts_worker_pool(int thread_count)
		: m_thread_count(thread_count)
	{
		for (int i = 0; i < thread_count - 1; ++i)
			m_threads.emplace_back([this, i] { worker_main(i); });
	}

	~mcts_worker_pool()
	{
		{
			std::scoped_lock lock(m_mutex);
			m_shutdown = true;
		}
		m_work_cv.notify_all();

		for (std::thread& thread : m_threads)
			thread.join();
	}

	mcts_worker_pool(const mcts_worker_pool&) = delete;
	mcts_worker_pool& operator=(const mcts_worker_pool&) = delete;

	int thread_count() const
	{
		return m_thread_count;
	}

	void run(const std::function<void(int)>& job, std::atomic<bool>& stop)
	{
		const int caller_index = static_cast<int>(m_threads.size());
		{
			std::scoped_lock lock(m_mutex);
			m_job = &job;
			m_running = caller_index;
			++m_generation;
		}
		m_work_cv.notify_all();

		job(caller_index);
		stop.store(true, std::memory_order_relaxed);

		std::unique_lock lock(m_mutex);
		m_done_cv.wait(lock, [this] { return m_running == 0; });
		m_job = nullptr;
	}

private:
	void worker_main(int index)
	{
		uint64_t seen_generation = 0;
		while (true)
		{
			const std::function<void(int)>* job = nullptr;
			{
				std::unique_lock lock(m_mutex);
				m_work_cv.wait(lock, [&] { return m_shutdown || m_generation != seen_generation; });
				if (m_shutdown)
					return;
				seen_generation = m_generation;
				job = m_job;
			}

			(*job)(index);

			{
				std::scoped_lock lock(m_mutex);
				--m_running;
				m_done_cv.notify_all();
			}
		}
	}

	int m_thread_count;
	std::mutex m_mutex;
	std::condition_variable m_work_cv;
	std::condition_variable m_done_cv;
	const std::function<void(int)>* m_job = nullptr;
	uint64_t m_generation = 0;
	int m_running = 0;
	bool m_shutdown = false;
	std::vector<std::thread> m_threads;
};

namespace
{
	using clock_type = std::chrono::steady_clock;

	constexpr int NO_PLAYER_ID = -1;

	uint32_t random_below(std::mt19937& rng, uint32_t n)
	{
		return static_cast<uint32_t>((static_cast<uint64_t>(rng()) * n) >> 32);
	}

	struct coordinate_tables
	{
		coordinate_tables()
		{
			x.fill(-1);
			y.fill(-1);
			fill('P', 9);
			fill('H', 8);
			fill('V', 8);
		}

		void fill(char type, int size)
		{
			for (int cy = 0; cy < size; ++cy)
			{
				for (int cx = 0; cx < size; ++cx)
				{
					move_id move = 0;
					if (move_codec::try_parse(type, cx, cy, move))
					{
						x[move] = static_cast<int8_t>(cx);
						y[move] = static_cast<int8_t>(cy);
					}
				}
			}
		}

		std::array<int8_t, MOVE_ID_COUNT> x{};
		std::array<int8_t, MOVE_ID_COUNT> y{};
	};

	const coordinate_tables& tables()
	{
		static const coordinate_tables instance;
		return instance;
	}

	void filter_walls(const game_state& state, move_list& moves)
	{
		constexpr int radius = mcts_config::wall_radius;

		if constexpr (radius >= 9)
			return;

		const coordinate_tables& coordinates = tables();
		const int opponent = 1 - state.get_current_player();
		const int pawn_cell = state.get_board().pawns[opponent];
		const int pawn_x = coordinates.x[pawn_cell];
		const int pawn_y = coordinates.y[pawn_cell];

		int kept = 0;
		for (int i = 0; i < moves.count; ++i)
		{
			const move_id move = moves.moves[i];
			bool keep = move_codec::is_pawn(move);
			if (!keep)
			{
				const int dx = std::abs(2 * coordinates.x[move] + 1 - 2 * pawn_x);
				const int dy = std::abs(2 * coordinates.y[move] + 1 - 2 * pawn_y);
				keep = dx <= 2 * radius && dy <= 2 * radius;
			}
			if (keep)
				moves.moves[kept++] = move;
		}
		moves.count = kept;
	}

	void filter_useful_walls(const game_state& state, move_list& moves, bool check_gain)
	{
		if constexpr (!mcts_config::useful_walls_only)
			return;

		const board_state& board = state.get_board();
		const int player = state.get_current_player();
		const int opponent = 1 - player;

		uint64_t on_path_horizontal = 0;
		uint64_t on_path_vertical = 0;
		distance_map distances;
		path_finder::compute_distances(board, opponent, distances);
		path_finder::collect_path_blockers(board, opponent, distances, on_path_horizontal, on_path_vertical);

		int opponent_before = 0;
		int own_before = 0;
		if (check_gain)
		{
			opponent_before = path_finder::distance_to_goal(board, opponent);
			own_before = path_finder::distance_to_goal(board, player);
		}

		int kept = 0;
		for (int i = 0; i < moves.count; ++i)
		{
			const move_id move = moves.moves[i];
			bool keep = move_codec::is_pawn(move);

			if (!keep)
			{
				const uint64_t mask = move_codec::is_horizontal(move) ? on_path_horizontal : on_path_vertical;
				keep = (mask & slot_bit(move_codec::slot_of(move))) != 0;
			}

			if (keep && check_gain && !move_codec::is_pawn(move))
			{
				if constexpr (mcts_config::wall_min_net_gain > 0)
				{
					game_state next = state;
					next.play(move);
					const int opponent_gain = next.distance_to_goal(opponent) - opponent_before;
					const int own_loss = next.distance_to_goal(player) - own_before;
					keep = opponent_gain > 0 && opponent_gain - own_loss >= mcts_config::wall_min_net_gain;
				}
			}

			if (keep)
				moves.moves[kept++] = move;
		}
		moves.count = kept;
	}

	void filter_pawn_moves(const game_state& state, move_list& moves)
	{
		const int player = state.get_current_player();
		std::array<int, MAX_LEGAL_MOVES> distances{};
		int best = std::numeric_limits<int>::max();

		for (int i = 0; i < moves.count; ++i)
		{
			if (!move_codec::is_pawn(moves.moves[i]))
				continue;

			game_state next = state;
			next.play(moves.moves[i]);
			distances[i] = next.distance_to_goal(player);
			best = std::min(best, distances[i]);
		}

		int kept = 0;
		for (int i = 0; i < moves.count; ++i)
		{
			if (!move_codec::is_pawn(moves.moves[i]) || distances[i] == best)
				moves.moves[kept++] = moves.moves[i];
		}
		moves.count = kept;
	}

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
		{}

		const int player_just_moved;
		bool terminal = false;

		std::atomic<int32_t> visits{ 0 };
		std::atomic<int32_t> wins{ 0 };

		std::mutex mutex;
		move_list untried;
		std::vector<edge> children;
	};

	class transposition_table
	{
	public:
		node* find(uint64_t hash)
		{
			shard& target = shard_of(hash);
			std::scoped_lock lock(target.mutex);
			const auto it = target.nodes.find(hash);
			return it == target.nodes.end() ? nullptr : it->second;
		}

		node* insert(uint64_t hash, std::unique_ptr<node> candidate)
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

		node* adopt(uint64_t hash, std::unique_ptr<node> unshared)
		{
			shard& target = shard_of(hash);
			std::scoped_lock lock(target.mutex);
			node* raw = unshared.get();
			target.owned.push_back(std::move(unshared));
			m_size.fetch_add(1, std::memory_order_relaxed);
			return raw;
		}

		uint64_t size() const
		{
			return m_size.load(std::memory_order_relaxed);
		}

	private:
		static constexpr size_t SHARD_COUNT = 64;

		struct alignas(64) shard
		{
			std::mutex mutex;
			std::unordered_map<uint64_t, node*> nodes;
			std::vector<std::unique_ptr<node>> owned;
		};

		shard& shard_of(uint64_t hash)
		{
			return m_shards[(hash >> 32) % SHARD_COUNT];
		}

		std::array<shard, SHARD_COUNT> m_shards;
		std::atomic<uint64_t> m_size{ 0 };
	};

	bool contains(const std::vector<node*>& path, const node* target)
	{
		return std::find(path.begin(), path.end(), target) != path.end();
	}

	class mcts_search
	{
	public:
		mcts_search(const game_state& root_state)
			: m_root_state(root_state)
			, m_root(nullptr)
			, m_iterations(0)
			, m_hits(0)
			, m_virtual_loss(mcts_config::virtual_loss)
		{
			const uint64_t hash = root_state.get_hash();
			if constexpr (mcts_config::use_transposition_table)
				m_root = m_table.insert(hash, build_node(root_state, NO_PLAYER_ID));
			else
				m_root = m_table.adopt(hash, build_node(root_state, NO_PLAYER_ID));
		}

		move_id run(int budget_milliseconds, uint64_t seed, mcts_worker_pool* pool, int thread_count)
		{
			const auto start = clock_type::now();
			const int usable = std::max(1, budget_milliseconds - mcts_config::time_margin_milliseconds);
			const auto deadline = start + std::chrono::milliseconds(usable);

			m_virtual_loss = mcts_config::virtual_loss || thread_count > 1;

			std::atomic<bool> stop{ false };
			const std::function<void(int)> job = [&](int index)
				{
					std::mt19937 rng(static_cast<std::mt19937::result_type>(seed + static_cast<uint64_t>(index)));
					const uint64_t done = run_worker(rng, deadline, stop);
					m_iterations.fetch_add(done, std::memory_order_relaxed);
				};

			if (pool != nullptr && thread_count > 1)
				pool->run(job, stop);
			else
				job(0);

			const move_id best = best_move();

			if constexpr (mcts_config::log_stats)
				print_stats(start, thread_count);

			return best;
		}

	private:
		uint64_t run_worker(std::mt19937& rng, clock_type::time_point deadline, const std::atomic<bool>& stop)
		{
			uint64_t iterations = 0;
			do
			{
				run_iteration(rng);
				++iterations;
			} while (!stop.load(std::memory_order_relaxed) && clock_type::now() < deadline);
			return iterations;
		}

		void run_iteration(std::mt19937& rng)
		{
			game_state state = m_root_state;

			std::vector<node*> path;
			path.reserve(64);
			descend(state, rng, path);

			const int result_for_player0 = playout(state, rng);

			backpropagate(path, result_for_player0);
		}

		void descend(game_state& state, std::mt19937& rng, std::vector<node*>& path)
		{
			node* current = m_root;
			apply_virtual_loss(*current);
			path.push_back(current);

			while (true)
			{
				node* next = nullptr;
				bool expanded = false;
				bool cycle = false;
				{
					std::scoped_lock lock(current->mutex);

					if (current->terminal || state.is_terminal())
						return;

					if (current->untried.count > 0)
					{
						next = expand(*current, state, rng, path);
						expanded = true;
					}
					else
					{
						const edge* chosen = select_child(*current);
						state.play(chosen->move);
						next = chosen->target;
						cycle = contains(path, next);
					}

					if (!cycle)
						apply_virtual_loss(*next);
				}

				if (cycle)
					return;

				path.push_back(next);
				if (expanded)
					return;
				current = next;
			}
		}

		std::unique_ptr<node> build_node(const game_state& state, int mover) const
		{
			auto created = std::make_unique<node>(mover);
			created->terminal = state.is_terminal();
			if (!created->terminal)
			{
				state.generate_legal_moves(created->untried);
				filter_walls(state, created->untried);
				filter_useful_walls(state, created->untried, true);
				if constexpr (mcts_config::forward_pawn_moves_only)
					filter_pawn_moves(state, created->untried);
			}
			return created;
		}

		node* expand(node& parent, game_state& state, std::mt19937& rng, const std::vector<node*>& path)
		{
			const uint32_t index = random_below(rng, static_cast<uint32_t>(parent.untried.count));
			const move_id move = parent.untried.moves[index];
			parent.untried.moves[index] = parent.untried.moves[parent.untried.count - 1];
			--parent.untried.count;

			const int mover = state.get_current_player();
			state.play(move);
			const uint64_t hash = state.get_hash();

			node* child = nullptr;
			if constexpr (mcts_config::use_transposition_table)
			{
				child = m_table.find(hash);
				if (child == nullptr)
					child = m_table.insert(hash, build_node(state, mover));
				else
					m_hits.fetch_add(1, std::memory_order_relaxed);

				if (child->player_just_moved != mover || contains(path, child))
					child = m_table.adopt(hash, build_node(state, mover));
			}
			else
			{
				child = m_table.adopt(hash, build_node(state, mover));
			}

			parent.children.push_back(edge{ move, child });
			return child;
		}

		const edge* select_child(node& parent) const
		{
			const int parent_visits = std::max(1, parent.visits.load(std::memory_order_relaxed));
			const double log_parent = std::log(static_cast<double>(parent_visits));

			const edge* best = nullptr;
			double best_score = -std::numeric_limits<double>::infinity();
			for (const edge& candidate : parent.children)
			{
				const int visits = candidate.target->visits.load(std::memory_order_relaxed);
				if (visits <= 0)
					return &candidate;

				const int wins = candidate.target->wins.load(std::memory_order_relaxed);
				const double score = static_cast<double>(wins) / visits
					+ mcts_config::exploration * std::sqrt(log_parent / visits);
				if (score > best_score)
				{
					best_score = score;
					best = &candidate;
				}
			}
			return best;
		}

		int playout(game_state& state, std::mt19937& rng) const
		{
			for (int depth = 0; depth < mcts_config::max_playout_depth && !state.is_terminal(); ++depth)
				state.play(pick_playout_move(state, rng));

			if (state.is_terminal())
			{
				const float result = state.result_for(0);
				if (result > 0.5f)
					return 1;
				if (result < 0.5f)
					return -1;
				return 0;
			}

			const int distance_player0 = state.distance_to_goal(0);
			const int distance_player1 = state.distance_to_goal(1);
			if (distance_player1 > distance_player0)
				return 1;
			if (distance_player1 < distance_player0)
				return -1;
			return 0;
		}

		move_id pick_playout_move(const game_state& state, std::mt19937& rng) const
		{
			const int player = state.get_current_player();
			const bool can_place_wall = state.get_board().walls_left[player] > 0;

			if (can_place_wall && random_below(rng, 100) >= static_cast<uint32_t>(mcts_config::pawn_probability_percent))
			{
				move_list moves;
				state.generate_legal_moves(moves);
				filter_walls(state, moves);
				filter_useful_walls(state, moves, false);

				std::array<move_id, MAX_LEGAL_MOVES> walls{};
				int wall_count = 0;
				for (int i = 0; i < moves.count; ++i)
				{
					if (!move_codec::is_pawn(moves.moves[i]))
						walls[wall_count++] = moves.moves[i];
				}

				if (wall_count > 0)
					return walls[random_below(rng, static_cast<uint32_t>(wall_count))];
			}

			return pick_pawn_move(state, rng);
		}

		move_id pick_pawn_move(const game_state& state, std::mt19937& rng) const
		{
			move_list pawn_moves;
			move_rules::add_pawn_moves(state.get_board(), pawn_moves);

			if (pawn_moves.count == 0)
			{
				state.generate_legal_moves(pawn_moves);
				return pawn_moves.moves[0];
			}

			if constexpr (!mcts_config::greedy_pawn_moves)
				return pawn_moves.moves[random_below(rng, static_cast<uint32_t>(pawn_moves.count))];

			const int player = state.get_current_player();
			move_id best = pawn_moves.moves[0];
			int best_distance = std::numeric_limits<int>::max();
			int ties = 0;
			for (int i = 0; i < pawn_moves.count; ++i)
			{
				game_state next = state;
				next.play(pawn_moves.moves[i]);
				const int distance = next.distance_to_goal(player);
				if (distance < best_distance)
				{
					best_distance = distance;
					best = pawn_moves.moves[i];
					ties = 1;
				}
				else if (distance == best_distance && random_below(rng, static_cast<uint32_t>(++ties)) == 0)
				{
					best = pawn_moves.moves[i];
				}
			}
			return best;
		}

		void backpropagate(const std::vector<node*>& path, int result_for_player0)
		{
			for (node* current : path)
			{
				const bool has_mover = current->player_just_moved != NO_PLAYER_ID;
				int result = 0;
				if (has_mover)
					result = current->player_just_moved == 0 ? result_for_player0 : -result_for_player0;

				if (m_virtual_loss)
				{
					if (has_mover)
						current->wins.fetch_add(1 + result, std::memory_order_relaxed);
				}
				else
				{
					current->visits.fetch_add(1, std::memory_order_relaxed);
					if (has_mover)
						current->wins.fetch_add(result, std::memory_order_relaxed);
				}
			}
		}

		void apply_virtual_loss(node& target) const
		{
			if (!m_virtual_loss)
				return;
			target.visits.fetch_add(1, std::memory_order_relaxed);
			if (target.player_just_moved != NO_PLAYER_ID)
				target.wins.fetch_sub(1, std::memory_order_relaxed);
		}

		const edge* best_child() const
		{
			const edge* best = nullptr;
			int best_visits = -1;
			for (const edge& candidate : m_root->children)
			{
				const int visits = candidate.target->visits.load();
				if (visits > best_visits)
				{
					best_visits = visits;
					best = &candidate;
				}
			}
			return best;
		}

		move_id best_move() const
		{
			if (const edge* best = best_child())
				return best->move;

			move_list moves;
			m_root_state.generate_legal_moves(moves);
			return moves.moves[0];
		}

		void print_stats(clock_type::time_point start, int thread_count) const
		{
			const double elapsed = std::chrono::duration<double, std::milli>(clock_type::now() - start).count();
			const edge* best = best_child();
			const int best_visits = best ? best->target->visits.load() : 0;
			const double win_rate = (best && best_visits > 0) ? static_cast<double>(best->target->wins.load()) / best_visits : 0.0;

			const uint64_t iterations = m_iterations.load();

			int wall_children = 0;
			for (const edge& candidate : m_root->children)
			{
				if (!move_codec::is_pawn(candidate.move))
					++wall_children;
			}

			std::cerr << "mcts: " << thread_count << " threads, " << iterations << " iterations ("
				<< static_cast<uint64_t>(iterations / std::max(1.0, elapsed) * 1000.0) << "/s), best "
				<< (best ? move_codec::to_text(best->move) : std::string("none"))
				<< " visits=" << best_visits << " w/n=" << win_rate
				<< " root " << m_root->children.size() << " children (" << wall_children << " walls)"
				<< " in " << elapsed << " ms, tt " << m_table.size() << " nodes "
				<< m_hits.load() << " hits" << std::endl;
		}

		game_state m_root_state;
		transposition_table m_table;
		node* m_root;
		std::atomic<uint64_t> m_iterations;
		std::atomic<uint64_t> m_hits;
		bool m_virtual_loss;
	};
}

mcts_player::mcts_player()
	: m_seed(0)
	, m_search_count(0)
	, m_pool()
{
	std::random_device device;
	m_seed = (static_cast<uint64_t>(device()) << 32)
		^ static_cast<uint64_t>(clock_type::now().time_since_epoch().count());
}

mcts_player::~mcts_player() = default;

move_id mcts_player::choose_move(const game_state& state, const search_limits& limits)
{
	const int thread_count = std::max(1, limits.core_count);

	if (thread_count == 1)
		m_pool.reset();
	else if (!m_pool || m_pool->thread_count() != thread_count)
		m_pool = std::make_unique<mcts_worker_pool>(thread_count);

	mcts_search search(state);
	return search.run(limits.budget_milliseconds, m_seed + (m_search_count++ << 8), m_pool.get(), thread_count);
}