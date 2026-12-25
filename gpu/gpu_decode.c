// Decodes clips on the NVIDIA card (NVDEC), where the film is drawn. Functions are named bf_gpu_clip_*.
//
// A `Source` says where the packets of a file lie and which frame each of them holds; media/packets.blood finds that out. A `Reel`
// is a decoder that stands somewhere in a source and keeps the last few frames on the card. Workers share reels: whoever wants a
// frame reads on until it is decoded, and turns it into colours on a sheet of its own. No frame passes through the processor.
//
// The library is loaded at run time. Without it, or when anything here fails, FFmpeg reads the clip.
#ifndef _WIN32
#define _GNU_SOURCE
#endif
#include "gpu.h"
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <windows.h>
#define CUDAAPI __stdcall
#define CUDA "nvcuda.dll"
#define LIBRARY "nvcuvid.dll"
typedef HANDLE File;
typedef SRWLOCK Lock;
#define NO_FILE INVALID_HANDLE_VALUE
static void lock_new(Lock *l) { InitializeSRWLock(l); }
static void lock_take(Lock *l) { AcquireSRWLockExclusive(l); }
static void lock_give(Lock *l) { ReleaseSRWLockExclusive(l); }
static File file_open(const char *path) {
    wchar_t wide[4096];
    if (!MultiByteToWideChar(CP_UTF8, 0, path, -1, wide, 4096)) return NO_FILE;
    return CreateFileW(wide, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
}
static void file_close(File f) { CloseHandle(f); }
static void nap(void) { Sleep(1); }
static int file_read(File f, uint64_t at, uint8_t *to, uint32_t n) {
    OVERLAPPED place = {.Offset = (DWORD)at, .OffsetHigh = (DWORD)(at >> 32)};
    DWORD got = 0;
    return !ReadFile(f, to, n, &got, &place) || got != n;
}
#else
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <unistd.h>
#define CUDAAPI
#define CUDA "libcuda.so.1"
#define LIBRARY "libnvcuvid.so.1"
typedef int File;
typedef pthread_mutex_t Lock;
#define NO_FILE (-1)
static void lock_new(Lock *l) { pthread_mutex_init(l, NULL); }
static void lock_take(Lock *l) { pthread_mutex_lock(l); }
static void lock_give(Lock *l) { pthread_mutex_unlock(l); }
static File file_open(const char *path) { return open(path, O_RDONLY | O_CLOEXEC); }
static void file_close(File f) { close(f); }
static void nap(void) { usleep(1000); }
static int file_read(File f, uint64_t at, uint8_t *to, uint32_t n) {
    for (uint32_t got = 0; got < n;) {
        ssize_t k = pread(f, to + got, n - got, (off_t)(at + got));
        if (k > 0) got += (uint32_t)k;
        else if (k == 0 || errno != EINTR) return 1;
    }
    return 0;
}
#endif
typedef int CUresult;
typedef void *CUcontext, *CUstream;
// Version 12.0 of the interface, as for the encoder. Newer drivers accept older versions.
#include "dynlink_nvcuvid.h"
#include "gpu_clip_ptx.h"

#define CUDA_FNS(X) \
    X(cuMemGetInfo_v2, (size_t *, size_t *)) X(cuStreamCreate, (void **, unsigned)) X(cuStreamSynchronize, (void *)) X(cuStreamDestroy_v2, (void *)) \
    X(cuStreamWaitEvent, (void *, void *, unsigned)) X(cuEventCreate, (void **, unsigned)) X(cuEventRecord, (void *, void *)) X(cuEventSynchronize, (void *)) \
    X(cuEventDestroy_v2, (void *)) X(cuMemcpyDtoHAsync_v2, (void *, Dev, size_t, void *)) \
    X(cuLaunchKernel, (void *, unsigned, unsigned, unsigned, unsigned, unsigned, unsigned, unsigned, void *, void **, void **))
#define VIDEO_FNS(X) \
    X(cuvidGetDecoderCaps) X(cuvidCreateDecoder) X(cuvidDestroyDecoder) X(cuvidDecodePicture) X(cuvidGetDecodeStatus) X(cuvidMapVideoFrame64) X(cuvidUnmapVideoFrame64) \
    X(cuvidCreateVideoParser) X(cuvidParseVideoData) X(cuvidDestroyVideoParser)
#define DECL(n, a) static int(CUDAAPI *n) a;
CUDA_FNS(DECL)
#define VIDEO_DECL(n) static t##n *n;
VIDEO_FNS(VIDEO_DECL)

// The most frames a decoder can hold.
#define PLACES 32
// Finished frames handed out by a decoder at once. One is waited for before the next but one is asked for, so it is over by then.
#define OUTS 2
// Card memory left for the encoder and for other programs, and the share of the card that all decoders together may take.
#define RESERVE ((size_t)256 << 20)
#define SHARE 4
// What bf_gpu_clip_show says when there is no picture: the reel has passed that frame, the card cannot give the frames of this file
// just as they are, or it has no memory for another decoder.
enum { GONE = -1, UNFIT = -2, FULL = -3 };

typedef struct { uint64_t at; uint32_t size, sum; int32_t frame; uint32_t key; } Packet;
// `home` holds the packet of each frame. `head` is what the decoder has to read before any packet. `turn` quarter turns make the
// frames upright, and `w` x `h` is their size before that.
typedef struct {
    File file;
    uint32_t codec, w, h, turn, hd, count, frames;
    size_t head_size;
    uint8_t *head;
    Packet *packets;
    uint32_t *home;
} Source;
typedef struct { int32_t frame, place; } Kept;
// A finished frame, and the event after which nobody reads it any more.
typedef struct { Dev at; int32_t place, frame; unsigned pitch; void *done; } Out;
typedef struct {
    Lock lock;
    Source *source;
    CUvideoparser parser;
    CUvideodecoder decoder;
    void *stream;
    // What the decoder was made for, and the card memory it takes.
    CUVIDEOFORMAT form;
    size_t bytes;
    // The parser numbers its frames from 0 to `numbers`; `place` says where each of them really is. It takes a number back as soon as
    // the stream itself does not need the frame any more, and does not know that a slower worker still wants it.
    int32_t numbers, places, place[PLACES];
    // The place to look at first for the next frame, and a mark for each whose frame may have come out damaged.
    int32_t after;
    uint8_t unsure[PLACES];
    Kept kept[PLACES];
    int32_t nkept, keep;
    Out outs[OUTS];
    uint32_t turn;
    // The packet to read next, and a mark for each frame that somebody will ask for. Others are decoded only when a marked one leans
    // on them, and are not kept.
    uint32_t next, from;
    uint8_t *wanted;
    // While a packet is read: its frame, and how many pictures came out of it.
    int32_t reading, seen;
    // Set when it was put on another place and has not read there yet.
    int turned;
    int bad;
    uint8_t *bytes_of_packet;
    size_t room;
} Reel;

static int state;  // 0: not tried, 1: ready, 2: not there
static size_t held;

static int load(void) {
    void *cuda = gpu_library(CUDA), *video = gpu_library(LIBRARY);
    if (!cuda || !video) return 0;
#define LOAD(n, a) if (!(n = (int(CUDAAPI *) a)gpu_symbol(cuda, #n))) return 0;
    CUDA_FNS(LOAD)
#define VIDEO_LOAD(n) if (!(n = (t##n *)gpu_symbol(video, #n))) return 0;
    VIDEO_FNS(VIDEO_LOAD)
    return 1;
}
static int ready(void) {
    if (!gpu_context()) return 0;
    gpu_lock();
    if (!state) state = load() ? 1 : 2;
    gpu_unlock();
    return state == 1;
}

// Whether the card decodes files like this: 8 bits, 4:2:0. The codec has NVIDIA's number.
int32_t bf_gpu_clip_there(uint32_t codec, uint32_t w, uint32_t h) {
    CUVIDDECODECAPS c = {.eCodecType = (cudaVideoCodec)codec, .eChromaFormat = cudaVideoChromaFormat_420};
    return ready() && !cuvidGetDecoderCaps(&c) && c.bIsSupported && w >= c.nMinWidth && h >= c.nMinHeight && w <= c.nMaxWidth && h <= c.nMaxHeight
        && ((w + 15) / 16) * ((h + 15) / 16) <= c.nMaxMBCount;
}

void bf_gpu_clip_source_close(uint64_t id) {
    Source *s = (Source *)(uintptr_t)id;
    if (!s) return;
    if (s->file != NO_FILE) file_close(s->file);
    free(s->head);
    free(s->packets);
    free(s->home);
    free(s);
}
// `about` holds the codec, width, height, quarter turns, 1 for BT.709, and the number of frames. Each packet has two numbers in
// `list`: where it lies, with 1 for a key frame in the highest bit, and its length above the frame it holds, counted from 1; 0 is
// a frame that is never shown. `sums` are their check sums.
uint64_t bf_gpu_clip_source(const uint8_t *path, size_t path_size, const uint32_t *about, size_t n, const uint8_t *head, size_t head_size, const uint64_t *list, size_t numbers,
                            const uint32_t *sums, size_t count) {
    if (!path_size || path[path_size - 1] || n < 6 || !count || numbers != count * 2 || count >= 1u << 31) return 0;
    Source *s = calloc(1, sizeof *s);
    if (!s) return 0;
    s->codec = about[0]; s->w = about[1]; s->h = about[2]; s->turn = about[3] & 3; s->hd = about[4]; s->frames = about[5];
    s->count = (uint32_t)count;
    s->file = file_open((const char *)path);
    s->packets = malloc(count * sizeof *s->packets);
    s->home = malloc((size_t)s->frames * sizeof *s->home + 1);
    s->head = malloc(head_size + 1);
    int bad = s->file == NO_FILE || !s->packets || !s->home || !s->head;
    if (!bad) memcpy(s->head, head, head_size);
    s->head_size = head_size;
    for (uint32_t i = 0; !bad && i < s->frames; i++) s->home[i] = UINT32_MAX;
    for (uint32_t i = 0; !bad && i < count; i++) {
        Packet *p = &s->packets[i];
        *p = (Packet){list[i * 2] & ~(1ull << 63), (uint32_t)(list[i * 2 + 1] >> 32), sums[i], (int32_t)(uint32_t)list[i * 2 + 1] - 1, (uint32_t)(list[i * 2] >> 63)};
        if (p->frame < 0) continue;
        bad = (uint32_t)p->frame >= s->frames || s->home[p->frame] != UINT32_MAX;
        if (!bad) s->home[p->frame] = i;
    }
    for (uint32_t i = 0; !bad && i < s->frames; i++) bad = s->home[i] == UINT32_MAX;
    if (!bad) return (uintptr_t)s;
    bf_gpu_clip_source_close((uintptr_t)s);
    return 0;
}

// Gives a finished frame back to the decoder once it has been read.
static int give_out(Reel *r, Out *o) {
    Dev at = o->at;
    o->at = 0;
    return at && (cuEventSynchronize(o->done) || cuvidUnmapVideoFrame64(r->decoder, at));
}
static void drop_decoder(Reel *r) {
    for (int i = 0; i < OUTS; i++) give_out(r, &r->outs[i]);
    if (r->decoder) cuvidDestroyDecoder(r->decoder);
    r->decoder = NULL;
    gpu_lock();
    held -= r->bytes;
    gpu_unlock();
    r->bytes = 0;
}

static int wants(const Reel *r, int32_t frame) { return frame >= 0 && r->wanted[frame]; }
static Kept *find(Reel *r, int32_t frame) {
    for (int32_t i = 0; i < r->nkept; i++) if (r->kept[i].frame == frame) return &r->kept[i];
    return NULL;
}
// Lets go of the earliest frame.
static void let_go(Reel *r) {
    int32_t old = 0;
    for (int32_t i = 1; i < r->nkept; i++) if (r->kept[i].frame < r->kept[old].frame) old = i;
    r->kept[old] = r->kept[--r->nkept];
}
static void hold(Reel *r, int32_t place) {
    if (r->nkept == r->keep) let_go(r);
    r->kept[r->nkept++] = (Kept){r->reading, place};
}
static int in_use(const Reel *r, int32_t place) {
    for (int32_t i = 0; i < r->numbers; i++) if (r->place[i] == place) return 1;
    for (int32_t i = 0; i < r->nkept; i++) if (r->kept[i].place == place) return 1;
    return 0;
}
// AV1 has to keep the parser's numbers: the driver remembers more by them than it tells. The parser then gets more of them, and as it
// takes the one that was free for longest, frames still stay for a while.
static int by_number(const Reel *r) { return r->source->codec == cudaVideoCodec_AV1; }
// Makes room at `place`. 0 when it went well.
static int empty(Reel *r, int32_t place) {
    for (int32_t i = r->nkept - 1; i >= 0; i--) if (r->kept[i].place == place) r->kept[i] = r->kept[--r->nkept];
    for (int i = 0; i < OUTS; i++) if (r->outs[i].at && r->outs[i].place == place && give_out(r, &r->outs[i])) return 1;
    return 0;
}
// Whether the frame at `place` came out damaged. FFmpeg repairs those in its own way, and others lean on them, so it matters for those that
// nobody asked for as well. Not all codecs tell. One that is not through passes for a good one, unless this is the `last` time to look.
static int damaged(Reel *r, int32_t place, int last) {
    CUVIDGETDECODESTATUS went = {0};
    if (!r->unsure[place]) return 0;
    while (!cuvidGetDecodeStatus(r->decoder, place, &went) && went.decodeStatus == cuvidDecodeStatus_InProgress) if (last) nap(); else return 0;
    r->unsure[place] = 0;
    return went.decodeStatus > cuvidDecodeStatus_Success;
}
// A place for the frame that the parser calls `number`, or -1.
static int32_t claim(Reel *r, int32_t number) {
    int32_t p = number;
    r->place[number] = -1;
    // The places in turn, so that the frame that was there is mostly through by now.
    if (!by_number(r)) {
        p = r->after % r->places;
        for (int32_t seen = 0; in_use(r, p); p = (p + 1) % r->places) if (++seen == r->places) {
            if (!r->nkept) return -1;
            let_go(r);
            seen = 0;
        }
        r->after = p + 1;
    }
    return damaged(r, p, 1) || empty(r, p) ? -1 : (r->place[number] = p);
}

static int same_form(const CUVIDEOFORMAT *a, const CUVIDEOFORMAT *b) {
    return a->codec == b->codec && a->coded_width == b->coded_width && a->coded_height == b->coded_height
        && !memcmp(&a->display_area, &b->display_area, sizeof a->display_area);
}
// The parser has read what kind of pictures follow. Gives how many frames it may use, 0 when that cannot be done.
static int CUDAAPI on_format(void *reel, CUVIDEOFORMAT *f) {
    Reel *r = reel;
    const Source *s = r->source;
    int32_t least = f->min_num_decode_surfaces, places = least + r->keep;
    if (places > PLACES) places = PLACES;
    if (f->codec != (cudaVideoCodec)s->codec || f->chroma_format != cudaVideoChromaFormat_420 || f->bit_depth_luma_minus8 || f->bit_depth_chroma_minus8
        || f->display_area.right - f->display_area.left != (int)s->w || f->display_area.bottom - f->display_area.top != (int)s->h || !least || places < least + 4) {
        r->bad = UNFIT;
        return 0;
    }
    if (!r->decoder || !same_form(f, &r->form) || places > r->places) {
        drop_decoder(r);
        r->nkept = 0;
        // What a frame takes in the decoder was found by looking: a third more than its pixels.
        size_t frame = (size_t)f->coded_width * f->coded_height * 3 / 2, need = frame * 4 / 3 * (size_t)places + frame * OUTS + ((size_t)16 << 20), left, total;
        gpu_lock();
        int room = !cuMemGetInfo_v2(&left, &total) && left >= need + RESERVE && held + need <= total / SHARE;
        if (room) held += r->bytes = need;
        gpu_unlock();
        CUVIDDECODECREATEINFO c = {.CodecType = f->codec, .ChromaFormat = f->chroma_format, .ulCreationFlags = cudaVideoCreate_PreferCUVID,
            .ulWidth = f->coded_width, .ulHeight = f->coded_height, .ulMaxWidth = f->coded_width, .ulMaxHeight = f->coded_height,
            .display_area = {(short)f->display_area.left, (short)f->display_area.top, (short)f->display_area.right, (short)f->display_area.bottom},
            .OutputFormat = cudaVideoSurfaceFormat_NV12, .DeinterlaceMode = cudaVideoDeinterlaceMode_Weave,
            .ulTargetWidth = s->w, .ulTargetHeight = s->h, .ulNumDecodeSurfaces = (tcu_ulong)places, .ulNumOutputSurfaces = OUTS};
        if (!room || cuvidCreateDecoder(&r->decoder, &c)) {
            r->decoder = NULL;
            drop_decoder(r);
            r->bad = FULL;
            return 0;
        }
        r->form = *f;
        r->places = places;
        for (int i = 0; i < PLACES; i++) r->place[i] = -1;
    }
    return r->numbers = by_number(r) ? places : least;
}

static int32_t place_of(const Reel *r, int32_t number) { return number >= 0 && number < r->numbers ? r->place[number] : -1; }
// The fields of a picture in which the parser names frames: its own, and those it leans on. Gives how many there are.
typedef struct { void *at; int one_byte; } Name;
static int names_in(CUVIDPICPARAMS *p, uint32_t codec, Name *to) {
    int n = 0;
#define NAME(x) to[n++] = (Name){&(x), sizeof(x) == 1}
    NAME(p->CurrPicIdx);
    switch (codec) {
    case cudaVideoCodec_H264: for (int i = 0; i < 16; i++) NAME(p->CodecSpecific.h264.dpb[i].PicIdx); break;
    case cudaVideoCodec_HEVC: for (int i = 0; i < 16; i++) NAME(p->CodecSpecific.hevc.RefPicIdx[i]); break;
    case cudaVideoCodec_VP8: NAME(p->CodecSpecific.vp8.LastRefIdx); NAME(p->CodecSpecific.vp8.GoldenRefIdx); NAME(p->CodecSpecific.vp8.AltRefIdx); break;
    case cudaVideoCodec_VP9: NAME(p->CodecSpecific.vp9.LastRefIdx); NAME(p->CodecSpecific.vp9.GoldenRefIdx); NAME(p->CodecSpecific.vp9.AltRefIdx); break;
    default: break;
    }
    return n;
}
static int32_t get_name(Name n) { return n.one_byte ? *(unsigned char *)n.at : *(int *)n.at; }
static void set_name(Name n, int32_t v) { if (n.one_byte) *(unsigned char *)n.at = (unsigned char)v; else *(int *)n.at = v; }
// Packets of H.264 and H.265 hold one picture each, and the parser hands it over while it reads the packet. Those of the other
// codecs may hold more, of which it shows one.
static int one_picture(const Reel *r) { return r->source->codec == cudaVideoCodec_H264 || r->source->codec == cudaVideoCodec_HEVC; }

static int CUDAAPI on_picture(void *reel, CUVIDPICPARAMS *p) {
    Reel *r = reel;
    int single = one_picture(r), wanted = single && wants(r, r->reading);
    // Two halves of a picture that come one after the other are left to FFmpeg, as are slices in any order.
    int odd = p->field_pic_flag || (r->source->codec == cudaVideoCodec_H264 && (p->CodecSpecific.h264.fmo_aso_enable || p->CodecSpecific.h264.num_slice_groups_minus1));
    if (r->bad || odd || p->CurrPicIdx < 0 || p->CurrPicIdx >= r->numbers || (single && r->seen++)) { r->bad = UNFIT; return 0; }
    // Nobody will look at this one, and no other frame needs it.
    if (single && !wanted && !p->ref_pic_flag) { r->place[p->CurrPicIdx] = -1; return 1; }
    int32_t number = p->CurrPicIdx, place = claim(r, number);
    // With film grain the frame that is shown and the one that others lean on are two.
    int32_t plain = r->source->codec == cudaVideoCodec_AV1 ? p->CodecSpecific.av1.decodePicIdx : number;
    if (place < 0 || (plain != number && (plain < 0 || plain >= r->numbers || claim(r, plain) < 0))) { r->bad = UNFIT; return 0; }
    // The decoder wants places, and the parser goes on with its own numbers.
    Name names[17];
    int32_t numbers[17];
    int n = by_number(r) ? 0 : names_in(p, r->source->codec, names);
    for (int i = 0; i < n; i++) { numbers[i] = get_name(names[i]); set_name(names[i], place_of(r, numbers[i])); }
    int failed = cuvidDecodePicture(r->decoder, p);
    for (int i = 0; i < n; i++) set_name(names[i], numbers[i]);
    if (failed) { r->bad = UNFIT; return 0; }
    r->unsure[place] = 1;
    if (wanted) hold(r, place);
    return 1;
}
static int CUDAAPI on_show(void *reel, CUVIDPARSERDISPINFO *p) {
    Reel *r = reel;
    if (!p || one_picture(r)) return 1;
    int32_t place = place_of(r, p->picture_index);
    if (place < 0 || r->seen++) { r->bad = UNFIT; return 0; }
    if (wants(r, r->reading)) hold(r, place);
    return 1;
}

// The check sum FFmpeg prints for a packet: Adler-32 that begins with 0.
static uint32_t sum_of(const uint8_t *d, size_t n) {
    uint32_t a = 0, b = 0;
    while (n) {
        size_t part = n < 5552 ? n : 5552;
        n -= part;
        for (; part >= 8; part -= 8, d += 8) {
            b += a * 8 + d[0] * 8u + d[1] * 7u + d[2] * 6u + d[3] * 5u + d[4] * 4u + d[5] * 3u + d[6] * 2u + d[7];
            a += (uint32_t)d[0] + d[1] + d[2] + d[3] + d[4] + d[5] + d[6] + d[7];
        }
        for (; part; part--) { a += *d++; b += a; }
        a %= 65521;
        b %= 65521;
    }
    return b << 16 | a;
}
static int parse(Reel *r, const uint8_t *d, size_t n, unsigned flags) {
    CUVIDSOURCEDATAPACKET k = {.flags = flags, .payload_size = (tcu_ulong)n, .payload = d};
    int failed = cuvidParseVideoData(r->parser, &k);
    if (failed && !r->bad) r->bad = UNFIT;
    return r->bad;
}
// Reads the next packet. 0 when it went well.
static int read_on(Reel *r) {
    const Packet *p = &r->source->packets[r->next];
    if (r->room < p->size) {
        free(r->bytes_of_packet);
        r->room = (size_t)p->size + p->size / 2;
        r->bytes_of_packet = malloc(r->room);
        if (!r->bytes_of_packet) { r->room = 0; return r->bad = UNFIT; }
    }
    uint8_t *d = r->bytes_of_packet;
    // The sum tells that the packet is where it was looked for, and that nobody changed the file.
    if (file_read(r->source->file, p->at, d, p->size) || sum_of(d, p->size) != p->sum) return r->bad = UNFIT;
    // Files put its length before each unit, the decoder wants a mark there.
    if (one_picture(r)) for (uint32_t at = 0; at < p->size;) {
        if (at + 4 > p->size) return r->bad = UNFIT;
        uint32_t length = (uint32_t)d[at] << 24 | (uint32_t)d[at + 1] << 16 | (uint32_t)d[at + 2] << 8 | d[at + 3];
        if (length > p->size - at - 4) return r->bad = UNFIT;
        memcpy(d + at, "\0\0\0\1", 4);
        at += 4 + length;
    }
    r->reading = p->frame;
    r->seen = 0;
    r->next++;
    // A picture that did not come out of its own packet would be taken for another frame.
    return parse(r, d, p->size, CUVID_PKT_ENDOFPICTURE) || r->seen == 1 ? r->bad : (r->bad = UNFIT);
}
// Begins at the place the reel was put on.
static void begin(Reel *r) {
    const Source *s = r->source;
    r->turned = 0;
    if (r->parser) cuvidDestroyVideoParser(r->parser);
    r->parser = NULL;
    for (int i = 0; i < OUTS; i++) if (give_out(r, &r->outs[i])) r->bad = UNFIT;
    for (int i = 0; i < PLACES; i++) r->place[i] = -1;
    memset(r->unsure, 0, sizeof r->unsure);
    free(r->wanted);
    r->wanted = calloc(s->frames, 1);
    if (!r->wanted) r->bad = UNFIT;
    if (r->bad) return;
    // From the last key frame that is not shown after the first frame wanted. Those shown before a key frame may lean on earlier ones.
    r->next = s->home[r->from];
    while (r->next && !(s->packets[r->next].key && s->packets[r->next].frame <= (int32_t)r->from)) r->next--;
    CUVIDPARSERPARAMS p = {.CodecType = (cudaVideoCodec)s->codec, .ulMaxNumDecodeSurfaces = 1, .pUserData = r,
        .pfnSequenceCallback = on_format, .pfnDecodePicture = on_picture, .pfnDisplayPicture = on_show};
    if (cuvidCreateVideoParser(&r->parser, &p)) { r->parser = NULL; r->bad = UNFIT; return; }
    if (s->head_size) parse(r, s->head, s->head_size, 0);
}
// Reads on until frame `n` is there. 0, or one of the reasons above.
static int reach(Reel *r, uint32_t n) {
    while (!r->bad && r->next <= r->source->home[n]) read_on(r);
    return r->bad ? r->bad : find(r, (int32_t)n) ? 0 : GONE;
}

void bf_gpu_clip_close(uint64_t id) {
    Reel *r = (Reel *)(uintptr_t)id;
    if (!r || !gpu_context()) return;
    if (r->parser) cuvidDestroyVideoParser(r->parser);
    drop_decoder(r);
    for (int i = 0; i < OUTS; i++) if (r->outs[i].done) cuEventDestroy_v2(r->outs[i].done);
    if (r->stream) cuStreamDestroy_v2(r->stream);
    free(r->wanted);
    free(r->bytes_of_packet);
    free(r);
}
// An empty reel. 0 when there is no card for it.
uint64_t bf_gpu_clip_open(void) {
    Reel *r = ready() ? calloc(1, sizeof *r) : NULL;
    if (!r) return 0;
    lock_new(&r->lock);
    // Threads that wait for an event sleep, and nobody measures how long it took.
    int bad = cuStreamCreate(&r->stream, 0);
    for (int i = 0; i < OUTS; i++) bad = bad || cuEventCreate(&r->outs[i].done, 3);
    if (!bad) return (uintptr_t)r;
    bf_gpu_clip_close((uintptr_t)r);
    return 0;
}
// Puts another source on a reel, or another place in the same one, from which it keeps the last `keep` frames that are wanted. The
// work is left to the first who asks for a frame. A decoder is made only when the size of the frames changes.
void bf_gpu_clip_turn(uint64_t id, uint64_t source, uint32_t from, uint32_t keep) {
    Reel *r = (Reel *)(uintptr_t)id;
    Source *s = (Source *)(uintptr_t)source;
    lock_take(&r->lock);
    r->source = from < s->frames ? s : NULL;
    r->from = from;
    r->keep = keep < PLACES ? (int32_t)keep : PLACES;
    r->nkept = 0;
    r->turned = 1;
    r->bad = 0;
    lock_give(&r->lock);
}
// Gives back the card's memory. The reel stays, for another source.
void bf_gpu_clip_rest(uint64_t id) {
    Reel *r = (Reel *)(uintptr_t)id;
    lock_take(&r->lock);
    r->source = NULL;
    r->nkept = 0;
    if (gpu_context()) drop_decoder(r);
    lock_give(&r->lock);
}

// The decoder's finished frame. This waits until it is decoded.
static Out *finished(Reel *r, const Kept *k) {
    // The same frame can be asked for again and again, but a decoder hands it out only once at a time.
    for (int i = 0; i < OUTS; i++) if (r->outs[i].at && r->outs[i].frame == k->frame && r->outs[i].place == k->place) return &r->outs[i];
    Out *o = &r->outs[r->turn++ % OUTS];
    if (give_out(r, o)) return NULL;
    CUVIDPROCPARAMS how = {.progressive_frame = 1, .output_stream = r->stream};
    if (cuvidMapVideoFrame64(r->decoder, k->place, &o->at, &o->pitch, &how)) { o->at = 0; return NULL; }
    o->place = k->place;
    o->frame = k->frame;
    // Nobody has read it yet, but the decoder's own work on it must be over before it is given back.
    if (cuEventRecord(o->done, r->stream)) return NULL;
    // It and all that it leans on are through.
    for (int32_t i = 0; i < r->places; i++) if (damaged(r, i, 0)) return NULL;
    return o;
}
// The colours of a frame on a sheet of `g`. Gives the number of the picture.
static int32_t develop(Reel *r, Gpu *g, const Kept *k) {
    const Source *s = r->source;
    void *kernel = gpu_kernel(bf_clip_ptx, "bf_clip");
    Out *o = kernel ? finished(r, k) : NULL;
    if (!o) return UNFIT;
    uint32_t w = s->turn & 1 ? s->h : s->w, h = s->turn & 1 ? s->w : s->h, hd = s->hd, turn = s->turn;
    Dev to;
    int32_t number = gpu_shown(g, w, h, &to);
    if (number < 0) return FULL;
    void *args[] = {&to, &o->at, &w, &h, &o->pitch, &hd, &turn};
    if (cuLaunchKernel(kernel, (w + 15) / 16, (h + 15) / 16, 1, 16, 16, 1, 0, r->stream, args, NULL)) return UNFIT;
    // What the worker draws from now on comes after this.
    if (cuEventRecord(o->done, r->stream) || cuStreamWaitEvent(gpu_stream(g), o->done, 0)) return UNFIT;
    return number;
}
// Shows frame `n` of `source` in the frame that worker `gpu` draws, and reads on to frame `ahead`, so that the next worker finds its
// frame decoded. `soon` are frames that others will ask for. With 0 for a worker it only reads. Gives the number of the picture, or
// one of the reasons above.
int32_t bf_gpu_clip_show(uint64_t id, uint64_t source, uint64_t gpu, uint32_t n, uint32_t ahead, const uint32_t *soon, size_t count) {
    Reel *r = (Reel *)(uintptr_t)id;
    Gpu *g = gpu_of(gpu);
    if (gpu ? !g : !gpu_context()) return UNFIT;
    lock_take(&r->lock);
    const Source *s = r->source;
    int32_t out = !s || (uintptr_t)s != source || n >= s->frames || ahead >= s->frames ? GONE : 0;
    if (!out && r->turned) begin(r);
    if (!out) out = r->bad;
    if (!out) {
        r->wanted[n] = 1;
        for (size_t i = 0; i < count; i++) if (soon[i] < s->frames) r->wanted[soon[i]] = 1;
        out = reach(r, n);
        if (!out && g) out = develop(r, g, find(r, (int32_t)n));
        if (out == UNFIT) r->bad = UNFIT;
        if (out >= 0) reach(r, ahead);
    }
    lock_give(&r->lock);
    return out;
}
// Brings picture `number` of the frame that `gpu` draws into memory, for a layer that the processor has to draw.
int32_t bf_gpu_clip_fetch(uint64_t gpu, int32_t number, uint8_t *out, size_t n) {
    Gpu *g = gpu_of(gpu);
    uint32_t w = 0, h = 0;
    Dev at = g ? gpu_shown_at(g, number, &w, &h) : 0;
    return !at || n != (size_t)w * h * 4 || !ready() || cuMemcpyDtoHAsync_v2(out, at, n, gpu_stream(g)) || cuStreamSynchronize(gpu_stream(g));
}
