// In the library of every scene: the way back to the renderer. bf_out.blood says where that is before anything asks.
#include <stddef.h>
#include <stdint.h>

typedef uint64_t (*Ask)(const uint8_t *question, size_t n, uint8_t *answer, size_t room);
static Ask renderer;

void bf_ask_at(uint64_t where) { renderer = (Ask)(uintptr_t)where; }
uint64_t bf_ask(const uint8_t *question, size_t n, uint8_t *answer, size_t room) { return renderer(question, n, answer, room); }
