// Shared by the files that draw 3D. The messages come from store.blood and three.blood.
#ifndef BF_THREE_H
#define BF_THREE_H
#include "opengl/made.h"

// Something that was made once: `kind` says what `words` are. THREE_SHEET is made from others by soft_sheet.blood.
enum { THREE_MESH = 1, THREE_TEXTURE, THREE_PANORAMA, THREE_WORDS, THREE_SHEET };
// `at` and `size` together are a slice of bytes for Blood, see bf_made_take. `n` counts words.
typedef struct { uint64_t key, used; const uint8_t *at; size_t size, n; uint32_t kind, users; uint32_t words[]; } ThreeThing;

// three_store.c. What three_take gives stays until three_give; NULL when nobody has kept it.
int three_keep(uint64_t key, uint32_t kind, const uint32_t *words, size_t n);
const ThreeThing *three_take(uint64_t key);
void three_give(const ThreeThing *thing);
#endif
