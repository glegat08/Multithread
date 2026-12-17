#include "ai/mcts_heuristics.h"

#include "ai/mcts_config.h"
#include "ai/mcts_node.h"
#include "rules/bits.h"
#include "rules/move_rules.h"
#include "rules/path_finder.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>

namespace mcts
{
	namespace
	{
		struct coordinate_tables
		{
			coordinate_tables()
			{
				x.fill(-1);
				y.fill(-1);
				slot_h.fill(-1);
				slot_v.fill(-1);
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
							if (type == 'H')
								slot_h[cy * 8 + cx] = static_cast<int8_t>(move_codec::slot_of(move));
							else if (type == 'V')
								slot_v[cy * 8 + cx] = static_cast<int8_t>(move_codec::slot_of(move));
						}
					}
				}
			}

			std::array<int8_t, MOVE_ID_COUNT> x{};
			std::array<int8_t, MOVE_ID_COUNT> y{};
			std::array<int8_t, 64> slot_h{};
			std::array<int8_t, 64> slot_v{};
		};

		const coordinate_tables& tables()
		{
			static const coordinate_tables instance;
			return instance;
		}

		using priority_table = std::array<int, MOVE_ID_COUNT>;

		bool is_anchored(const board_state& board, move_id move)
		{
			const coordinate_tables& coordinates = tables();

			const auto has_horizontal = [&](int wall_x, int wall_y)
			{
				if (wall_x < 0 || wall_x > 7 || wall_y < 0 || wall_y > 7)
					return false;
				const int slot = coordinates.slot_h[wall_y * 8 + wall_x];
				return slot >= 0 && (board.horizontal_walls & slot_bit(slot)) != 0;
			};

			const auto has_vertical = [&](int wall_x, int wall_y)
			{
				if (wall_x < 0 || wall_x > 7 || wall_y < 0 || wall_y > 7)
					return false;
				const int slot = coordinates.slot_v[wall_y * 8 + wall_x];
				return slot >= 0 && (board.vertical_walls & slot_bit(slot)) != 0;
			};

			const int x = coordinates.x[move];
			const int y = coordinates.y[move];

			if (move_codec::is_horizontal(move))
			{
				const bool left = x == 0 || has_horizontal(x - 2, y)
					|| has_vertical(x - 1, y - 1) || has_vertical(x - 1, y) || has_vertical(x - 1, y + 1);
				const bool right = x == 7 || has_horizontal(x + 2, y)
					|| has_vertical(x + 1, y - 1) || has_vertical(x + 1, y) || has_vertical(x + 1, y + 1);
				return left || right;
			}

			const bool top = y == 0 || has_vertical(x, y - 2)
				|| has_horizontal(x - 1, y - 1) || has_horizontal(x, y - 1) || has_horizontal(x + 1, y - 1);
			const bool bottom = y == 7 || has_vertical(x, y + 2)
				|| has_horizontal(x - 1, y + 1) || has_horizontal(x, y + 1) || has_horizontal(x + 1, y + 1);
			return top || bottom;
		}

		void filter_walls(const game_state& state, move_list& moves, priority_table& priorities)
		{
			const board_state& board = state.get_board();
			const int player = state.get_current_player();
			const int opponent = 1 - player;

			uint64_t on_path_horizontal = 0;
			uint64_t on_path_vertical = 0;
			distance_map distances;
			path_finder::compute_distances(board, opponent, distances);
			path_finder::collect_path_blockers(board, opponent, distances, on_path_horizontal, on_path_vertical);

			const int opponent_before = path_finder::distance_to_goal(board, opponent);
			const int own_before = path_finder::distance_to_goal(board, player);

			int kept = 0;
			for (int i = 0; i < moves.count; ++i)
			{
				const move_id move = moves.moves[i];
				if (move_codec::is_pawn(move))
				{
					priorities[move] = mcts_config::pawn_priority;
					moves.moves[kept++] = move;
					continue;
				}

				const uint64_t on_path = move_codec::is_horizontal(move) ? on_path_horizontal : on_path_vertical;
				if ((on_path & slot_bit(move_codec::slot_of(move))) == 0)
					continue;

				game_state next = state;
				next.play(move);
				const int opponent_gain = next.distance_to_goal(opponent) - opponent_before;
				const int own_loss = next.distance_to_goal(player) - own_before;
				const int net_gain = opponent_gain - own_loss;

				bool keep = opponent_gain > 0 && net_gain >= mcts_config::wall_min_net_gain;
				if (!keep && mcts_config::wall_prep_moves && opponent_gain == 0 && own_loss == 0)
					keep = is_anchored(board, move);

				if (keep)
				{
					priorities[move] = 2 * net_gain;
					moves.moves[kept++] = move;
				}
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
	}

	void generate_candidate_moves(const game_state& state, move_list& moves)
	{
		state.generate_legal_moves(moves);

		priority_table priorities{};
		filter_walls(state, moves, priorities);
		if constexpr (mcts_config::forward_pawn_moves_only)
			filter_pawn_moves(state, moves);

		std::sort(moves.moves.begin(), moves.moves.begin() + moves.count,
			[&priorities](move_id a, move_id b) { return priorities[a] < priorities[b]; });
	}

	void prioritize_pawn_moves(move_list& moves)
	{
		std::stable_partition(moves.moves.begin(), moves.moves.begin() + moves.count,
			[](move_id move) { return !move_codec::is_pawn(move); });
	}

	bool can_win_next_move(const game_state& state, int player)
	{
		move_list moves;
		move_rules::add_pawn_moves(state.get_board(), moves);

		for (int i = 0; i < moves.count; ++i)
		{
			game_state next = state;
			next.play(moves.moves[i]);
			if (next.get_winner() == player)
				return true;
		}
		return false;
	}

	int evaluate_leaf(const game_state& state)
	{
		if (state.is_terminal())
		{
			const float result = state.result_for(0);
			if (result > 0.5f)
				return RESULT_SCALE;
			if (result < 0.5f)
				return -RESULT_SCALE;
			return 0;
		}

		const board_state& board = state.get_board();
		const int mover = board.current_player;
		const int distance_mover = state.distance_to_goal(mover);
		const int distance_other = state.distance_to_goal(1 - mover);

		if (distance_mover <= 1)
			return mover == 0 ? RESULT_SCALE : -RESULT_SCALE;

		double margin = static_cast<double>(distance_other - distance_mover) + 0.5;
		margin += mcts_config::eval_wall_weight * static_cast<double>(board.walls_left[mover] - board.walls_left[1 - mover]);
		const int scaled = static_cast<int>(std::lround(std::tanh(margin / mcts_config::eval_scale) * RESULT_SCALE));
		return mover == 0 ? scaled : -scaled;
	}
}
