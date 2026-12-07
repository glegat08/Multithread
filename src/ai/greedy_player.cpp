//#include "ai/greedy_player.h"
//
//#include "rules/path_finder.h"
//
//move_id greedy_player::choose_move(const game_state& state, const search_limits&)
//{
//	int own_player = state.get_current_player();
//	move_list list;
//	state.generate_legal_moves(list);
//
//	// first legal move if no pawn move exists
//	move_id best_move = list.moves[0];
//	int best_distance = UNREACHABLE;
//
//	for (int index = 0; index < list.count; ++index)
//	{
//		move_id move = list.moves[index];
//
//		if (!move_codec::is_pawn(move))
//			continue;
//
//		game_state next_state = state;
//		next_state.play(move);
//		int distance = next_state.distance_to_goal(own_player);
//
//		if (distance < best_distance)
//		{
//			best_distance = distance;
//			best_move = move;
//		}
//	}
//
//	return best_move;
//}
