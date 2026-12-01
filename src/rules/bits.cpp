#include "rules/bits.h"

#ifdef _MSC_VER
#include <intrin.h>
#endif

int lowest_bit_index(uint64_t value)
{
#ifdef _MSC_VER
    unsigned long index = 0;
    _BitScanForward64(&index, value);
    return static_cast<int>(index);
#else
    return __builtin_ctzll(value);
#endif
}

int pop_lowest_bit(uint64_t& value)
{
    int index = lowest_bit_index(value);
    value &= value - 1;

    return index;
}
