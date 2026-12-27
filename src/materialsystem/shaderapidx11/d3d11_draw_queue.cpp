// Copyright (c) 2026 Chest-Software (REKISX)
// SPDX-License-Identifier: LicenseRef-MITNC-1.0
#include "d3d11_draw_queue.h"
#include "d3d11_device.h"

#include <algorithm>
#include <d3d11_1.h>
#include <chrono>
#include <cstdlib>
#include <cstdio>
#include <cstring>

namespace scp::dx11
{
namespace
{
using Microsoft::WRL::ComPtr;
using Clock = std::chrono::steady_clock;
constexpr UINT Slots = D3D11_COMMONSHADER_SAMPLER_SLOT_COUNT;
constexpr UINT MaxThreads = 8, Capacity = 512;
constexpr UINT ConstantBytes = ShaderConstants::ByteSize();
constexpr UINT PacketsPerPage = 65536 / (2 * ConstantBytes);
static_assert(ConstantBytes % 256 == 0 && PacketsPerPage > 0);
thread_local DrawQueue* pending = nullptr;

struct Bindings
{
    std::array<ID3D11ShaderResourceView*, Slots> views{};
    std::array<ID3D11SamplerState*, Slots> samplers{};

    void Bind(ID3D11DeviceContext* ctx, const Bindings* previous = nullptr) const
    {
        if (!previous || views != previous->views)
            ctx->PSSetShaderResources(0, Slots, views.data());
        if (!previous || samplers != previous->samplers)
            ctx->PSSetSamplers(0, Slots, samplers.data());
    }
};

// Only drivers without constant-buffer offsets need a CPU copy per slot.
struct LegacyConstants
{
    ShaderConstants vs, ps;
};

// All Source state is resolved on the submitting thread. No callback into
// materialsystem or access to mutable texture maps from a recording context.
struct Packet
{
    IndexedMesh mesh{};
    const DrawPass* pass = nullptr; // stable map node until ClearSnapshots/ReleaseDevice
    // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
    ComPtr<ID3D11Buffer> vertices, indices, grid;
    // ---> Chest-Software
    Bindings bindings;
    ComPtr<ID3D11ShaderResourceView> views[Slots];
    ComPtr<ID3D11SamplerState> samplers[Slots];
    ID3D11RenderTargetView* target = nullptr;
    ID3D11RenderTargetView* radiance = nullptr;
    // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
    ID3D11RenderTargetView* gloss = nullptr;
    // ---> Chest-Software
    UINT reference = 0;
    ID3D11Buffer* page = nullptr;
    UINT firstConstant = 0;
    LegacyConstants* constants = nullptr;
    UINT64 revision = 0;
    bool Matches(const DrawPass& draw, const IndexedMesh& other, const Bindings& inputs,
                 ID3D11RenderTargetView* color, UINT ref) const
    {
        return pass == &draw && target == color && reference == ref &&
            mesh.vertices == other.vertices && mesh.indices == other.indices &&
            mesh.vertexStride == other.vertexStride && mesh.vertexOffset == other.vertexOffset &&
            mesh.indexFormat == other.indexFormat && mesh.indexCount == other.indexCount &&
            mesh.startIndex == other.startIndex && mesh.baseVertex == other.baseVertex &&
            mesh.topology == other.topology && bindings.views == inputs.views &&
            bindings.samplers == inputs.samplers;
    }
    void Release()
    {
        pass = nullptr;
        // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
        grid.Reset();
        // ---> Chest-Software
        vertices.Reset();
        indices.Reset();
        for (UINT i=0; i<Slots; ++i)
            if (bindings.views[i]) { views[i].Reset(); samplers[i].Reset(); }
    }
};

// The recorded lists bind buffers, never their contents. Uploads precede replay.
// A changed packet invalidates every older range containing that slot.
struct RecordedRange
{
    ComPtr<ID3D11CommandList> list;
    UINT64 revision = 0;
    UINT count = 0;
    D3D11_VIEWPORT viewport{};
    ID3D11DepthStencilView* depth = nullptr;
};

struct Recorder
{
    bool cached = false;
    ComPtr<ID3D11DeviceContext> context;
    ComPtr<ID3D11DeviceContext1> slices;
    ComPtr<ID3D11CommandList> list;
    Packet *first = nullptr, *last = nullptr;
    ID3D11DepthStencilView* depth = nullptr;
    D3D11_VIEWPORT viewport{};
    DWORD tid = 0;
    PTP_WORK work = nullptr;
    ~Recorder() { if (work) CloseThreadpoolWork(work); }

    HRESULT Record(ID3D11DeviceContext* ctx)
    {
        tid = GetCurrentThreadId();
        ctx->RSSetViewports(1, &viewport);
        ID3D11RenderTargetView* target = nullptr;
        for (auto* p = first; p != last; ++p)
        {
            if (p->target != target)
            {
                target = p->target;
                // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
                ID3D11RenderTargetView* outputs[]={target,p->radiance,p->gloss};
                ctx->OMSetRenderTargets(p->gloss?3:(p->radiance?2:1),outputs,depth);
                // ---> Chest-Software
            }
            // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
            if(p==first || p->grid.Get()!=(p-1)->grid.Get())
                ctx->PSSetConstantBuffers(3,1,p->grid.GetAddressOf());
            // ---> Chest-Software
            p->bindings.Bind(ctx, p == first ? nullptr : &(p-1)->bindings);
            if (p->page)
            {
                constexpr UINT size = ConstantBytes / 16;
                const UINT pixel = p->firstConstant + size;
                slices->VSSetConstantBuffers1(0, 1, &p->page, &p->firstConstant, &size);
                slices->PSSetConstantBuffers1(0, 1, &p->page, &pixel, &size);
            }
            else
            {
                auto* vs = p->constants->vs.Buffer();
                auto* ps = p->constants->ps.Buffer();
                ctx->VSSetConstantBuffers(0, 1, &vs);
                ctx->PSSetConstantBuffers(0, 1, &ps);
            }
            auto hr = p->pass->DrawIndexed(ctx, p->mesh, p->reference);
            if (FAILED(hr)) return hr;
        }
        return S_OK;
    }

    static void CALLBACK Run(PTP_CALLBACK_INSTANCE, void* arg, PTP_WORK)
    {
        auto& self = *static_cast<Recorder*>(arg);
        auto hr = self.Record(self.context.Get());
        // Finish even a failed recording so a partial list cannot leak into the next batch.
        if (FAILED(self.context->FinishCommandList(FALSE, self.list.ReleaseAndGetAddressOf())) || FAILED(hr))
            self.list.Reset();
    }
};

struct Timing
{
    ComPtr<ID3D11Query> disjoint, start, end;
    bool active = false;
    bool Init(ID3D11Device* device)
    {
        D3D11_QUERY_DESC d{D3D11_QUERY_TIMESTAMP_DISJOINT, 0};
        if (FAILED(device->CreateQuery(&d, disjoint.GetAddressOf()))) return false;
        d.Query = D3D11_QUERY_TIMESTAMP;
        return SUCCEEDED(device->CreateQuery(&d, start.GetAddressOf())) &&
            SUCCEEDED(device->CreateQuery(&d, end.GetAddressOf()));
    }
};
}

void FlushPendingDraws() { if (pending) pending->Flush(); }
void BeforeGeometryWrite(ID3D11Buffer* buffer) { if (pending) pending->BeforeWrite(buffer); }

struct DrawQueue::Impl
{
    ID3D11DeviceContext* immediate = nullptr;
    ID3D11DepthStencilView* depth = nullptr;
    UINT count = 0, mode = 1, threshold = 4;
    Bindings lastBindings{};
    UINT64 lastEpoch = 0;
    bool lastBackBuffer = false, lastSrgb = false;
    Clock::time_point firstDraw{};
    bool supported = false, profiling = false, cycle = false;
    std::unique_ptr<Packet[]> packets;
    std::unique_ptr<LegacyConstants[]> legacy;
    Recorder lanes[MaxThreads];
    bool usePages = false;
    ComPtr<ID3D11Buffer> pages[(Capacity+PacketsPerPage-1)/PacketsPerPage];
    ID3D11Buffer* mapped = nullptr;
    unsigned char* write = nullptr;

    void Unmap()
    {
        if (mapped) immediate->Unmap(mapped, 0);
        mapped = nullptr;
        write = nullptr;
    }

    // Suballocate two 256-byte-aligned register ranges per draw. A fresh
    // discard starts after every flush, never while a worker is recording.
    HRESULT UploadPage(Device& device, Packet& p, UINT slot)
    {
        auto& page = pages[slot / PacketsPerPage];
        if (mapped != page.Get() || !mapped)
        {
            Unmap();
            if (!page)
            {
                D3D11_BUFFER_DESC desc{};
                desc.ByteWidth = PacketsPerPage * 2 * ConstantBytes;
                desc.Usage = D3D11_USAGE_DYNAMIC;
                desc.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
                desc.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
                auto hr = device.GetDevice()->CreateBuffer(&desc, nullptr, page.GetAddressOf());
                if (FAILED(hr)) return hr;
            }
            D3D11_MAPPED_SUBRESOURCE map{};
            auto hr = immediate->Map(page.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &map);
            if (FAILED(hr)) return hr;
            mapped = page.Get();
            write = static_cast<unsigned char*>(map.pData);
        }
        const UINT offset = (slot % PacketsPerPage) * 2 * ConstantBytes;
        p.page = mapped;
        p.firstConstant = offset / 16;
        device.GetShaderConstants(false).CopyTo(write + offset);
        device.GetShaderConstants(true).CopyTo(write + offset + ConstantBytes);
        return S_OK;
    }
    RecordedRange ranges[Capacity];
    UINT offset = 0, retained = 0, reused = 0;
    UINT64 revision = 0;
    bool paired = false, changed = false;

    void Trim(UINT keep)
    {
        for (UINT i=keep; i<retained; ++i)
        {
            packets[i].Release();
            ranges[i].list.Reset();
        }
        retained = keep;
    }
    UINT frame = 0, draws = 0, queued = 0, longest = 0, parallel = 0, lists = 0, peak = 1, failures = 0;
    double waitMs = 0;
    Clock::time_point lastPresent{};
    FILE* log = nullptr;
    Timing timers[12];
    bool gpuTiming = false;
    ~Impl() { if (log) std::fclose(log); }

    void Init(Device& device)
    {
        immediate = device.GetContext();
        auto* gpu = device.GetDevice();
        const auto* setting = std::getenv("SCP_DX11_THREADS");
        mode = setting ? std::clamp(std::atoi(setting), 1, int(MaxThreads)) : 8;
        if (auto* v = std::getenv("SCP_DX11_BATCH"))
            threshold = std::clamp(std::atoi(v), 4, 128);
        if (auto* file = std::getenv("SCP_DX11_PROFILE"))
        {
            log = std::fopen(file, "w");
            if (log)
            {
                profiling = true;
                cycle = std::getenv("SCP_DX11_COMPARE") != nullptr;
                paired = cycle && std::strcmp(std::getenv("SCP_DX11_COMPARE"), "paired") == 0;
                if (cycle) mode = paired ? 1 : 0;
                gpuTiming = true;
                for (auto& t : timers) if (!t.Init(gpu)) { gpuTiming = false; break; }
                std::fprintf(log,"frame,threads,driver,draws,queued,longest,parallel,lists,peak,errors,frame_ms,present_ms,wait_ms,gpu_span_ms,vsync,submit_ms,present_tid,reused,pages\n");
            }
        }
        D3D11_FEATURE_DATA_THREADING info{};
        if ((!cycle && mode <= 1) || FAILED(gpu->CheckFeatureSupport(D3D11_FEATURE_THREADING, &info, sizeof(info))) ||
            !info.DriverCommandLists) return;
        packets.reset(new (std::nothrow) Packet[Capacity]);
        if (!packets) return;
        for (UINT i = 1; i < (cycle ? MaxThreads : mode); ++i)
        {
            auto& lane = lanes[i];
            if (FAILED(gpu->CreateDeferredContext(0, lane.context.GetAddressOf()))) return;
            lane.work = CreateThreadpoolWork(Recorder::Run, &lane, nullptr);
            if (!lane.work) return;
        }
        D3D11_FEATURE_DATA_D3D11_OPTIONS options{};
        usePages = SUCCEEDED(gpu->CheckFeatureSupport(D3D11_FEATURE_D3D11_OPTIONS, &options, sizeof(options))) &&
            options.ConstantBufferOffsetting && SUCCEEDED(immediate->QueryInterface(IID_PPV_ARGS(lanes[0].slices.GetAddressOf())));
        for (UINT i=1; usePages && i<(cycle ? MaxThreads : mode); ++i)
            usePages = SUCCEEDED(lanes[i].context.As(&lanes[i].slices));
        if (!usePages)
        {
            legacy.reset(new (std::nothrow) LegacyConstants[Capacity]);
            if (!legacy) return;
            for (UINT i = 0; i < Capacity; ++i) packets[i].constants = &legacy[i];
        }
        supported = true;
    }

    double Timestamp()
    {
        if (!gpuTiming) return -1;
        auto& old = timers[frame % ARRAYSIZE(timers)];
        auto& previous = timers[(frame + ARRAYSIZE(timers)-1) % ARRAYSIZE(timers)];
        if (previous.active) { immediate->End(previous.end.Get()); immediate->End(previous.disjoint.Get()); }
        double result = -1;
        if (old.active)
        {
            D3D11_QUERY_DATA_TIMESTAMP_DISJOINT freq{};
            UINT64 a=0, b=0;
            const auto flags = D3D11_ASYNC_GETDATA_DONOTFLUSH;
            if (immediate->GetData(old.disjoint.Get(), &freq, sizeof(freq), flags) == S_OK &&
                !freq.Disjoint && freq.Frequency &&
                immediate->GetData(old.start.Get(), &a, sizeof(a), flags) == S_OK &&
                immediate->GetData(old.end.Get(), &b, sizeof(b), flags) == S_OK && b >= a)
                result = double(b-a) * 1000 / freq.Frequency;
        }
        return result;
    }
};

DrawQueue::DrawQueue() = default;
DrawQueue::~DrawQueue() { Reset(); }
void DrawQueue::Invalidate()
{
    Flush();
    if (m) { m->Trim(0); m->offset = 0; m->lastBackBuffer = false; }
}

void DrawQueue::Reset()
{
    Flush();
    if (m && m->gpuTiming && m->frame)
    {
        auto& t = m->timers[(m->frame-1) % ARRAYSIZE(m->timers)];
        m->immediate->End(t.end.Get());
        m->immediate->End(t.disjoint.Get());
    }
    m.reset();
}

bool DrawQueue::Enabled(Device& device)
{
    if (!m) { m = std::make_unique<Impl>(); m->Init(device); }
    if (m->profiling && !m->draws) m->firstDraw = Clock::now();
    ++m->draws;
    return m->mode != 0;
}

HRESULT DrawQueue::Draw(Device& device, const DrawPass& pass, const IndexedMesh& mesh, const MaterialPass& material,
    const std::array<ShaderAPITextureHandle_t, Slots>& textures, ShaderAPITextureHandle_t color,
    ShaderAPITextureHandle_t depth, bool sky, UINT reference, bool eligible)
{
    Bindings bindings;
    auto* library = device.GetTextures();
    for (UINT slot = 0; slot < Slots; ++slot)
    {
        if (!material.textures[slot]) continue;
        auto hr = library->ResolvePixelTexture(textures[slot], (sky && slot==0) || material.srgbTextures[slot],
            material.shadowTextures[slot], bindings.views[slot], bindings.samplers[slot]);
        if (FAILED(hr)) return hr;
    }
    auto* ctx = m->immediate;
    if (eligible && m->supported && m->mode > 1)
    {
        if (!m->count)
        {
            FlushPendingDraws();
            m->depth = device.m_msActive ? device.m_msDepth.Get() : library->DepthTarget(device.m_sceneDepth);
            D3D11_VIEWPORT viewports[D3D11_VIEWPORT_AND_SCISSORRECT_OBJECT_COUNT_PER_PIPELINE];
            UINT n = ARRAYSIZE(viewports);
            ctx->RSGetViewports(&n, viewports);
            if (n != 1 || !m->depth) eligible = false;
            else m->lanes[0].viewport = viewports[0];
        }
        if (eligible)
        {
            auto& p = m->packets[m->offset + m->count];
            HRESULT upload;
            if (m->usePages)
                upload = m->UploadPage(device, p, m->offset + m->count);
            else
            {
                auto& vs = device.GetShaderConstants(false);
                auto& ps = device.GetShaderConstants(true);
                auto& local = *p.constants;
                if (!local.vs.Matches(vs)) local.vs.Capture(vs);
                if (!local.ps.Matches(ps)) local.ps.Capture(ps);
                upload = local.vs.Upload(ctx);
                if (SUCCEEDED(upload)) upload = local.ps.Upload(ctx);
            }
            if (FAILED(upload))
            {
                Flush();
                m->supported = false;
                ++m->failures;
                return Draw(device, pass, mesh, material, textures, color, depth, sky, reference, false);
            }
            ++m->count;
            auto* target = device.m_msActive ?
                (material.srgbWrite ? device.m_msSrgb.Get() : device.m_msColor.Get()) :
                (material.srgbWrite ? device.m_colorSrgb.Get() : device.m_color.Get());
            auto *radiance=material.srgbWrite && (device.m_hdr.samples>1)==device.m_msActive ?
                device.m_hdr.target.Get():nullptr;
            // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
            auto *gloss=radiance?device.m_gloss.target.Get():nullptr;
            if (p.grid.Get()!=device.lightGrid.Get() || p.gloss!=gloss || p.radiance!=radiance || !p.Matches(pass, mesh, bindings, target, reference))
            // ---> Chest-Software
            {
                p.Release();
                m->changed = true;
                p.revision = ++m->revision;
                p.pass = &pass;
                p.mesh = mesh;
                p.vertices = mesh.vertices;
                p.indices = mesh.indices;
                p.target = target;
                p.radiance = radiance;
                // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
                p.grid = device.lightGrid;
                p.gloss = gloss;
                // ---> Chest-Software
                p.reference = reference;
                p.bindings = bindings;
                for (UINT i=0; i<Slots; ++i)
                    if (bindings.views[i]) { p.views[i]=bindings.views[i]; p.samplers[i]=bindings.samplers[i]; }
            }
            ++m->queued;
            pending = this;
            if (m->offset + m->count == Capacity) Flush();
            return S_OK;
        }
    }
    Flush();
    // Only reuse bindings on the same backbuffer/depth pair. Any external
    // context access or target change may have unbound overlapping SRVs.
    const bool screen = color == SHADER_RENDERTARGET_BACKBUFFER && depth == SHADER_RENDERTARGET_DEPTHBUFFER;
    const bool srgb = sky || material.srgbWrite;
    const bool reuse = screen && m->lastBackBuffer && m->lastSrgb == srgb &&
        device.BindingEpoch() == m->lastEpoch;
    HRESULT hr = S_OK;
    if (!reuse)
    {
        hr = device.SetRenderTarget(color, depth, srgb);
        if (FAILED(hr)) return hr;
    }
    bindings.Bind(ctx, reuse ? &m->lastBindings : nullptr);
    m->lastBindings = bindings;
    m->lastBackBuffer = screen;
    m->lastSrgb = srgb;
    m->lastEpoch = device.BindingEpoch();
    // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
    ctx->PSSetConstantBuffers(3,1,device.lightGrid.GetAddressOf());
    // ---> Chest-Software
    hr = device.GetShaderConstants(false).Bind(ctx, false);
    if (SUCCEEDED(hr)) hr = device.GetShaderConstants(true).Bind(ctx, true);
    return FAILED(hr) ? hr : pass.DrawIndexed(ctx, mesh, reference);
}

void DrawQueue::BeforeWrite(ID3D11Buffer* buffer)
{
    for (UINT i=0; i<m->count; ++i)
    {
        const auto& mesh = m->packets[m->offset + i].mesh;
        if (mesh.vertices == buffer || mesh.indices == buffer) { Flush(); return; }
    }
}

void DrawQueue::Flush()
{
    if (!m || !m->count) return;
    pending = nullptr;
    auto& q = *m;
    q.Unmap();
    q.longest = std::max(q.longest, q.count);
    q.lastBackBuffer = false;
    // A changed group can use all recording contexts. After it repeats,
    // cache the whole group as one list instead of restoring state up to
    // seven times per group per frame. Constants are uploaded separately.
    const bool merge = !q.changed && q.count >= 8;
    q.changed = false;
    const UINT n = merge ? 2 : (q.count < 32 ? 1 : std::clamp(q.count / q.threshold, 1u, q.mode));
    for (UINT i=0; i<n; ++i)
    {
        auto& lane = q.lanes[i];
        lane.first = q.packets.get() + q.offset + (merge ? 0 : i*q.count/n);
        lane.last = q.packets.get() + q.offset + (i+1)*q.count/n;
        lane.depth = q.depth;
        lane.viewport = q.lanes[0].viewport;
        if (!i) continue;
        auto& range = q.ranges[lane.first - q.packets.get()];
        lane.cached = range.list && range.count == UINT(lane.last-lane.first) &&
            range.depth == lane.depth && !std::memcmp(&range.viewport, &lane.viewport, sizeof(lane.viewport)) &&
            std::all_of(lane.first, lane.last, [&](const Packet& p) { return p.revision <= range.revision; });
        if (!lane.cached) SubmitThreadpoolWork(lane.work);
        else lane.tid = 0;
    }
    if (!merge && FAILED(q.lanes[0].Record(q.immediate)))
    {
        ++q.failures;
        q.supported = false;
        OutputDebugStringA("DX11 main draw group failed, disabling parallel recording.\n");
    }
    if (merge) q.lanes[0].tid = GetCurrentThreadId();
    UINT unique = 1;
    for (UINT i=1; i<n; ++i)
    {
        auto& lane = q.lanes[i];
        auto& range = q.ranges[lane.first - q.packets.get()];
        if (lane.cached)
        {
            q.immediate->ExecuteCommandList(range.list.Get(), TRUE);
            ++q.reused;
            continue;
        }
        auto start = q.profiling ? Clock::now() : Clock::time_point{};
        WaitForThreadpoolWorkCallbacks(lane.work, FALSE);
        if (q.profiling)
        {
            q.waitMs += std::chrono::duration<double, std::milli>(Clock::now()-start).count();
            bool distinct = true;
            for (UINT j=0; j<i; ++j) distinct &= q.lanes[j].tid != lane.tid;
            if (distinct) ++unique;
        }
        if (lane.list)
        {
            q.immediate->ExecuteCommandList(lane.list.Get(), TRUE);
            range.list = std::move(lane.list);
            range.revision = q.revision;
            range.depth = lane.depth;
            range.viewport = lane.viewport;
            range.count = UINT(lane.last - lane.first);
            ++q.lists;
        }
        else
        {
            ++q.failures;
            // Retry the failed range directly, preserving the original order.
            auto& main = q.lanes[0];
            main.first = lane.first;
            main.last = lane.last;
            main.Record(q.immediate);
            q.supported = false;
        }
    }
    if (unique > 1) q.parallel += q.count;
    q.peak = std::max(q.peak, unique);
    q.offset += q.count;
    q.retained = std::max(q.retained, q.offset);
    if (q.offset == Capacity) { q.Trim(0); q.offset = 0; }
    q.count = 0;
}

void DrawQueue::Frame(Device& device, bool vsync)
{
    Flush();
    const bool profile = m && m->profiling;
    const auto gpu = profile ? m->Timestamp() : -1;
    const auto start = profile ? Clock::now() : Clock::time_point{};
    if (FAILED(device.Present(vsync))) OutputDebugStringA("Source DX11 present failed.\n");
    if (!m) return;
    auto& q = *m;
    q.Trim(q.offset);
    q.offset = 0;
    if (profile)
    {
        const auto now = Clock::now();
        if (q.gpuTiming)
        {
            auto& t = q.timers[q.frame % ARRAYSIZE(q.timers)];
            q.immediate->Begin(t.disjoint.Get());
            q.immediate->End(t.start.Get());
            t.active = true;
        }
        const auto ms = [now](Clock::time_point t) { return std::chrono::duration<double, std::milli>(now-t).count(); };
        std::fprintf(q.log,"%u,%u,%d,%u,%u,%u,%u,%u,%u,%u,%.4f,%.4f,%.4f,%.4f,%d,%.4f,%lu,%u,%d\n",
            q.frame,q.mode,q.supported,q.draws,q.queued,q.longest,q.parallel,q.lists,q.peak,q.failures,
            q.frame ? ms(q.lastPresent) : 0, ms(start),q.waitMs,gpu,vsync,q.draws ? ms(q.firstDraw)-ms(start) : 0,GetCurrentThreadId(),q.reused,q.usePages);
        q.lastPresent = now;
        if (++q.frame % 60 == 0) std::fflush(q.log);
        if (q.cycle)
        {
            constexpr UINT modes[] = {0,1,2,4,8};
            q.mode = q.paired ? ((q.frame/240)%2 ? 8 : 1) : modes[(q.frame/120) % ARRAYSIZE(modes)];
        }
    }
    q.reused = 0;
    q.draws = q.queued = q.longest = q.parallel = q.lists = q.failures = 0;
    q.peak = 1;
    q.waitMs = 0;
}
}
