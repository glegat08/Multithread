#include "rules/step_tables.h"

#include <algorithm>

static constexpr std::array<int, DIRECTION_COUNT> DELTA_X{ 0, 1, 0, -1 };
static constexpr std::array<int, DIRECTION_COUNT> DELTA_Y{ -1, 0, 1, 0 };

// helpers

static uint64_t slot_bit_if_valid(int x, int y)
{
    if (x < 0 || x >= WALL_GRID_SIZE || y < 0 || y >= WALL_GRID_SIZE)
        return 0;

    return slot_bit(slot_index(x, y));
}

static uint64_t blocking_slots(int x, int y, int next_x, int next_y)
{
    // vertical step => horizontal walls under the upper cell
    if (x == next_x)
    {
        int top = std::min(y, next_y);
        return slot_bit_if_valid(x, top) | slot_bit_if_valid(x - 1, top);
    }

    int left = std::min(x, next_x);
    return slot_bit_if_valid(left, y) | slot_bit_if_valid(left, y - 1);
}

static step_tables build_step_stables()
{
    step_tables tables;

    for (int cell = 0; cell < CELL_COUNT; ++cell)
    {
        int x = cell_x(cell);
        int y = cell_y(cell);

        for (int direction = 0; direction < DIRECTION_COUNT; ++direction)
        {
            int next_x = x + DELTA_X[direction];
            int next_y = y + DELTA_Y[direction];
            bool inside = next_x >= 0 && next_x < BOARD_SIZE && next_y >= 0 && next_y < BOARD_SIZE;

            tables.neighbor[direction][cell] = inside ? static_cast<uint8_t>(cell_index(next_x, next_y)) : NO_CELL;
            tables.blockers[direction][cell] = inside ? blocking_slots(x, y, next_x, next_y) : 0;
        }
    }

    return tables;
}

// tables

const step_tables STEPS = build_step_stables();

int turn_left(int direction)
{
    return (direction + 3) % DIRECTION_COUNT;
}

int turn_right(int direction)
{
    return (direction + 1) % DIRECTION_COUNT;
}

bool is_blocked_by_horizontal_walls(int direction)
{
    return direction == UP || direction == DOWN;
}
