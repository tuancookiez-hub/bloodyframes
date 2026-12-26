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
    *t = (ThreeThing){.key = key, .kind = kind, .n = n};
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

// Drawing without a graphics card, in soft.blood. Blood starts it through here, so that it runs with threads of its own.
uint32_t bf_made_soft_draw(const uint8_t *spec, size_t spec_n, const uint8_t *shapes, size_t shapes_n, const uint8_t *sheets, size_t sheets_n, const uint64_t *parts,
    size_t parts_n, uint8_t *out, size_t out_n, uint8_t *words, size_t words_n, uint32_t w, uint32_t h, uint32_t hands);
uint32_t bf_made_soft(const uint8_t *spec, size_t spec_n, const uint8_t *shapes, size_t shapes_n, const uint8_t *sheets, size_t sheets_n, const uint64_t *parts,
    size_t parts_n, uint8_t *out, size_t out_n, uint8_t *words, size_t words_n, uint32_t w, uint32_t h, uint32_t hands) {
    return bf_made_soft_draw(spec, spec_n, shapes, shapes_n, sheets, sheets_n, parts, parts_n, out, out_n, words, words_n, w, h, hands);
}
