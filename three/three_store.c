// What all workers share for 3D: shapes, textures and words by key, so that each file is read and each shape built once.
#include "three.h"
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <windows.h>
static SRWLOCK guard = SRWLOCK_INIT;
static void lock(void) { AcquireSRWLockExclusive(&guard); }
static void unlock(void) { ReleaseSRWLockExclusive(&guard); }
#else
#include <pthread.h>
static pthread_mutex_t guard = PTHREAD_MUTEX_INITIALIZER;
static void lock(void) { pthread_mutex_lock(&guard); }
static void unlock(void) { pthread_mutex_unlock(&guard); }
#endif

// Words stay: nothing else remembers them. Shapes and textures can be made again, so the oldest go when there are too many.
static const size_t MOST = (size_t)1 << 30;
static ThreeThing **things;
static size_t count, room, bytes;
static uint64_t now;

static ThreeThing *find(uint64_t key) {
    for (size_t i = count; i-- > 0;) if (things[i]->key == key) return things[i];
    return NULL;
}
static void drop_old(void) {
    while (bytes > MOST) {
        size_t oldest = count;
        for (size_t i = 0; i < count; i++)
            if (things[i]->kind != THREE_WORDS && !things[i]->users && (oldest == count || things[i]->used < things[oldest]->used)) oldest = i;
        if (oldest == count) return;
        bytes -= things[oldest]->n * 4;
        free(things[oldest]);
        things[oldest] = things[--count];
    }
}
int three_keep(uint64_t key, uint32_t kind, const uint32_t *words, size_t n) {
    ThreeThing *t = malloc(sizeof *t + n * 4);
    if (!t) return made_fail("There is not enough memory for the shapes and textures of this 3D scene");
    *t = (ThreeThing){.key = key, .kind = kind, .at = (const uint8_t *)t->words, .size = n * 4, .n = n};
    memcpy(t->words, words, n * 4);
    lock();
    if (find(key)) { unlock(); free(t); return 0; }
    if (count == room) {
        ThreeThing **more = realloc(things, (room * 2 + 64) * sizeof *more);
        if (!more) { unlock(); free(t); return made_fail("There is not enough memory for this 3D scene"); }
        things = more;
        room = room * 2 + 64;
    }
    t->used = ++now;
    things[count++] = t;
    bytes += n * 4;
    // The new one is used by nobody yet, and must not be the one that goes.
    t->users = 1;
    drop_old();
    t->users = 0;
    unlock();
    return 0;
}
const ThreeThing *three_take(uint64_t key) {
    lock();
    ThreeThing *t = find(key);
    if (t) { t->users++; t->used = ++now; }
    unlock();
    return t;
}
void three_give(const ThreeThing *t) {
    lock();
    ((ThreeThing *)t)->users--;
    unlock();
}

// For drawing without a graphics card, in soft.blood. Gives the address of a slice of bytes, which can be read without a copy. It stays until
// bf_made_give gets the same address. 0 when nobody has kept anything under this key.
uint64_t bf_made_take(uint64_t key) {
    const ThreeThing *t = three_take(key);
    return t ? (uint64_t)(uintptr_t)&t->at : 0;
}
void bf_made_give(uint64_t at) { three_give((const ThreeThing *)(const void *)((const char *)(uintptr_t)at - offsetof(ThreeThing, at))); }
// Blood lets only functions that C calls read such an address. `hands` is how many threads may draw: one while others draw too, or 0 for as
// many as it likes.
uint32_t bf_made_soft_draw(const uint8_t *spec, size_t n, uint8_t *out, size_t size, uint8_t *words, size_t room, uint32_t w, uint32_t h, uint32_t hands);
uint32_t bf_made_soft(const uint8_t *spec, size_t n, uint8_t *out, size_t size, uint8_t *words, size_t room, uint32_t w, uint32_t h) {
    static uint32_t drawing;
    lock();
    uint32_t hands = drawing++ ? 1 : made_most;
    unlock();
    uint32_t bad = bf_made_soft_draw(spec, n, out, size, words, room, w, h, hands);
    lock();
    drawing--;
    unlock();
    return bad;
}
