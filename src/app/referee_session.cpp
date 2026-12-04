#include "app/referee_session.h"

#include <iostream>

referee_session::referee_session(player& ai_player)
	: m_player(ai_player)
	, m_state()
	, m_limits()
	, m_own_id(NO_PLAYER)
{
}

void referee_session::run(std::istream& input, std::ostream& output)
{
	std::string line;

	while (std::getline(input, line))
		handle_line(line, output);
}

void referee_session::handle_line(const std::string& line, std::ostream& output)
{
	std::istringstream stream(line);
	std::string command;

	// empty line
	if (!(stream >> command))
		return;

	if (command == "init")
		handle_init(stream);
	else if (command == "start")
		handle_start(stream, output);
	else if (command == "move")
	{
		std::string type;
		stream >> type;
		handle_opponent_move(type, stream, output);
	}
	else if (command == "P" || command == "H" || command == "V")
		handle_opponent_move(command, stream, output);
	else
		std::cerr << "unknown command: " << line << std::endl;
}

void referee_session::handle_init(std::istringstream& stream)
{
	int core_count = 0;
	int budget_milliseconds = 0;

	if (!(stream >> core_count >> budget_milliseconds))
	{
		std::cerr << "invalid init command" << std::endl;
		return;
	}

	m_limits.core_count = core_count;
	m_limits.budget_milliseconds = budget_milliseconds;
	std::cerr << "init: " << core_count << " cores, " << budget_milliseconds << " ms" << std::endl;
}

void referee_session::handle_start(std::istringstream& stream, std::ostream& output)
{
	int own_id = NO_PLAYER;

	if (!(stream >> own_id) || own_id < 0 || own_id >= PLAYER_COUNT)
	{
		std::cerr << "invalid start command" << std::endl;
		return;
	}

	m_own_id = own_id;
	m_state = game_state();
	std::cerr << "start: player " << own_id << std::endl;

	// player 0 plays first
	if (m_own_id == m_state.get_current_player())
		play_own_move(output);
}

void referee_session::handle_opponent_move(const std::string& type, std::istringstream& stream, std::ostream& output)
{
	int x = 0;
	int y = 0;
	move_id move = 0;

	if (type.size() != 1 || !(stream >> x >> y) || !move_codec::try_parse(type[0], x, y, move))
	{
		std::cerr << "invalid opponent move" << std::endl;
		return;
	}

	if (!m_state.is_legal(move))
		std::cerr << "opponent move not legal for our rules: " << move_codec::to_text(move) << std::endl;

	m_state.play(move);

	// draws are ended by the referee
	if (m_state.get_winner() == game_state::NO_WINNER && m_state.get_current_player() == m_own_id)
		play_own_move(output);
}

void referee_session::play_own_move(std::ostream& output)
{
	move_id move = m_player.choose_move(m_state, m_limits);

	// endl => flushed to the referee
	output << move_codec::to_text(move) << std::endl;
	m_state.play(move);
	std::cerr << "played: " << move_codec::to_text(move) << std::endl;
}
