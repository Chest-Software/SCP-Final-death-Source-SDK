// Copyright (c) 2026 Chest-Software (REKISX)
// SPDX-License-Identifier: LicenseRef-MITNC-1.0
#pragma once

#include <windows.h>
#include <atomic>
#include <cstdint>
#include <cstdio>

namespace scp::dx11
{
// Bounded, allocation-free error reporting for normal shipped builds. Keep
// repetitive errors in a render loop from flooding the game's stderr.
inline bool FirstRendererFailure(const char* operation, std::uint32_t code) noexcept
{
    static std::atomic<std::uint64_t> seen[128]{};
    std::uint64_t key=5381u+code;
    for (const auto* p=reinterpret_cast<const unsigned char*>(operation);*p;++p)
        key=key*33u+*p;
    if (!key) key=1;
    const auto first=static_cast<unsigned>(key%128);
    for (unsigned i=0;i<128;++i)
    {
        auto& slot=seen[(first+i)%128];
        auto prior=slot.load(std::memory_order_relaxed);
        if (!prior && slot.compare_exchange_strong(prior,key,std::memory_order_relaxed))
            return true;
        if (prior==key) return false;
    }
    return false;
}

inline void ReportRendererFailure(const char* operation, HRESULT result, const char* detail=nullptr) noexcept
{
    if (!operation || SUCCEEDED(result) ||
        !FirstRendererFailure(operation,static_cast<std::uint32_t>(result)))
        return;
    std::fprintf(stderr,"SCP DX11 error: %s (0x%08lx)%s%s\n",
                 operation,static_cast<unsigned long>(result),
                 detail && *detail ? ": " : "",detail && *detail ? detail : "");
    std::fflush(stderr);
}
}
