#pragma once

#include <istream>
#include <ostream>
#include <sstream>
#include <string>

#include "ai/player.h"
#include "ai/search_limits.h"
#include "rules/game_state.h"

class referee_session
{
public:
	static constexpr int NO_PLAYER = -1;

	explicit referee_session(player& ai_player);

	void run(std::istream& input, std::ostream& output); // until the end of the input
	void handle_line(const std::string& line, std::ostream& output);

private:
	void handle_init(std::istringstream& stream);
	void handle_start(std::istringstream& stream, std::ostream& output);
	void handle_opponent_move(const std::string& type, std::istringstream& stream, std::ostream& output);
	void play_own_move(std::ostream& output);

	player& m_player;
	game_state m_state;
	search_limits m_limits;
	int m_own_id;
};