#include <iostream>

#include "ai/mcts_player.h"
#include "app/referee_session.h"

int main()
{
	mcts_player ai_player;
	referee_session session(ai_player);
	session.run(std::cin, std::cout);
	return 0;
}
