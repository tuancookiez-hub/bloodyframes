// Encodes frames where they were drawn, with the encoder on the NVIDIA card (NVENC). Functions are named bf_gpu_encoder_*.
//
// One `Encoder` belongs to a film. It has a few buffers on the card. Workers write finished frames into them, in any order.
// One thread hands them to the card in the order of the film and collects what comes out. A buffer is free again once its
// frame is encoded. The library is loaded at run time; without it, or with an older driver, opening fails and FFmpeg encodes.
#include "gpu.h"
#include <stdlib.h>
#include <string.h>
// Version 12.0 of the interface. It needs driver 522.25 on Windows or 520.56.06 on Linux, from October 2022, and AV1 a card
// that can encode it. Newer drivers accept older versions.
#include "nvEncodeAPI.h"

#ifdef _WIN32
#define LIBRARY "nvEncodeAPI64.dll"
#else
#define LIBRARY "libnvidia-encode.so.1"
#endif
// Frames the encoder may have besides those being drawn and those it holds back for B-frames.
#define SPARE 1
#define MOST 64

enum { H264, H265, AV1 };

// `users` are the frames in work that show it: a picture that stays the same is encoded from the same buffer again.
// `stamp` says which writing filled it, 0 for none.
typedef struct { Dev at; void *registered, *mapped; uint32_t users; uint64_t stamp; } Buffer;
typedef struct { uint64_t frame; uint32_t buffer; } Sent;
typedef struct {
    void *session;
    uint32_t codec, w, h, pitch, hd, delay, places;
    uint64_t stamps;
    Buffer buffers[MOST];
    void *outs[MOST];
    // Frames handed over, how many of them can be collected, and how many were.
    uint64_t added, ready, collected;
    Sent sent[MOST];
    uint32_t nsent;
    NV_ENC_LOCK_BITSTREAM packet;
} Encoder;

static NV_ENCODE_API_FUNCTION_LIST api;
static int state;  // 0: not tried, 1: ready, 2: not there

static int load(void) {
    void *lib = gpu_library(LIBRARY);
    if (!lib) return 0;
    NVENCSTATUS(NVENCAPI * newest)(uint32_t *) = (NVENCSTATUS(NVENCAPI *)(uint32_t *))gpu_symbol(lib, "NvEncodeAPIGetMaxSupportedVersion");
    NVENCSTATUS(NVENCAPI * create)(NV_ENCODE_API_FUNCTION_LIST *) = (NVENCSTATUS(NVENCAPI *)(NV_ENCODE_API_FUNCTION_LIST *))gpu_symbol(lib, "NvEncodeAPICreateInstance");
    uint32_t version = 0;
    if (!newest || !create || newest(&version) || version < (NVENCAPI_MAJOR_VERSION << 4 | NVENCAPI_MINOR_VERSION)) return 0;
    api.version = NV_ENCODE_API_FUNCTION_LIST_VER;
    return !create(&api);
}

static uint32_t common(uint32_t a, uint32_t b) { return b ? common(b, a % b) : a; }

// The settings FFmpeg gives h264_nvenc, hevc_nvenc and av1_nvenc when it is told no more than bitrate or quality and key frame
// distance: preset P4 for high quality, variable bitrate, and the preset's own B-frames. H.264 is in the Main profile as in FFmpeg up
// to version 8.
static int start(Encoder *e, uint32_t fps, uint32_t per, uint32_t bitrate, uint32_t quality, uint32_t gop) {
    const GUID codecs[] = {NV_ENC_CODEC_H264_GUID, NV_ENC_CODEC_HEVC_GUID, NV_ENC_CODEC_AV1_GUID};
    const GUID profiles[] = {NV_ENC_H264_PROFILE_MAIN_GUID, NV_ENC_HEVC_PROFILE_MAIN_GUID, NV_ENC_AV1_PROFILE_MAIN_GUID};
    NV_ENC_PRESET_CONFIG preset = {.version = NV_ENC_PRESET_CONFIG_VER, .presetCfg = {.version = NV_ENC_CONFIG_VER}};
    if (api.nvEncGetEncodePresetConfigEx(e->session, codecs[e->codec], NV_ENC_PRESET_P4_GUID, NV_ENC_TUNING_INFO_HIGH_QUALITY, &preset)) return 1;
    NV_ENC_CONFIG *c = &preset.presetCfg;
    c->version = NV_ENC_CONFIG_VER;
    c->profileGUID = profiles[e->codec];
    c->gopLength = gop;
    // Keyframes alone, or too close together for frames that lean on both.
    if (gop <= (uint32_t)c->frameIntervalP) c->frameIntervalP = gop == 1 ? 0 : 1;
    c->frameFieldMode = NV_ENC_PARAMS_FRAME_FIELD_MODE_FRAME;
    NV_ENC_RC_PARAMS *rc = &c->rcParams;
    rc->rateControlMode = NV_ENC_PARAMS_RC_VBR;
    rc->multiPass = NV_ENC_MULTI_PASS_DISABLED;
    if (quality) {
        // Every picture as good as the next, whatever that takes, up to a limit.
        rc->averageBitRate = rc->vbvBufferSize = 0;
        rc->maxBitRate = bitrate;
        rc->targetQuality = (uint8_t)(quality >> 8);
        rc->targetQualityLSB = (uint8_t)quality;
    } else {
        rc->averageBitRate = bitrate;
        // Two seconds.
        rc->vbvBufferSize = bitrate * 2;
    }
    rc->enableInitialRCQP = 1;
    rc->initialRCQP = (NV_ENC_QP){.qpInterP = 26, .qpInterB = 34, .qpIntra = 21};
    rc->cbQPIndexOffset = rc->crQPIndexOffset = 0;
    // As H.273 numbers them: BT.709, or the colour matrix of SMPTE 170M with the rest left open.
    uint32_t matrix = e->hd ? 1 : 6, others = e->hd ? 1 : 2;
    if (e->codec == AV1) {
        NV_ENC_CONFIG_AV1 *a = &c->encodeCodecConfig.av1Config;
        a->idrPeriod = gop;
        a->level = NV_ENC_LEVEL_AV1_AUTOSELECT;
        a->tier = NV_ENC_TIER_AV1_0;
        a->outputAnnexBFormat = a->enableTimingInfo = a->disableSeqHdr = 0;
        a->repeatSeqHdr = 1;
        a->chromaFormatIDC = 1;
        a->inputPixelBitDepthMinus8 = a->pixelBitDepthMinus8 = 0;
        a->numFwdRefs = a->numBwdRefs = NV_ENC_NUM_REF_FRAMES_AUTOSELECT;
        a->colorPrimaries = others;
        a->transferCharacteristics = others;
        a->matrixCoefficients = matrix;
        a->colorRange = 0;
    } else {
        NV_ENC_CONFIG_H264_VUI_PARAMETERS *vui;
        // The parameter sets go into the head of the file and not into the stream.
#define SHARED(x) \
    x->idrPeriod = gop, x->sliceMode = 3, x->sliceModeData = 1, x->disableSPSPPS = 1, x->repeatSPSPPS = 0, x->outputAUD = 0, x->outputPictureTimingSEI = 1, \
    x->level = NV_ENC_LEVEL_AUTOSELECT, x->chromaFormatIDC = 1, x->numRefL0 = x->numRefL1 = NV_ENC_NUM_REF_FRAMES_AUTOSELECT
        if (e->codec == H264) {
            NV_ENC_CONFIG_H264 *a = &c->encodeCodecConfig.h264Config;
            SHARED(a);
            vui = &a->h264VUIParameters;
            vui->bitstreamRestrictionFlag = 1;
        } else {
            NV_ENC_CONFIG_HEVC *a = &c->encodeCodecConfig.hevcConfig;
            SHARED(a);
            a->tier = NV_ENC_TIER_HEVC_MAIN;
            a->pixelBitDepthMinus8 = 0;
            vui = &a->hevcVUIParameters;
        }
        vui->videoSignalTypePresentFlag = vui->colourDescriptionPresentFlag = 1;
        vui->videoFullRangeFlag = 0;
        vui->colourPrimaries = others;
        vui->transferCharacteristics = others;
        vui->colourMatrix = matrix;
    }
    uint32_t k = e->codec == AV1 ? 1 : common(e->w, e->h);
    NV_ENC_INITIALIZE_PARAMS p = {.version = NV_ENC_INITIALIZE_PARAMS_VER, .encodeGUID = codecs[e->codec], .presetGUID = NV_ENC_PRESET_P4_GUID,
        .encodeWidth = e->w, .encodeHeight = e->h, .darWidth = e->w / k, .darHeight = e->h / k, .frameRateNum = fps, .frameRateDen = per,
        .enablePTD = 1, .encodeConfig = c, .tuningInfo = NV_ENC_TUNING_INFO_HIGH_QUALITY};
    e->delay = c->frameIntervalP > 1 ? (uint32_t)c->frameIntervalP - 1 : 0;
    return api.nvEncInitializeEncoder(e->session, &p) != NV_ENC_SUCCESS;
}

void bf_gpu_encoder_close(uint64_t id) {
    Encoder *e = (Encoder *)(uintptr_t)id;
    if (!e || !gpu_context()) return;
    if (e->session) {
        // What is still being encoded must end before its memory goes.
        NV_ENC_PIC_PARAMS end = {.version = NV_ENC_PIC_PARAMS_VER, .encodePicFlags = NV_ENC_PIC_FLAG_EOS};
        if (e->added > e->collected) api.nvEncEncodePicture(e->session, &end);
        for (uint32_t i = 0; i < e->places; i++) {
            Buffer *b = &e->buffers[i];
            if (b->mapped) api.nvEncUnmapInputResource(e->session, b->mapped);
            if (b->registered) api.nvEncUnregisterResource(e->session, b->registered);
            if (e->outs[i]) api.nvEncDestroyBitstreamBuffer(e->session, e->outs[i]);
        }
        api.nvEncDestroyEncoder(e->session);
    }
    for (uint32_t i = 0; i < e->places; i++) if (e->buffers[i].at) gpu_memory_free(e->buffers[i].at);
    free(e);
}

// `codec` is 0 for H.264, 1 for H.265 and 2 for AV1, and `hands` how many workers draw. `bitrate` is the average. With a `quality`, in
// steps of 1/256 and smaller for better, it is the most that may be used. 0 when it cannot be opened.
uint64_t bf_gpu_encoder_open(uint32_t codec, uint32_t w, uint32_t h, uint32_t fps, uint32_t per, uint32_t bitrate, uint32_t quality, uint32_t gop, uint32_t hd, uint32_t hands) {
    void *ctx = gpu_context();
    if (!ctx || codec > AV1 || !w || !h || w % 2 || h % 2 || !fps || !per || !gop || !bitrate || bitrate >= 1u << 31) return 0;
    gpu_lock();
    if (!state) state = load() ? 1 : 2;
    int there = state == 1;
    gpu_unlock();
    Encoder *e = there ? calloc(1, sizeof *e) : NULL;
    if (!e) return 0;
    e->codec = codec; e->w = w; e->h = h; e->hd = hd;
    e->pitch = (w + 63) & ~63u;
    NV_ENC_OPEN_ENCODE_SESSION_EX_PARAMS open = {.version = NV_ENC_OPEN_ENCODE_SESSION_EX_PARAMS_VER, .deviceType = NV_ENC_DEVICE_TYPE_CUDA, .device = ctx, .apiVersion = NVENCAPI_VERSION};
    if (api.nvEncOpenEncodeSessionEx(&open, &e->session)) e->session = NULL;
    int bad = !e->session || start(e, fps, per, bitrate, quality, gop);
    uint32_t want = hands + e->delay + SPARE;
    if (want > MOST) want = MOST;
    for (; !bad && e->places < want; e->places++) {
        Buffer *b = &e->buffers[e->places];
        NV_ENC_CREATE_BITSTREAM_BUFFER out = {.version = NV_ENC_CREATE_BITSTREAM_BUFFER_VER};
        b->at = gpu_memory((size_t)e->pitch * h * 3 / 2);
        NV_ENC_REGISTER_RESOURCE in = {.version = NV_ENC_REGISTER_RESOURCE_VER, .resourceType = NV_ENC_INPUT_RESOURCE_TYPE_CUDADEVICEPTR, .width = w, .height = h,
            .pitch = e->pitch, .resourceToRegister = (void *)(uintptr_t)b->at, .bufferFormat = NV_ENC_BUFFER_FORMAT_NV12, .bufferUsage = NV_ENC_INPUT_IMAGE};
        bad = !b->at || api.nvEncRegisterResource(e->session, &in);
        if (!bad) b->registered = in.registeredResource;
        bad = bad || api.nvEncCreateBitstreamBuffer(e->session, &out);
        if (!bad) e->outs[e->places] = out.bitstreamBuffer;
    }
    if (!bad) return (uintptr_t)e;
    bf_gpu_encoder_close((uintptr_t)e);
    return 0;
}

// How many frames may be in work at once. As long as there are no more, a buffer is always free.
uint32_t bf_gpu_encoder_places(uint64_t id) { return ((Encoder *)(uintptr_t)id)->places; }
// How many frames later than shown a frame may leave the encoder.
uint32_t bf_gpu_encoder_delay(uint64_t id) { return ((Encoder *)(uintptr_t)id)->delay; }
// The parameter sets of the film, as they would stand in the stream. Gives their length.
uint32_t bf_gpu_encoder_head(uint64_t id, uint8_t *out, size_t n) {
    Encoder *e = (Encoder *)(uintptr_t)id;
    uint32_t size = 0;
    NV_ENC_SEQUENCE_PARAM_PAYLOAD p = {.version = NV_ENC_SEQUENCE_PARAM_PAYLOAD_VER, .inBufferSize = (uint32_t)n, .spsppsBuffer = out, .outSPSPPSPayloadSize = &size};
    return !gpu_context() || api.nvEncGetSequenceParams(e->session, &p) ? 0 : size;
}

// A ticket names a buffer and what was written into it: the stamp and, in the lowest byte, the number of the buffer.
static uint64_t ticket_of(Encoder *e, uint32_t i) { return e->buffers[i].stamp << 8 | i; }
// The free buffer that was filled longest ago. MOST when there is none.
static uint32_t borrow(Encoder *e) {
    uint32_t best = MOST;
    gpu_lock();
    for (uint32_t i = 0; i < e->places; i++) if (!e->buffers[i].users && (best == MOST || e->buffers[i].stamp < e->buffers[best].stamp)) best = i;
    if (best < MOST) { e->buffers[best].users = 1; e->buffers[best].stamp = ++e->stamps; }
    gpu_unlock();
    return best;
}
static void give_back(Encoder *e, uint32_t i) {
    gpu_lock();
    Buffer *b = &e->buffers[i];
    void *mapped = b->mapped;
    int last = b->users == 1;
    if (last) b->mapped = NULL; else b->users--;
    gpu_unlock();
    if (!last) return;
    // Nobody may write to it before the encoder has let go of it.
    if (mapped) api.nvEncUnmapInputResource(e->session, mapped);
    gpu_lock();
    b->users--;
    gpu_unlock();
}
static uint64_t filled(Encoder *e, uint32_t i, int bad) {
    if (!bad) return ticket_of(e, i);
    gpu_lock();
    e->buffers[i].stamp = 0;
    gpu_unlock();
    give_back(e, i);
    return 0;
}

// These give a ticket, or 0 when it failed. The first ends a frame of worker `gpu` that lies on sheet `slot`.
uint64_t bf_gpu_encoder_fill(uint64_t id, uint64_t gpu, int32_t slot) {
    Encoder *e = (Encoder *)(uintptr_t)id;
    Gpu *g = gpu_of(gpu);
    uint32_t i = g ? borrow(e) : MOST;
    return i == MOST ? 0 : filled(e, i, gpu_nv12(g, slot, e->buffers[i].at, e->w, e->h, e->pitch, e->hd));
}
// A frame the processor drew, in planar 4:2:0.
uint64_t bf_gpu_encoder_lift(uint64_t id, const uint8_t *yuv, size_t n) {
    Encoder *e = (Encoder *)(uintptr_t)id;
    size_t ys = (size_t)e->w * e->h, cw = e->w / 2, ch = e->h / 2, bytes = (size_t)e->pitch * e->h * 3 / 2;
    uint8_t *rows = n >= ys * 3 / 2 && gpu_context() ? malloc(bytes) : NULL;
    uint32_t i = rows ? borrow(e) : MOST;
    if (i < MOST) {
        for (size_t y = 0; y < e->h; y++) memcpy(rows + y * e->pitch, yuv + y * e->w, e->w);
        for (size_t y = 0; y < ch; y++) {
            const uint8_t *u = yuv + ys + y * cw, *v = u + ch * cw;
            uint8_t *to = rows + (e->h + y) * e->pitch;
            for (size_t x = 0; x < cw; x++) { to[x * 2] = u[x]; to[x * 2 + 1] = v[x]; }
        }
    }
    uint64_t ticket = i == MOST ? 0 : filled(e, i, gpu_write(e->buffers[i].at, rows, bytes));
    free(rows);
    return ticket;
}
// Takes the frame of a ticket once more, if nothing else was written there since. 1 when it is still there.
int32_t bf_gpu_encoder_again(uint64_t id, uint64_t ticket) {
    Encoder *e = (Encoder *)(uintptr_t)id;
    Buffer *b = &e->buffers[(ticket & 255) % MOST];
    gpu_lock();
    int same = ticket && b->stamp == ticket >> 8;
    if (same) b->users++;
    gpu_unlock();
    return same;
}

// The following belong to one thread. Hands over the next frame of the film. 0 when it went well.
int32_t bf_gpu_encoder_add(uint64_t id, uint64_t ticket) {
    Encoder *e = (Encoder *)(uintptr_t)id;
    uint32_t i = (uint32_t)(ticket & 255);
    if (!ticket || i >= e->places || e->nsent == MOST || !gpu_context()) return 1;
    Buffer *b = &e->buffers[i];
    // Holding a user, it is not unmapped by anyone else.
    if (!b->mapped) {
        NV_ENC_MAP_INPUT_RESOURCE map = {.version = NV_ENC_MAP_INPUT_RESOURCE_VER, .registeredResource = b->registered};
        if (api.nvEncMapInputResource(e->session, &map)) return 1;
        b->mapped = map.mappedResource;
    }
    NV_ENC_PIC_PARAMS p = {.version = NV_ENC_PIC_PARAMS_VER, .inputWidth = e->w, .inputHeight = e->h, .inputPitch = e->pitch, .inputBuffer = b->mapped,
        .bufferFmt = NV_ENC_BUFFER_FORMAT_NV12, .outputBitstream = e->outs[e->added % e->places], .pictureStruct = NV_ENC_PIC_STRUCT_FRAME,
        .frameIdx = (uint32_t)e->added, .inputTimeStamp = e->added};
    if (e->codec == H264) { p.codecPicParams.h264PicParams.sliceMode = 3; p.codecPicParams.h264PicParams.sliceModeData = 1; }
    if (e->codec == H265) { p.codecPicParams.hevcPicParams.sliceMode = 3; p.codecPicParams.hevcPicParams.sliceModeData = 1; }
    NVENCSTATUS went = api.nvEncEncodePicture(e->session, &p);
    if (went && went != NV_ENC_ERR_NEED_MORE_INPUT) return 1;
    e->sent[e->nsent++] = (Sent){e->added++, i};
    // With B-frames nothing comes out until the frame they lean on is there as well.
    if (!went) e->ready = e->added;
    return 0;
}
// Says that there are no more frames, so that all others can be collected.
int32_t bf_gpu_encoder_end(uint64_t id) {
    Encoder *e = (Encoder *)(uintptr_t)id;
    NV_ENC_PIC_PARAMS end = {.version = NV_ENC_PIC_PARAMS_VER, .encodePicFlags = NV_ENC_PIC_FLAG_EOS};
    if (!gpu_context() || api.nvEncEncodePicture(e->session, &end)) return 1;
    e->ready = e->added;
    return 0;
}
// Frames that will come out without another one being added.
uint32_t bf_gpu_encoder_ready(uint64_t id) { Encoder *e = (Encoder *)(uintptr_t)id; return (uint32_t)(e->ready - e->collected); }
// Waits for the next encoded frame. `about` gets its length, its place in the film, and 1 when it is a key frame.
// `bf_gpu_encoder_take` must follow.
int32_t bf_gpu_encoder_wait(uint64_t id, uint64_t *about, size_t n) {
    Encoder *e = (Encoder *)(uintptr_t)id;
    if (n < 3 || e->ready == e->collected || !gpu_context()) return 1;
    e->packet = (NV_ENC_LOCK_BITSTREAM){.version = NV_ENC_LOCK_BITSTREAM_VER, .outputBitstream = e->outs[e->collected % e->places]};
    if (api.nvEncLockBitstream(e->session, &e->packet)) return 1;
    about[0] = e->packet.bitstreamSizeInBytes;
    about[1] = e->packet.outputTimeStamp;
    about[2] = e->packet.pictureType == NV_ENC_PIC_TYPE_IDR;
    return 0;
}
// Copies the encoded frame and frees its buffer.
int32_t bf_gpu_encoder_take(uint64_t id, uint8_t *out, size_t n) {
    Encoder *e = (Encoder *)(uintptr_t)id;
    int bad = n < e->packet.bitstreamSizeInBytes;
    if (!bad) memcpy(out, e->packet.bitstreamBufferPtr, e->packet.bitstreamSizeInBytes);
    if (api.nvEncUnlockBitstream(e->session, e->packet.outputBitstream)) return 1;
    e->collected++;
    for (uint32_t i = 0; i < e->nsent; i++) {
        if (e->sent[i].frame != e->packet.outputTimeStamp) continue;
        uint32_t buffer = e->sent[i].buffer;
        e->sent[i] = e->sent[--e->nsent];
        give_back(e, buffer);
        return bad;
    }
    return 1;
}
