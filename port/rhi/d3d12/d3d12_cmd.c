/* d3d12_cmd.c: frames, command lists, submission, barriers, render passes,
 * draws, copies and readback for the D3D12 backend. */
#include "d3d12_internal.h"
#include "../rhi_bind_cache.h"
#include <assert.h>
#include <stdlib.h>
#include <string.h>

/* DxCmdList.known: the bind cache's state the list holds (d3d12_internal.h) */
#define DX_KNOW_VIEWPORT 1u
#define DX_KNOW_SCISSOR 2u
#define DX_KNOW_INDEX 4u
#define DX_KNOW_STENCIL 8u
#define DX_KNOW_BLEND_CONSTANT 16u

/* ------------------------------------------------------------------ fence */
uint64_t dx_signal(void)
{
    uint64_t v = ++g_dx.fenceValue;
    DX_CHECK(ID3D12CommandQueue_Signal(g_dx.queue, g_dx.fence, v));
    return v;
}

void dx_wait_fence(uint64_t value)
{
    if (value == 0 || !g_dx.fence || g_dx.deviceLost) {
        return;
    }
    if (ID3D12Fence_GetCompletedValue(g_dx.fence) >= value) {
        return;
    }
    if (DX_CHECK(ID3D12Fence_SetEventOnCompletion(g_dx.fence, value, g_dx.fenceEvent))) {
        const uint64_t t0 = dx_now_ns();
        WaitForSingleObject(g_dx.fenceEvent, INFINITE);
        g_dx.fenceWaitNs += dx_now_ns() - t0; /* RhiStats */
        g_dx.fenceWaits++;
    }
}

void dx_transition(ID3D12GraphicsCommandList *cl, ID3D12Resource *res, uint32_t before,
                   uint32_t after)
{
    D3D12_RESOURCE_BARRIER b;
    memset(&b, 0, sizeof(b));
    b.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
    b.Transition.pResource = res;
    b.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
    b.Transition.StateBefore = (D3D12_RESOURCE_STATES)before;
    b.Transition.StateAfter = (D3D12_RESOURCE_STATES)after;
    ID3D12GraphicsCommandList_ResourceBarrier(cl, 1, &b);
    g_dx.counts.barriers++;
}

/* -------------------------------------------------------------- timestamps
 * One timestamp query heap and one readback buffer per frame slot, the
 * Vulkan pools' size (RHI_MAX_TIMESTAMPS).  rhi_cmd_write_timestamp is an
 * EndQuery; the list that wrote them resolves them into the slot's
 * readback buffer as it closes (dx_resolve_timestamps); the slot's recycle
 * reads them once its fence has passed (dx_collect_timestamps), when the
 * slot comes round again RHI_FRAMES_IN_FLIGHT frames later, like Vulkan's,
 * so a slot is never read while the GPU can still write it.  Ticks are
 * converted with the queue's GetTimestampFrequency. */
static void dx_timestamps_release_all(void)
{
    for (uint32_t i = 0; i < RHI_FRAMES_IN_FLIGHT; i++) {
        dx_timestamps_release(&g_dx.frames[i]);
    }
    g_dx.timestamps = false;
}

void dx_timestamps_release(DxFrame *f)
{
    if (f->tsRead && f->tsMapped) {
        ID3D12Resource_Unmap(f->tsRead, 0, NULL);
    }
    f->tsMapped = NULL;
    DX_RELEASE(f->tsRead);
    DX_RELEASE(f->tsHeap);
    memset(f->tsWritten, 0, sizeof(f->tsWritten));
}

static void dx_timestamps_init(void)
{
    UINT64 freq = 0;
    g_dx.timestamps = false;
    g_dx.tsFreq = 0;
    g_dx.tsCount = 0;
    memset(g_dx.tsResult, 0, sizeof(g_dx.tsResult));
    /* ICO_DX_FAKE_NO_TIMESTAMPS=1 (set, not empty, not "0", as
       ICO_DX_FAKE_NO_DST) */
    const char *noTs = getenv("ICO_DX_FAKE_NO_TIMESTAMPS");
    if (noTs && noTs[0] && noTs[0] != '0') {
        DX_LOG("GPU timestamps: off (ICO_DX_FAKE_NO_TIMESTAMPS)");
        return;
    }
    HRESULT hr = ID3D12CommandQueue_GetTimestampFrequency(g_dx.queue, &freq);
    if (FAILED(hr) || freq == 0) {
        DX_LOG("GPU timestamps: off (the queue reports no timestamp frequency, hr 0x%08x)",
               (unsigned)hr);
        return;
    }
    for (uint32_t i = 0; i < RHI_FRAMES_IN_FLIGHT; i++) {
        DxFrame *f = &g_dx.frames[i];
        D3D12_QUERY_HEAP_DESC qd;
        memset(&qd, 0, sizeof(qd));
        qd.Type = D3D12_QUERY_HEAP_TYPE_TIMESTAMP;
        qd.Count = RHI_MAX_TIMESTAMPS;
        hr = ID3D12Device_CreateQueryHeap(g_dx.device, &qd, &IID_ID3D12QueryHeap,
                                          (void **)&f->tsHeap);
        if (FAILED(hr)) {
            f->tsHeap = NULL;
            DX_LOG("GPU timestamps: off (CreateQueryHeap failed, hr 0x%08x)", (unsigned)hr);
            dx_timestamps_release_all();
            return;
        }
        D3D12_HEAP_PROPERTIES hp;
        memset(&hp, 0, sizeof(hp));
        hp.Type = D3D12_HEAP_TYPE_READBACK;
        D3D12_RESOURCE_DESC rd;
        memset(&rd, 0, sizeof(rd));
        rd.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
        rd.Width = RHI_MAX_TIMESTAMPS * sizeof(uint64_t);
        rd.Height = 1;
        rd.DepthOrArraySize = 1;
        rd.MipLevels = 1;
        rd.Format = DXGI_FORMAT_UNKNOWN;
        rd.SampleDesc.Count = 1;
        rd.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
        hr = ID3D12Device_CreateCommittedResource(g_dx.device, &hp, D3D12_HEAP_FLAG_NONE, &rd,
                                                  D3D12_RESOURCE_STATE_COPY_DEST, NULL,
                                                  &IID_ID3D12Resource, (void **)&f->tsRead);
        void *mapped = NULL;
        if (FAILED(hr)) {
            f->tsRead = NULL;
            DX_LOG("GPU timestamps: off (the readback buffer failed, hr 0x%08x)", (unsigned)hr);
            dx_timestamps_release_all();
            return;
        }
        hr = ID3D12Resource_Map(f->tsRead, 0, NULL, &mapped);
        if (FAILED(hr) || !mapped) {
            DX_LOG("GPU timestamps: off (mapping the readback buffer failed, hr 0x%08x)",
                   (unsigned)hr);
            dx_timestamps_release_all();
            return;
        }
        f->tsMapped = (const uint64_t *)mapped;
    }
    g_dx.tsFreq = freq;
    g_dx.timestamps = true;
    DX_LOG("GPU timestamps: on (%llu Hz, %u per frame slot)", (unsigned long long)freq,
           (unsigned)RHI_MAX_TIMESTAMPS);
}

void rhi_cmd_write_timestamp(RhiCommandList cl, uint32_t index)
{
    DxCmdList *c = dx_get_cmd(cl);
    DxFrame *f = dx_cur_frame();
    /* the barrier flag (Vulkan's held-back image barriers) has no meaning here */
    index &= ~(RHI_TIMESTAMP_KEEP_BARRIERS | RHI_TIMESTAMP_ISSUE_TIME); /* no busy clock here */
    if (!c || !g_dx.timestamps || !f->tsHeap || !c->recording || index >= RHI_MAX_TIMESTAMPS ||
        rhi_ts_has(f->tsWritten, index) || rhi_ts_has(c->tsMask, index)) {
        return;
    }
    /* a stamp is written once a frame, in one list: not in a second one */
    for (uint32_t j = 0; j < f->listCount; j++) {
        if (rhi_ts_has(f->lists[j].tsMask, index)) {
            return;
        }
    }
    ID3D12GraphicsCommandList_EndQuery(c->cl, f->tsHeap, D3D12_QUERY_TYPE_TIMESTAMP, index);
    rhi_ts_add(c->tsMask, index);
}

/* The list's stamps into the slot's readback buffer, in runs of
 * consecutive indices, before the list closes. */
static void dx_resolve_timestamps(DxCmdList *c)
{
    DxFrame *f = dx_cur_frame();
    const uint32_t *m = c->tsMask;
    if (!f->tsHeap || !f->tsRead) {
        return;
    }
    for (uint32_t i = 0; i < RHI_MAX_TIMESTAMPS;) {
        if (!rhi_ts_has(m, i)) {
            i++;
            continue;
        }
        uint32_t n = 0;
        while (i + n < RHI_MAX_TIMESTAMPS && rhi_ts_has(m, i + n)) {
            n++;
        }
        ID3D12GraphicsCommandList_ResolveQueryData(c->cl, f->tsHeap, D3D12_QUERY_TYPE_TIMESTAMP, i,
                                                   n, f->tsRead, (UINT64)i * sizeof(uint64_t));
        i += n;
    }
}

/* The slot just recycled (its fence waited for): its stamps into
 * g_dx.tsResult, as ns; rhi_read_timestamps hands them back.  Nothing is
 * read from a slot whose fence did not complete (a lost device). */
static void dx_collect_timestamps(DxFrame *f)
{
    g_dx.tsCount = 0;
    memset(g_dx.tsResult, 0, sizeof(g_dx.tsResult));
    uint32_t m[RHI_TIMESTAMP_WORDS];
    uint32_t any = 0;
    for (uint32_t w = 0; w < RHI_TIMESTAMP_WORDS; w++) {
        m[w] = f->tsWritten[w];
        any |= m[w];
    }
    memset(f->tsWritten, 0, sizeof(f->tsWritten));
    if (!any || !g_dx.timestamps || !f->tsMapped || g_dx.deviceLost || !g_dx.fence ||
        ID3D12Fence_GetCompletedValue(g_dx.fence) < f->fenceValue) {
        return;
    }
    const uint64_t freq = g_dx.tsFreq;
    for (uint32_t i = 0; i < RHI_MAX_TIMESTAMPS; i++) {
        if (rhi_ts_has(m, i)) {
            const uint64_t t = f->tsMapped[i];
            if (t) {
                g_dx.tsResult[i] = t / freq * 1000000000ull + t % freq * 1000000000ull / freq;
                g_dx.tsCount = i + 1;
            }
        }
    }
}

bool rhi_timestamps_supported(void)
{
    return g_dx.timestamps;
}

uint32_t rhi_read_timestamps(uint64_t *ns, uint32_t max)
{
    if (!ns || !g_dx.timestamps) {
        return 0;
    }
    const uint32_t n = g_dx.tsCount < max ? g_dx.tsCount : max;
    memcpy(ns, g_dx.tsResult, (size_t)n * sizeof(uint64_t));
    return n;
}

/* no busy clock (rhi.h): a command list goes to the queue whole at rhi_submit */
uint32_t rhi_read_timestamps_busy(uint64_t *ns, uint32_t max)
{
    (void)ns;
    (void)max;
    return 0;
}

/* no slot clock here (rhi.h rhi_read_timestamp_clock: Vulkan's) */
bool rhi_read_timestamp_clock(RhiTimestampClock *out)
{
    memset(out, 0, sizeof(*out));
    return false;
}

/* ------------------------------------------------------- occlusion queries
 * Not supported here (rhi.h rhi_cmd_begin_occlusion: the replay tool's
 * measurement is Vulkan's); an occlusion query heap (D3D12_QUERY_HEAP_TYPE_OCCLUSION, BeginQuery/EndQuery of D3D12_QUERY_TYPE_OCCLUSION) resolved into the slot's readback buffer as the timestamps are would be the form. */
bool rhi_occlusion_supported(void)
{
    return false;
}

bool rhi_occlusion_prepare(uint32_t count)
{
    (void)count;
    return false;
}

void rhi_cmd_begin_occlusion(RhiCommandList cl, uint32_t index)
{
    (void)cl;
    (void)index;
}

void rhi_cmd_end_occlusion(RhiCommandList cl, uint32_t index)
{
    (void)cl;
    (void)index;
}

uint32_t rhi_read_occlusion(uint64_t *samples, uint32_t max)
{
    (void)samples;
    (void)max;
    return 0;
}

/* ------------------------------------------------------------------ frames */
static bool dx_new_list(ID3D12CommandAllocator **alloc, ID3D12GraphicsCommandList **cl)
{
    if (!DX_CHECK(ID3D12Device_CreateCommandAllocator(g_dx.device, D3D12_COMMAND_LIST_TYPE_DIRECT,
                                                      &IID_ID3D12CommandAllocator,
                                                      (void **)alloc)) ||
        !DX_CHECK(ID3D12Device_CreateCommandList(g_dx.device, 0, D3D12_COMMAND_LIST_TYPE_DIRECT,
                                                 *alloc, NULL, &IID_ID3D12GraphicsCommandList,
                                                 (void **)cl))) {
        return false;
    }
    /* created open; closed until rhi_begin_commands resets it */
    return DX_CHECK(ID3D12GraphicsCommandList_Close(*cl));
}

bool dx_frames_init(void)
{
    for (uint32_t i = 0; i < RHI_FRAMES_IN_FLIGHT; i++) {
        DxFrame *f = &g_dx.frames[i];
        for (uint32_t j = 0; j < DX_MAX_CMD_LISTS; j++) {
            if (!dx_new_list(&f->lists[j].alloc, &f->lists[j].cl)) {
                return false;
            }
        }
        d3dp_ring_init(&f->resRing, DX_RES_HEAP_SIZE, 0, RHI_FRAMES_IN_FLIGHT, i);
        d3dp_ring_init(&f->smpRing, DX_SMP_HEAP_SIZE, DX_SMP_RESERVED, RHI_FRAMES_IN_FLIGHT, i);
    }
    g_dx.frameIndex = 0;
    dx_timestamps_init();
    return dx_new_list(&g_dx.oneShotAlloc, &g_dx.oneShotList);
}

void dx_frames_shutdown(void)
{
    for (uint32_t i = 0; i < RHI_FRAMES_IN_FLIGHT; i++) {
        DxFrame *f = &g_dx.frames[i];
        dx_destroy_garbage(f);
        free(f->garbage);
        free(f->groups);
        dx_timestamps_release(f);
        for (uint32_t j = 0; j < DX_MAX_CMD_LISTS; j++) {
            DX_RELEASE(f->lists[j].cl);
            DX_RELEASE(f->lists[j].alloc);
        }
        memset(f, 0, sizeof(*f));
    }
    DX_RELEASE(g_dx.oneShotList);
    DX_RELEASE(g_dx.oneShotAlloc);
}

/* Recycles a frame slot once the GPU is done with it. */
static void dx_recycle_frame(DxFrame *f)
{
    dx_wait_fence(f->fenceValue);
    dx_collect_timestamps(f);
    dx_destroy_garbage(f);
    for (uint32_t j = 0; j < f->listCount; j++) {
        DX_CHECK(ID3D12CommandAllocator_Reset(f->lists[j].alloc));
    }
    for (uint32_t j = 0; j < DX_MAX_CMD_LISTS; j++) {
        DxCmdList *c = &f->lists[j];
        ID3D12CommandAllocator *a = c->alloc;
        ID3D12GraphicsCommandList *l = c->cl;
        memset(c, 0, sizeof(*c));
        c->alloc = a;
        c->cl = l;
    }
    f->listCount = 0;
    f->groupCount = 0;
    d3dp_ring_reset(&f->resRing);
    d3dp_ring_reset(&f->smpRing);
    for (uint32_t j = 0; j < f->deadSamplerCount; j++) {
        d3dp_pool_release(&g_dx.samplers, f->deadSamplers[j]);
    }
    f->deadSamplerCount = 0;
    memset(f->nullGroups, 0, sizeof(f->nullGroups));
}

void rhi_wait_frame(void)
{
    g_dx.frameIndex++;
    dx_recycle_frame(dx_cur_frame());
}

uint32_t rhi_frame_slot(void)
{
    return (uint32_t)(g_dx.frameIndex % RHI_FRAMES_IN_FLIGHT);
}

bool rhi_commands_left(void)
{
    return true; /* no list limit a slot on this backend */
}

void rhi_wait_idle(void)
{
    g_dx.counts.waitIdles++;
    dx_wait_fence(dx_signal());
    /* a removed device completes every fence at once: its reason, noted
     * and reported like any other loss (the loss bisect waits here after
     * each replay, rd_dump.c rd_loss_bisect) */
    if (!g_dx.deviceLost && g_dx.device) {
        DX_CHECK(ID3D12Device_GetDeviceRemovedReason(g_dx.device));
    }
    /* The other slots' garbage is now safe to destroy; the current frame's
     * is not (a list recorded but not submitted may still use it). */
    for (uint32_t i = 0; i < RHI_FRAMES_IN_FLIGHT; i++) {
        if (&g_dx.frames[i] != dx_cur_frame()) {
            dx_destroy_garbage(&g_dx.frames[i]);
        }
    }
    dx_drain_messages();
}

void rhi_collect_garbage_now(void)
{
    rhi_wait_idle();
    dx_destroy_garbage(dx_cur_frame());
}

/* ---------------------------------------------------------- command lists
 * Handle id: (frame tag << 20) | (list index + 1).  Each list has its own
 * allocator, so several can be recorded at once within a frame. */
DxCmdList *dx_get_cmd(RhiCommandList cl)
{
    DxFrame *f = dx_cur_frame();
    uint32_t idx = cl.id & D3DP_INDEX_MASK;
    if (idx == 0 || idx > f->listCount ||
        (cl.id >> D3DP_GEN_SHIFT) != (uint32_t)(g_dx.frameIndex & D3DP_GEN_MASK)) {
        return NULL;
    }
    return &f->lists[idx - 1];
}

static void dx_bind_heaps(ID3D12GraphicsCommandList *cl)
{
    ID3D12DescriptorHeap *heaps[2] = {g_dx.resHeap, g_dx.smpHeap};
    ID3D12GraphicsCommandList_SetDescriptorHeaps(cl, 2, heaps);
}

RhiCommandList rhi_begin_commands(void)
{
    RhiCommandList out = {0};
    DxFrame *f = dx_cur_frame();
    if (f->listCount == DX_MAX_CMD_LISTS) {
        DX_LOG("more than %d command lists in one frame", DX_MAX_CMD_LISTS);
        return out;
    }
    DxCmdList *c = &f->lists[f->listCount];
    if (!DX_CHECK(ID3D12GraphicsCommandList_Reset(c->cl, c->alloc, NULL))) {
        return out;
    }
    dx_bind_heaps(c->cl);
    c->recording = true;
    c->externalOpen = false;
    /* the bind cache starts empty (Reset cleared the list's state; the
     * slot's recycle zeroed the cache too) */
    c->pipeline = NULL;
    c->pipelineId = 0;
    c->known = 0;
    c->serial = ++g_dx.listSerial;
    c->topoSet = D3D_PRIMITIVE_TOPOLOGY_UNDEFINED;
    f->listCount++;
    out.id = ((uint32_t)(g_dx.frameIndex & D3DP_GEN_MASK) << D3DP_GEN_SHIFT) | f->listCount;
    return out;
}

void rhi_end_commands(RhiCommandList cl)
{
    DxCmdList *c = dx_get_cmd(cl);
    if (!c || !c->recording) {
        return;
    }
    if (c->inPass) {
        DX_LOG("rhi_end_commands inside a render pass");
        c->inPass = false;
    }
    /* a list whose Close failed is invalid: executing it is an error of
     * its own (and removes the device on some drivers); rhi_submit skips it */
    dx_resolve_timestamps(c);
    c->closeFailed = !DX_CHECK(ID3D12GraphicsCommandList_Close(c->cl));
    c->recording = false;
}

void rhi_submit(RhiCommandList cl)
{
    DxCmdList *c = dx_get_cmd(cl);
    if (!c || c->submitted) {
        return;
    }
    if (c->recording) {
        rhi_end_commands(cl);
    }
    c->submitted = true;
    if (c->closeFailed || g_dx.deviceLost) {
        if (c->closeFailed && !g_dx.deviceLost) {
            DX_LOG("rhi_submit: the list did not close; its commands are dropped");
        }
    } else {
        ID3D12CommandList *lists[1] = {(ID3D12CommandList *)c->cl};
        ID3D12CommandQueue_ExecuteCommandLists(g_dx.queue, 1, lists);
        g_dx.counts.submits++;
        /* resolved by the list, read at the slot's recycle */
        for (uint32_t w = 0; w < RHI_TIMESTAMP_WORDS; w++) {
            dx_cur_frame()->tsWritten[w] |= c->tsMask[w];
        }
    }
    dx_cur_frame()->fenceValue = dx_signal();
    dx_note_submit(dx_cur_frame()->fenceValue);
    dx_drain_messages();
}

void dx_note_submit(uint64_t value)
{
    const uint32_t i = g_dx.submitCount++ % DX_SUBMIT_HISTORY;
    g_dx.submits[i].value = value;
    g_dx.submits[i].replay = g_dx.tagReplay;
    g_dx.submits[i].frame = g_dx.tagFrame;
}

void rhi_set_submit_tag(uint32_t replay, uint32_t frame)
{
    g_dx.tagReplay = replay;
    g_dx.tagFrame = frame;
}

/* the second-source guard (rhi.h): the OpenGL backend's alone */
int rhi_guard_dual_no_depth(int level)
{
    (void)level;
    return 0;
}

/* the copy out's route (rhi.h): the OpenGL backend's alone */
int rhi_copy_out_route(int route)
{
    (void)route;
    return 0;
}

/* not tracked on Direct3D 12 (rhi.h): a hung device there is found by the
 * driver's own timeout (DXGI_ERROR_DEVICE_HUNG, a loss) */
bool rhi_gpu_progress(RhiGpuProgress *out)
{
    memset(out, 0, sizeof(*out));
    return false;
}

/* ---------------------------------------------------------------- barriers */
void rhi_cmd_barrier(RhiCommandList cl, const RhiTextureBarrier *barriers, uint32_t count)
{
    DxCmdList *c = dx_get_cmd(cl);
    if (!c) {
        return;
    }
    D3D12_RESOURCE_BARRIER rb[16];
    uint32_t n = 0;
    for (uint32_t i = 0; i < count; i++) {
        DxTexture *t = dx_get_texture(barriers[i].texture);
        if (!t || barriers[i].before >= RHI_STATE_COUNT || barriers[i].after >= RHI_STATE_COUNT) {
            DX_LOG("rhi_cmd_barrier: invalid barrier %u", i);
            continue;
        }
        uint32_t b = 0, a = 0;
        bool mismatch = false;
        bool emit = d3dp_plan_texture_barrier(barriers[i].before, barriers[i].after,
                                              dx_formatMap[t->rhiFormat].depth, &t->state, &b, &a,
                                              &mismatch);
        if (mismatch) {
            DX_LOG("rhi_cmd_barrier: texture %08x: before state %d does not match the tracked "
                   "state 0x%x; using the caller's",
                   barriers[i].texture.id, (int)barriers[i].before, (unsigned)b);
        }
        d3dp_copy_mark_barrier(&t->copySerial);
        if (!emit) {
            continue;
        }
        if (n == 16) {
            ID3D12GraphicsCommandList_ResourceBarrier(c->cl, n, rb);
            g_dx.counts.barriers++;
            n = 0;
        }
        memset(&rb[n], 0, sizeof(rb[n]));
        rb[n].Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
        rb[n].Transition.pResource = t->res;
        rb[n].Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
        rb[n].Transition.StateBefore = (D3D12_RESOURCE_STATES)b;
        rb[n].Transition.StateAfter = (D3D12_RESOURCE_STATES)a;
        n++;
    }
    if (n) {
        ID3D12GraphicsCommandList_ResourceBarrier(c->cl, n, rb);
        g_dx.counts.barriers++;
    }
}

/* ------------------------------------------------------------ render passes
 * D3D12 orders render target and depth writes of successive draws and
 * clears in one state, so a pass after a pass on one target needs nothing
 * (the Vulkan backend's global barrier has no counterpart here). */
/* A pass larger than an attachment draws past it (the viewport and
 * scissor the pass sets are its size): logged once with the sizes, an
 * assert in the debug build, and the defaults clamped to the smallest
 * attachment, as on Vulkan (vk_cmd.c vkr_pass_area_fits). */
static void dx_pass_area_check(uint32_t *w, uint32_t *h, const RhiRenderPassDesc *pass,
                               const DxTexture *depth)
{
    uint32_t mw = *w, mh = *h;
    for (uint32_t i = 0; i < pass->colorCount; i++) {
        const DxTexture *t = dx_get_texture(pass->color[i].texture);
        if (t) {
            mw = t->width < mw ? t->width : mw;
            mh = t->height < mh ? t->height : mh;
        }
    }
    if (depth) {
        mw = depth->width < mw ? depth->width : mw;
        mh = depth->height < mh ? depth->height : mh;
    }
    if (mw == *w && mh == *h) {
        return;
    }
    if (g_dx.passAreaBad++ == 0) {
        DX_LOG("render pass %ux%u is larger than an attachment (depth %ux%u): drawn at %ux%u "
               "(reported once)",
               *w, *h, depth ? depth->width : 0u, depth ? depth->height : 0u, mw, mh);
    }
#ifdef ICO_RHI_DEBUG_DEFAULT
    assert(!"render pass larger than an attachment");
#endif
    *w = mw;
    *h = mh;
}

void rhi_cmd_begin_render_pass(RhiCommandList cl, const RhiRenderPassDesc *pass)
{
    /* pass->area (rhi.h RhiRenderPassDesc) is ignored: D3D12 has no render pass objects here and no tiles to spare; the
     * pass covers its whole size, and the caller's draws lie inside the
     * area anyway (a tile-based GPU's saving, Vulkan only) */
    DxCmdList *c = dx_get_cmd(cl);
    if (!c || !pass || pass->colorCount > RHI_MAX_COLOR_TARGETS) {
        return;
    }
    D3D12_CPU_DESCRIPTOR_HANDLE rtv[RHI_MAX_COLOR_TARGETS];
    for (uint32_t i = 0; i < pass->colorCount; i++) {
        DxTexture *t = dx_get_texture(pass->color[i].texture);
        if (!t || !t->rtv) {
            DX_LOG("render pass: invalid colour target %u", i);
            return;
        }
        rtv[i] = dx_cpu(g_dx.rtvCpu, g_dx.rtvInc, t->rtv - 1u);
    }
    D3D12_CPU_DESCRIPTOR_HANDLE dsv = {0};
    DxTexture *dt = NULL;
    if (pass->depth.texture.id) {
        dt = dx_get_texture(pass->depth.texture);
        if (!dt || !dt->dsv) {
            DX_LOG("render pass: invalid depth target");
            return;
        }
        dsv = dx_cpu(g_dx.dsvCpu, g_dx.dsvInc,
                     (pass->depth.readOnlyDepth ? dt->dsvRO : dt->dsv) - 1u);
    }
    /* the store ops (store, stencilStore) are ignored: without render pass
     * objects D3D12 keeps both aspects, which DONT_CARE allows */
    ID3D12GraphicsCommandList_OMSetRenderTargets(
        c->cl, pass->colorCount, pass->colorCount ? rtv : NULL, FALSE, dt ? &dsv : NULL);
    for (uint32_t i = 0; i < pass->colorCount; i++) {
        const RhiColorAttachment *a = &pass->color[i];
        if (a->load != RHI_LOAD_CLEAR) {
            continue;
        }
        DxTexture *t = dx_get_texture(a->texture);
        float v[4];
        for (int k = 0; k < 4; k++) {
            /* integer targets: the clear value is the integer, rounded as
             * on Vulkan; D3D12 converts the (now integral) float exactly */
            v[k] = dx_formatMap[t->rhiFormat].isInteger ? d3dp_int_clear_value(a->clear[k])
                                                        : a->clear[k];
        }
        ID3D12GraphicsCommandList_ClearRenderTargetView(c->cl, rtv[i], v, 0, NULL);
    }
    if (dt) {
        D3D12_CLEAR_FLAGS flags = 0;
        if (pass->depth.depthLoad == RHI_LOAD_CLEAR) {
            flags |= D3D12_CLEAR_FLAG_DEPTH;
        }
        if (pass->depth.stencilLoad == RHI_LOAD_CLEAR && dx_formatMap[dt->rhiFormat].stencil) {
            flags |= D3D12_CLEAR_FLAG_STENCIL;
        }
        if (flags && pass->depth.readOnlyDepth) {
            DX_LOG("render pass: a read-only depth target cannot be cleared; clear ignored");
        } else if (flags) {
            ID3D12GraphicsCommandList_ClearDepthStencilView(
                c->cl, dsv, flags, pass->depth.clearDepth, pass->depth.clearStencil, 0, NULL);
        }
    }
    c->inPass = true;
    g_dx.counts.renderPasses++;
    uint32_t areaW = pass->width, areaH = pass->height;
    dx_pass_area_check(&areaW, &areaH, pass, dt);
    /* the defaults are recorded whatever the list held (the bind cache
     * forgets the viewport and scissor at a pass's start) */
    c->known &= ~(DX_KNOW_VIEWPORT | DX_KNOW_SCISSOR);
    RhiViewport vp = {0.0f, 0.0f, (float)areaW, (float)areaH, 0.0f, 1.0f};
    RhiRect sc = {0, 0, areaW, areaH};
    rhi_cmd_set_viewport(cl, &vp);
    rhi_cmd_set_scissor(cl, &sc);
}

void rhi_cmd_end_render_pass(RhiCommandList cl)
{
    DxCmdList *c = dx_get_cmd(cl);
    if (c) {
        c->inPass = false;
    }
}

void rhi_cmd_set_viewport(RhiCommandList cl, const RhiViewport *v)
{
    DxCmdList *c = dx_get_cmd(cl);
    if (!c || !v) {
        return;
    }
    /* D3D's clip space is the RHI's: no flip (the Vulkan backend flips) */
    D3D12_VIEWPORT vp = {v->x, v->y, v->w, v->h, v->minDepth, v->maxDepth};
    if (rhi_bind_cache_enabled() && (c->known & DX_KNOW_VIEWPORT) &&
        memcmp(&vp, &c->vp, sizeof(vp)) == 0) {
        g_dx.counts.stateSetsSkipped++;
        return;
    }
    ID3D12GraphicsCommandList_RSSetViewports(c->cl, 1, &vp);
    c->vp = vp;
    c->known |= DX_KNOW_VIEWPORT;
}

void rhi_cmd_set_scissor(RhiCommandList cl, const RhiRect *r)
{
    DxCmdList *c = dx_get_cmd(cl);
    if (!c || !r) {
        return;
    }
    D3D12_RECT sc = {r->x, r->y, r->x + (LONG)r->w, r->y + (LONG)r->h};
    if (rhi_bind_cache_enabled() && (c->known & DX_KNOW_SCISSOR) &&
        memcmp(&sc, &c->sc, sizeof(sc)) == 0) {
        g_dx.counts.stateSetsSkipped++;
        return;
    }
    ID3D12GraphicsCommandList_RSSetScissorRects(c->cl, 1, &sc);
    c->sc = sc;
    c->known |= DX_KNOW_SCISSOR;
}

void rhi_cmd_set_pipeline(RhiCommandList cl, RhiPipeline p)
{
    DxCmdList *c = dx_get_cmd(cl);
    DxPipeline *pp = d3dp_pool_get(&g_dx.pipelines, p.id);
    if (!c || !pp) {
        return;
    }
    /* by id: a pipeline destroyed and another made in its pool slot has the
     * same pointer but a new id (the slot's generation) */
    /* the bind cache off (rhi_bind_cache.h): bound and every view set
     * again at every pipeline bind */
    const bool cache = rhi_bind_cache_enabled();
    if (cache && c->pipelineId == p.id) {
        g_dx.counts.pipelineBindsSkipped++;
        return;
    }
    if (!cache || !c->pipeline || c->pipeline == pp) {
        /* none bound, or a new pipeline in the bound one's slot (its
         * strides are the new ones): every view set again */
        c->vbDirty = 0xFFFFFFFFu;
    } else {
        /* strides live in the vertex buffer views */
        for (uint32_t b = 0; b < RHI_MAX_VERTEX_ATTRS; b++) {
            if (c->pipeline->strides[b] != pp->strides[b]) {
                c->vbDirty |= 1u << b;
            }
        }
    }
    c->pipeline = pp;
    c->pipelineId = p.id;
    ID3D12GraphicsCommandList_SetPipelineState(c->cl, pp->pso);
    g_dx.counts.pipelineBinds++;
}

void rhi_cmd_set_bind_group_offsets(RhiCommandList cl, uint32_t group, RhiBindGroup bg,
                                    const uint32_t *offsets, uint32_t count)
{
    DxCmdList *c = dx_get_cmd(cl);
    if (!c || group >= RHI_MAX_BIND_SLOTS) {
        return;
    }
    DxBindGroup *g = bg.id ? dx_get_bind_group(bg.id) : NULL;
    if (bg.id && !g) {
        DX_LOG("rhi_cmd_set_bind_group: bind group %08x is not from this frame", bg.id);
        bg.id = 0;
    }
    /* the offsets of the group's root CBVs, the missing ones 0 */
    const uint32_t dyn = g ? g->dynCount : 0;
    if (count > dyn) {
        DX_LOG("rhi_cmd_set_bind_group_offsets: %u offsets for %u dynamic slots", count, dyn);
        count = dyn;
    }
    uint32_t off[RHI_MAX_DYNAMIC_OFFSETS] = {0};
    for (uint32_t i = 0; i < count && offsets && i < RHI_MAX_DYNAMIC_OFFSETS; i++) {
        off[i] = offsets[i];
    }
    /* the group the slot holds with the same offsets: its root arguments
     * are set (or will be at the next draw, its dirty bit kept) */
    if (rhi_bind_cache_enabled() && c->groups[group] == bg.id &&
        memcmp(c->offsets[group], off, sizeof(off)) == 0) {
        g_dx.counts.bindGroupBindsSkipped++;
        return;
    }
    memcpy(c->offsets[group], off, sizeof(off));
    c->groups[group] = bg.id;
    c->groupDirty |= 1u << group;
}

void rhi_cmd_set_bind_group(RhiCommandList cl, uint32_t group, RhiBindGroup bg)
{
    rhi_cmd_set_bind_group_offsets(cl, group, bg, NULL, 0);
}

/* Root signature, topology, dirty bind groups and vertex buffers before a
 * draw. */
static void dx_flush(DxCmdList *c)
{
    DxPipeline *p = c->pipeline;
    DxRootSig *r = p->root;
    /* the bind cache off (rhi_bind_cache.h): the root signature (and so
     * every root argument) and the topology set again at every draw */
    const bool cache = rhi_bind_cache_enabled();
    if (!cache || c->rootSet != r->rs) {
        ID3D12GraphicsCommandList_SetGraphicsRootSignature(c->cl, r->rs);
        c->rootSet = r->rs;
        c->groupDirty = 0xFFu; /* root arguments are reset with the signature */
    }
    if (!cache || c->topoSet != p->topo) {
        ID3D12GraphicsCommandList_IASetPrimitiveTopology(c->cl, p->topo);
        c->topoSet = p->topo;
    }
    for (uint32_t g = 0; g < r->layoutCount && c->groupDirty; g++) {
        if (!(c->groupDirty & (1u << g))) {
            continue;
        }
        /* a group the caller has not bound gets null views, so no
         * descriptor table is left unset at a draw; its root CBVs (a
         * dynamic group's, below) are: a null group has none to give, and
         * no pipeline reads a cbuffer whose group it leaves unbound */
        uint32_t id = c->groups[g] ? c->groups[g] : dx_null_bind_group(r->layoutIds[g]);
        DxBindGroup *bg = id ? dx_get_bind_group(id) : NULL;
        if (!bg) {
            continue;
        }
        g_dx.counts.bindGroupBinds++;
        if (r->resParam[g] >= 0 && bg->hasRes) {
            ID3D12GraphicsCommandList_SetGraphicsRootDescriptorTable(c->cl, (UINT)r->resParam[g],
                                                                     bg->res);
        }
        if (r->smpParam[g] >= 0 && bg->hasSmp) {
            ID3D12GraphicsCommandList_SetGraphicsRootDescriptorTable(c->cl, (UINT)r->smpParam[g],
                                                                     bg->smp);
        }
        /* the root CBVs at base + bind-time offset (a null group
         * has none: an unbound dynamic group leaves them unset) */
        for (uint32_t k = 0; r->dynParam[g] >= 0 && k < r->dynCount[g] && k < bg->dynCount; k++) {
            if (bg->dyn[k]) {
                ID3D12GraphicsCommandList_SetGraphicsRootConstantBufferView(
                    c->cl, (UINT)(r->dynParam[g] + (int)k), bg->dyn[k] + c->offsets[g][k]);
            }
        }
    }
    c->groupDirty = 0;
    uint32_t dirty = c->vbDirty & p->bindingMask;
    for (uint32_t b = 0; dirty && b < RHI_MAX_VERTEX_ATTRS; b++) {
        if (!(dirty & (1u << b)) || !c->vbAddr[b]) {
            continue;
        }
        D3D12_VERTEX_BUFFER_VIEW v = {c->vbAddr[b], c->vbSize[b], p->strides[b]};
        ID3D12GraphicsCommandList_IASetVertexBuffers(c->cl, b, 1, &v);
        c->vbDirty &= ~(1u << b);
    }
}

void rhi_cmd_set_vertex_buffer(RhiCommandList cl, uint32_t binding, RhiBuffer b, uint64_t offset)
{
    DxCmdList *c = dx_get_cmd(cl);
    DxBuffer *buf = dx_get_buffer(b);
    if (!c || !buf || binding >= RHI_MAX_VERTEX_ATTRS || offset >= buf->size) {
        return;
    }
    const D3D12_GPU_VIRTUAL_ADDRESS addr = buf->gpu + offset;
    const uint32_t size = (uint32_t)(buf->size - offset);
    if (rhi_bind_cache_enabled() && c->vbAddr[binding] == addr && c->vbSize[binding] == size) {
        /* the view the binding holds (or gets at the next draw) */
        g_dx.counts.stateSetsSkipped++;
        return;
    }
    c->vbAddr[binding] = addr;
    c->vbSize[binding] = size;
    c->vbDirty |= 1u << binding;
}

void rhi_cmd_set_index_buffer(RhiCommandList cl, RhiBuffer b, uint64_t offset, bool u32)
{
    DxCmdList *c = dx_get_cmd(cl);
    DxBuffer *buf = dx_get_buffer(b);
    if (!c || !buf || offset >= buf->size) {
        return;
    }
    D3D12_INDEX_BUFFER_VIEW v = {buf->gpu + offset, (UINT)(buf->size - offset),
                                 u32 ? DXGI_FORMAT_R32_UINT : DXGI_FORMAT_R16_UINT};
    if (rhi_bind_cache_enabled() && (c->known & DX_KNOW_INDEX) &&
        c->ib.BufferLocation == v.BufferLocation && c->ib.SizeInBytes == v.SizeInBytes &&
        c->ib.Format == v.Format) {
        g_dx.counts.stateSetsSkipped++;
        return;
    }
    ID3D12GraphicsCommandList_IASetIndexBuffer(c->cl, &v);
    c->ib = v;
    c->known |= DX_KNOW_INDEX;
}

void rhi_cmd_set_stencil_ref(RhiCommandList cl, uint8_t ref)
{
    DxCmdList *c = dx_get_cmd(cl);
    if (!c) {
        return;
    }
    if (rhi_bind_cache_enabled() && (c->known & DX_KNOW_STENCIL) && c->stencilRef == ref) {
        g_dx.counts.stateSetsSkipped++;
        return;
    }
    ID3D12GraphicsCommandList_OMSetStencilRef(c->cl, ref);
    c->stencilRef = ref;
    c->known |= DX_KNOW_STENCIL;
}

void rhi_cmd_set_blend_constant(RhiCommandList cl, const float rgba[4])
{
    DxCmdList *c = dx_get_cmd(cl);
    if (!c || !rgba) {
        return;
    }
    if (rhi_bind_cache_enabled() && (c->known & DX_KNOW_BLEND_CONSTANT) &&
        memcmp(c->blendConst, rgba, sizeof(c->blendConst)) == 0) {
        g_dx.counts.stateSetsSkipped++;
        return;
    }
    ID3D12GraphicsCommandList_OMSetBlendFactor(c->cl, rgba);
    memcpy(c->blendConst, rgba, sizeof(c->blendConst));
    c->known |= DX_KNOW_BLEND_CONSTANT;
}

/* Dynamic state and local read (rhi.h): D3D12 has neither (its
 * limits say false), so these are no-ops */
void rhi_cmd_set_depth_state(RhiCommandList cl, bool test, bool write, RhiCompare cmp)
{
    (void)cl;
    (void)test;
    (void)write;
    (void)cmp;
}

/* no depth bounds test on this backend (RhiLimits.depthBounds false): a
 * no-op */
void rhi_cmd_set_depth_bounds(RhiCommandList cl, float min, float max)
{
    (void)cl;
    (void)min;
    (void)max;
}

void rhi_cmd_set_blend_state(RhiCommandList cl, const RhiBlendState *blend)
{
    (void)cl;
    (void)blend;
}

/* ------------------------------------------------- external compute
 * rhi_native.h: the caller records compute work (FidelityFX) straight into
 * the native command list between rhi_cmd_external_begin and _end.  D3D12
 * needs no barrier from us (the texture barriers are in the list already and
 * the caller's work follows them; the external code leaves each resource in
 * the state it was given).  What the work disturbs is the list's bound
 * state: it sets its own descriptor heaps, a compute pipeline state in the
 * one PSO slot and its own compute root signature.  begin and end both
 * forget the cached root signature, topology, root arguments, vertex buffer
 * views, viewport, scissor and index buffer (d3dp_external_rebind); end sets
 * the two descriptor heaps and the pipeline state again. */
static void dx_forget_bindings(DxCmdList *c)
{
    const uint32_t m = d3dp_external_rebind(c->pipeline != NULL);
    if (m & D3DP_REBIND_ROOT) {
        c->rootSet = NULL;
        c->groupDirty = 0xFFu;
    }
    if (m & D3DP_REBIND_TOPOLOGY) {
        c->topoSet = D3D_PRIMITIVE_TOPOLOGY_UNDEFINED;
    }
    if (m & D3DP_REBIND_VIEWS) {
        c->vbDirty = 0xFFFFFFFFu;
        c->known = 0;
    }
}

bool rhi_cmd_external_begin(RhiCommandList cl)
{
    DxCmdList *c = dx_get_cmd(cl);
    if (!c || !c->recording || !g_dx.compute.ok) {
        return false;
    }
    if (c->inPass || c->externalOpen) {
        static uint32_t s_refused;
        if (s_refused++ < 8u) {
            DX_LOG("rhi_cmd_external_begin: %s: refused (%u)",
                   c->inPass ? "inside a render pass" : "already open", s_refused);
        }
        return false;
    }
    dx_forget_bindings(c);
    c->externalOpen = true;
    return true;
}

void rhi_cmd_external_end(RhiCommandList cl)
{
    DxCmdList *c = dx_get_cmd(cl);
    if (!c || !c->recording || !c->externalOpen) {
        return;
    }
    c->externalOpen = false;
    dx_forget_bindings(c);
    const uint32_t m = d3dp_external_rebind(c->pipeline != NULL);
    if (m & D3DP_REBIND_HEAPS) {
        dx_bind_heaps(c->cl);
    }
    if ((m & D3DP_REBIND_PSO) && c->pipeline) {
        ID3D12GraphicsCommandList_SetPipelineState(c->cl, c->pipeline->pso);
        g_dx.counts.pipelineBinds++;
    }
}

void rhi_cmd_local_read_barrier(RhiCommandList cl, uint32_t mask)
{
    (void)cl;
    (void)mask;
}

void rhi_cmd_draw(RhiCommandList cl, uint32_t vertexCount, uint32_t firstVertex,
                  uint32_t instanceCount)
{
    DxCmdList *c = dx_get_cmd(cl);
    if (!c || !c->pipeline) {
        return;
    }
    dx_flush(c);
    ID3D12GraphicsCommandList_DrawInstanced(c->cl, vertexCount, instanceCount ? instanceCount : 1u,
                                            firstVertex, 0);
    g_dx.counts.draws++;
}

void rhi_cmd_draw_indexed(RhiCommandList cl, uint32_t indexCount, uint32_t firstIndex,
                          int32_t vertexOffset, uint32_t instanceCount)
{
    DxCmdList *c = dx_get_cmd(cl);
    if (!c || !c->pipeline) {
        return;
    }
    dx_flush(c);
    ID3D12GraphicsCommandList_DrawIndexedInstanced(
        c->cl, indexCount, instanceCount ? instanceCount : 1u, firstIndex, vertexOffset, 0);
    g_dx.counts.draws++;
}

/* ------------------------------------------------------------------ copies */
/* A device buffer about to be written by a copy: to COPY_DEST (this also
 * orders the copy after earlier copies into it in this list). */
static void dx_buffer_copy_begin(DxCmdList *c, DxBuffer *d)
{
    uint32_t b, a;
    if (d->kind == RHI_MEM_DEVICE && d3dp_buffer_begin_copy_dst(&d->track, c->serial, &b, &a)) {
        dx_transition(c->cl, d->res, b, a);
    }
}

/* ...and after: GENERIC_READ, visible to every later read (rhi.h). */
static void dx_buffer_copy_end(DxCmdList *c, DxBuffer *d)
{
    uint32_t b, a;
    if (d->kind == RHI_MEM_DEVICE) {
        d3dp_buffer_end_copy_dst(&d->track, c->serial, &b, &a);
        dx_transition(c->cl, d->res, b, a);
    }
}

void rhi_cmd_copy_buffer(RhiCommandList cl, RhiBuffer src, uint64_t srcOffset, RhiBuffer dst,
                         uint64_t dstOffset, uint64_t size)
{
    DxCmdList *c = dx_get_cmd(cl);
    DxBuffer *s = dx_get_buffer(src);
    DxBuffer *d = dx_get_buffer(dst);
    if (!c || !s || !d || size == 0) {
        return;
    }
    if (d->kind == RHI_MEM_UPLOAD) {
        DX_LOG("rhi_cmd_copy_buffer: an upload buffer cannot be a copy destination");
        return;
    }
    dx_buffer_copy_begin(c, d);
    ID3D12GraphicsCommandList_CopyBufferRegion(c->cl, d->res, dstOffset, s->res, srcOffset, size);
    g_dx.counts.copies++;
    dx_buffer_copy_end(c, d);
}

/* Before a copy into a texture: a second copy into it in this list since
 * its last barrier waits for the first (d3dp_copy_needs_sync). */
static void dx_texture_copy_begin(DxCmdList *c, DxTexture *t)
{
    if (d3dp_copy_needs_sync(&t->copySerial, c->serial)) {
        dx_transition(c->cl, t->res, D3DP_STATE_COPY_DEST, D3DP_STATE_COMMON);
        dx_transition(c->cl, t->res, D3DP_STATE_COMMON, D3DP_STATE_COPY_DEST);
    }
}

/* The placed footprint of plane `plane` of t for a buffer copy. */
static D3D12_PLACED_SUBRESOURCE_FOOTPRINT dx_footprint(DxTexture *t, uint32_t plane,
                                                       uint64_t offset, uint32_t w, uint32_t h,
                                                       uint32_t rowPitch)
{
    D3D12_RESOURCE_DESC rd = ID3D12Resource_GetDesc(t->res);
    D3D12_PLACED_SUBRESOURCE_FOOTPRINT fp;
    memset(&fp, 0, sizeof(fp));
    /* the copy format of the plane (R32_TYPELESS for D32F_S8's depth...) */
    ID3D12Device_GetCopyableFootprints(g_dx.device, &rd, d3dp_subresource(0, plane, t->mips), 1, 0,
                                       &fp, NULL, NULL, NULL);
    fp.Offset = offset;
    fp.Footprint.Width = w;
    fp.Footprint.Height = h;
    fp.Footprint.Depth = 1;
    fp.Footprint.RowPitch = rowPitch;
    return fp;
}

static bool dx_check_copy_align(const char *what, uint64_t offset, uint32_t rowPitch)
{
    if ((offset % D3D12_TEXTURE_DATA_PLACEMENT_ALIGNMENT) ||
        (rowPitch % D3D12_TEXTURE_DATA_PITCH_ALIGNMENT)) {
        DX_LOG("%s: offset %llu / row pitch %u not aligned to rhi_limits() (512 / 256)", what,
               (unsigned long long)offset, rowPitch);
        return false;
    }
    return true;
}

void rhi_cmd_copy_buffer_to_texture(RhiCommandList cl, RhiBuffer src, uint64_t srcOffset,
                                    uint32_t rowPitch, RhiTexture dst, uint32_t mip, RhiRect region)
{
    DxCmdList *c = dx_get_cmd(cl);
    DxBuffer *s = dx_get_buffer(src);
    DxTexture *t = dx_get_texture(dst);
    if (!c || !s || !t || mip >= t->mips ||
        !dx_check_copy_align("rhi_cmd_copy_buffer_to_texture", srcOffset, rowPitch)) {
        return;
    }
    D3D12_TEXTURE_COPY_LOCATION sl, dl;
    memset(&sl, 0, sizeof(sl));
    memset(&dl, 0, sizeof(dl));
    sl.pResource = s->res;
    sl.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
    /* texture packs: a BC footprint covers whole 4x4 blocks, so a level
     * under 4 x 4 (or a block-aligned region's ragged edge) is rounded up
     * to the block multiple; D3D12 treats a BC subresource as padded to
     * its blocks, so the copy may end past the level's texel size */
    uint32_t fw = region.w, fh = region.h;
    if (rhi_format_is_block(t->rhiFormat)) {
        fw = (fw + 3u) & ~3u;
        fh = (fh + 3u) & ~3u;
    }
    sl.PlacedFootprint = dx_footprint(t, 0, srcOffset, fw, fh, rowPitch);
    dl.pResource = t->res;
    dl.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
    dl.SubresourceIndex = d3dp_subresource(mip, 0, t->mips);
    dx_texture_copy_begin(c, t);
    ID3D12GraphicsCommandList_CopyTextureRegion(c->cl, &dl, (UINT)region.x, (UINT)region.y, 0, &sl,
                                                NULL);
    g_dx.counts.copies++;
}

void rhi_cmd_copy_texture(RhiCommandList cl, RhiTexture src, RhiRect srcRegion, RhiTexture dst,
                          int32_t dstX, int32_t dstY)
{
    DxCmdList *c = dx_get_cmd(cl);
    DxTexture *s = dx_get_texture(src);
    DxTexture *d = dx_get_texture(dst);
    if (!c || !s || !d) {
        return;
    }
    if (s->samples > 1u || d->samples > 1u) {
        DX_LOG("rhi_cmd_copy_texture: a multisampled texture is not copied (resolve it)");
        return;
    }
    dx_texture_copy_begin(c, d);
    const DxFormatMap *fm = &dx_formatMap[s->rhiFormat];
    D3D12_TEXTURE_COPY_LOCATION sl, dl;
    memset(&sl, 0, sizeof(sl));
    memset(&dl, 0, sizeof(dl));
    sl.pResource = s->res;
    sl.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
    dl.pResource = d->res;
    dl.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
    if (fm->depth) {
        /* depth-stencil resources copy whole subresources, plane by plane
         * (depth, then stencil) */
        if (srcRegion.x || srcRegion.y || dstX || dstY || srcRegion.w != s->width ||
            srcRegion.h != s->height || s->width != d->width || s->height != d->height) {
            DX_LOG("rhi_cmd_copy_texture: depth formats copy whole textures only");
            return;
        }
        uint32_t planes = fm->stencil ? 2u : 1u;
        for (uint32_t p = 0; p < planes; p++) {
            sl.SubresourceIndex = d3dp_subresource(0, p, s->mips);
            dl.SubresourceIndex = d3dp_subresource(0, p, d->mips);
            ID3D12GraphicsCommandList_CopyTextureRegion(c->cl, &dl, 0, 0, 0, &sl, NULL);
        }
        g_dx.counts.copies++;
        return;
    }
    D3D12_BOX box = {(UINT)srcRegion.x,
                     (UINT)srcRegion.y,
                     0,
                     (UINT)srcRegion.x + srcRegion.w,
                     (UINT)srcRegion.y + srcRegion.h,
                     1};
    ID3D12GraphicsCommandList_CopyTextureRegion(c->cl, &dl, (UINT)dstX, (UINT)dstY, 0, &sl, &box);
    g_dx.counts.copies++;
}

/* D3D12_RESOURCE_STATE_RESOLVE_DEST and _RESOLVE_SOURCE */
#define DX_STATE_RESOLVE_DEST 0x1000u
#define DX_STATE_RESOLVE_SOURCE 0x2000u

void rhi_cmd_resolve_color(RhiCommandList cl, RhiTexture src, RhiTexture dst)
{
    DxCmdList *c = dx_get_cmd(cl);
    DxTexture *s = dx_get_texture(src);
    DxTexture *d = dx_get_texture(dst);
    if (!c || !s || !d) {
        return;
    }
    const DxFormatMap *fm = &dx_formatMap[s->rhiFormat];
    if (s->samples <= 1u || d->samples > 1u || s->width != d->width || s->height != d->height ||
        s->rhiFormat != d->rhiFormat || fm->depth || fm->isInteger) {
        DX_LOG("rhi_cmd_resolve_color: needs a multisampled colour texture and a "
               "single-sampled one of its size and format");
        return;
    }
    /* the caller's COPY_SRC / COPY_DST (rhi.h), the resolve states around
     * the resolve, and back: the tracked states stay the copy states */
    dx_transition(c->cl, s->res, D3DP_STATE_COPY_SOURCE, DX_STATE_RESOLVE_SOURCE);
    dx_transition(c->cl, d->res, D3DP_STATE_COPY_DEST, DX_STATE_RESOLVE_DEST);
    ID3D12GraphicsCommandList_ResolveSubresource(c->cl, d->res, 0, s->res, 0, fm->view);
    dx_transition(c->cl, s->res, DX_STATE_RESOLVE_SOURCE, D3DP_STATE_COPY_SOURCE);
    dx_transition(c->cl, d->res, DX_STATE_RESOLVE_DEST, D3DP_STATE_COPY_DEST);
    g_dx.counts.copies++;
}

void rhi_cmd_copy_texture_to_buffer(RhiCommandList cl, RhiTexture src, RhiViewAspect aspect,
                                    RhiRect region, RhiBuffer dst, uint64_t dstOffset,
                                    uint32_t rowPitch)
{
    DxCmdList *c = dx_get_cmd(cl);
    DxTexture *t = dx_get_texture(src);
    DxBuffer *d = dx_get_buffer(dst);
    (void)aspect; /* depth formats copy their depth plane (plane 0) */
    if (!c || !t || !d || d->kind == RHI_MEM_UPLOAD ||
        !dx_check_copy_align("rhi_cmd_copy_texture_to_buffer", dstOffset, rowPitch)) {
        return;
    }
    D3D12_TEXTURE_COPY_LOCATION sl, dl;
    memset(&sl, 0, sizeof(sl));
    memset(&dl, 0, sizeof(dl));
    sl.pResource = t->res;
    sl.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
    sl.SubresourceIndex = 0;
    dl.pResource = d->res;
    dl.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
    dl.PlacedFootprint = dx_footprint(t, 0, dstOffset, region.w, region.h, rowPitch);
    D3D12_BOX box = {
        (UINT)region.x, (UINT)region.y, 0, (UINT)region.x + region.w, (UINT)region.y + region.h, 1};
    bool whole = region.x == 0 && region.y == 0 && region.w == t->width && region.h == t->height;
    const bool depth = dx_formatMap[t->rhiFormat].depth;
    if (depth && !whole) {
        /* depth-stencil resources copy whole subresources only */
        DX_LOG("rhi_cmd_copy_texture_to_buffer: depth formats copy whole textures only");
        return;
    }
    dx_buffer_copy_begin(c, d);
    ID3D12GraphicsCommandList_CopyTextureRegion(c->cl, &dl, 0, 0, 0, &sl, depth ? NULL : &box);
    g_dx.counts.copies++;
    dx_buffer_copy_end(c, d);
}

/* ------------------------------------------------------------ debug labels
 * PIX markers (metadata 0: a UTF-16 string), only with the debug layer. */
void rhi_cmd_begin_label(RhiCommandList cl, const char *name)
{
    DxCmdList *c = dx_get_cmd(cl);
    if (!c || !g_dx.debugLayer || !name) {
        return;
    }
    WCHAR w[64];
    int n = MultiByteToWideChar(CP_UTF8, 0, name, -1, w, 64);
    if (n > 0) {
        ID3D12GraphicsCommandList_BeginEvent(c->cl, 0, w, (UINT)(n * sizeof(WCHAR)));
    }
}

void rhi_cmd_end_label(RhiCommandList cl)
{
    DxCmdList *c = dx_get_cmd(cl);
    if (!c || !g_dx.debugLayer) {
        return;
    }
    ID3D12GraphicsCommandList_EndEvent(c->cl);
}

/* A checkpoint under DRED (gpu_checkpoints): a marker "pass #N" in the
 * list, kept by DRED as the breadcrumb context of the next operation and
 * printed with the breadcrumbs on a removal (dx_lost_report).  The marker
 * is the caller's number (the renderer's pass ring, rhi.h). */
void rhi_cmd_checkpoint(RhiCommandList cl, const void *marker)
{
    DxCmdList *c = dx_get_cmd(cl);
    if (!c || !g_dx.dred || !c->recording) {
        return;
    }
    char a[32];
    WCHAR text[32];
    snprintf(a, sizeof(a), "pass #%llu", (unsigned long long)(uintptr_t)marker);
    const int n = MultiByteToWideChar(CP_UTF8, 0, a, -1, text, 32); /* with the terminator */
    if (n > 0) {
        /* metadata 0: a UTF-16 string, as PIX's markers are */
        ID3D12GraphicsCommandList_SetMarker(c->cl, 0, text, (UINT)((size_t)n * sizeof(WCHAR)));
    }
}

/* ---------------------------------------------------------------- readback */
bool rhi_readback_texture(RhiTexture h, RhiViewAspect aspect, void *dst, size_t dstSize,
                          uint32_t *outRowPitch)
{
    DxTexture *t = dx_get_texture(h);
    if (!t || !dst || t->samples > 1u) {
        return false; /* a multisampled texture is resolved first (rhi.h) */
    }
    const DxFormatMap *fm = &dx_formatMap[t->rhiFormat];
    if (aspect == RHI_ASPECT_DEPTH && !fm->depth) {
        return false;
    }
    uint32_t pitch = t->width * fm->texelBytes;
    size_t size = (size_t)pitch * t->height;
    if (outRowPitch) {
        *outRowPitch = pitch;
    }
    if (dstSize < size) {
        return false;
    }
    g_dx.counts.readbacks++;
    D3D12_RESOURCE_DESC rd = ID3D12Resource_GetDesc(t->res);
    D3D12_PLACED_SUBRESOURCE_FOOTPRINT fp;
    UINT rows = 0;
    UINT64 rowBytes = 0, total = 0;
    ID3D12Device_GetCopyableFootprints(g_dx.device, &rd, 0, 1, 0, &fp, &rows, &rowBytes, &total);
    if (rowBytes != pitch || rows != t->height) {
        DX_LOG("readback: unexpected footprint (%llu bytes x %u rows)",
               (unsigned long long)rowBytes, rows);
        return false;
    }
    RhiBufferDesc bd = {total, RHI_BUF_READBACK, RHI_MEM_READBACK, "readback"};
    RhiBuffer rb = rhi_create_buffer(&bd);
    DxBuffer *b = dx_get_buffer(rb);
    if (!b || !b->mapped) {
        rhi_destroy_buffer(rb);
        return false;
    }
    bool ok = DX_CHECK(ID3D12CommandAllocator_Reset(g_dx.oneShotAlloc)) &&
              DX_CHECK(ID3D12GraphicsCommandList_Reset(g_dx.oneShotList, g_dx.oneShotAlloc, NULL));
    if (ok) {
        D3D12_TEXTURE_COPY_LOCATION sl, dl;
        memset(&sl, 0, sizeof(sl));
        memset(&dl, 0, sizeof(dl));
        sl.pResource = t->res;
        sl.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
        sl.SubresourceIndex = 0; /* mip 0; plane 0 (depth) of depth formats */
        dl.pResource = b->res;
        dl.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
        dl.PlacedFootprint = fp;
        ID3D12GraphicsCommandList_CopyTextureRegion(g_dx.oneShotList, &dl, 0, 0, 0, &sl, NULL);
        ok = DX_CHECK(ID3D12GraphicsCommandList_Close(g_dx.oneShotList));
    }
    if (ok) {
        ID3D12CommandList *lists[1] = {(ID3D12CommandList *)g_dx.oneShotList};
        ID3D12CommandQueue_ExecuteCommandLists(g_dx.queue, 1, lists);
        uint64_t v = dx_signal();
        dx_cur_frame()->fenceValue = v;
        dx_note_submit(v);
        dx_wait_fence(v);
        const uint8_t *src = (const uint8_t *)b->mapped + fp.Offset;
        for (uint32_t y = 0; y < t->height; y++) {
            memcpy((uint8_t *)dst + (size_t)y * pitch, src + (size_t)y * fp.Footprint.RowPitch,
                   pitch);
        }
    }
    dx_drain_messages();
    rhi_destroy_buffer(rb);
    return ok;
}

/* rhi.h rhi_cmd_buffer_store_begin / _end: no vertex stores on D3D12 this release (RhiLimits.vertexStores false), so
 * nothing is bracketed: the renderer draws the VU record into render targets */
bool rhi_cmd_buffer_store_begin(RhiCommandList cl, RhiBuffer buf)
{
    (void)cl;
    (void)buf;
    return false;
}

bool rhi_cmd_buffer_store_end(RhiCommandList cl, RhiBuffer buf)
{
    (void)cl;
    (void)buf;
    return false;
}

/* rhi.h rhi_cmd_buffer_compute_begin / _end, rhi_cmd_dispatch: no compute
 * stores on Direct3D 12 this release (RhiLimits.computeStores false; compute pipelines and UAV barriers are later work), so
 * the renderer never dispatches here: the bracket refuses and a dispatch
 * is a no-op, said once */
bool rhi_cmd_buffer_compute_begin(RhiCommandList cl, RhiBuffer buf)
{
    (void)cl;
    (void)buf;
    return false;
}

bool rhi_cmd_buffer_compute_end(RhiCommandList cl, RhiBuffer buf)
{
    (void)cl;
    (void)buf;
    return false;
}

void rhi_cmd_dispatch(RhiCommandList cl, uint32_t gx, uint32_t gy, uint32_t gz)
{
    static bool s_said;
    (void)cl;
    if (!s_said) {
        s_said = true;
        DX_LOG(
            "rhi_cmd_dispatch: no compute dispatches on Direct3D 12 in this release (%u x %u x %u "
            "groups not recorded)",
            gx, gy, gz);
    }
}
