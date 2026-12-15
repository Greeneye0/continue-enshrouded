#pragma once
// The pregame UI's command queue, as the game's own pushers fill it: a list of pointers (data, count, capacity) into
// a byte arena (base, used; each command 16-byte aligned). The field offsets come from the layout table
// (layout_table.cpp); this part only does the checked arithmetic, so tools/command_queue_test.cpp can run it on a
// made-up queue.
#include <cstdint>
#include <cstring>

namespace command_queue {

struct Fields {
    uint64_t count, capacity, used, arena, data; // offsets into the queue
};

// Appends a zeroed command of size bytes whose first byte is id. Returns nullptr, with nothing written, when the
// list is full, when its count already runs past its capacity (a state the game never leaves it in), when either
// pointer is null, or when the 16-byte rounding or the new end would not fit the arena's 32-bit "used".
inline uint8_t* Append(uint8_t* queue, const Fields& f, uint8_t id, size_t size)
{
    if (!queue || !id || size == 0 || size > 0x10000)
        return nullptr;
    uint64_t count = 0, capacity = 0;
    uint32_t used = 0;
    uint8_t* arena = nullptr;
    uint8_t** data = nullptr;
    memcpy(&count, queue + f.count, sizeof(count));
    memcpy(&capacity, queue + f.capacity, sizeof(capacity));
    memcpy(&used, queue + f.used, sizeof(used));
    memcpy(&arena, queue + f.arena, sizeof(arena));
    memcpy(&data, queue + f.data, sizeof(data));
    if (!arena || !data || count >= capacity)
        return nullptr;
    const uint64_t aligned = (uint64_t(used) + 0xf) & ~uint64_t(0xf);
    const uint64_t end = aligned + size;
    if (aligned > UINT32_MAX || end > UINT32_MAX)
        return nullptr;
    uint8_t* cmd = arena + aligned;
    memset(cmd, 0, size);
    cmd[0] = id;
    const uint32_t newUsed = static_cast<uint32_t>(end);
    memcpy(queue + f.used, &newUsed, sizeof(newUsed));
    data[count] = cmd;
    const uint64_t newCount = count + 1;
    memcpy(queue + f.count, &newCount, sizeof(newCount));
    return cmd;
}

} // namespace command_queue
