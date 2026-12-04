#include <iostream>

#include "ai/greedy_player.h"
#include "app/referee_session.h"

int main()
{
	greedy_player ai_player;
	referee_session session(ai_player);
	session.run(std::cin, std::cout);
	return 0;
}
