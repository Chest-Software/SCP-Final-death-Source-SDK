// Copyright (c) 2026 Chest-Software (REKISX)
// SPDX-License-Identifier: LicenseRef-MITNC-1.0
#include "probe_shader.h"
#include <cstdio>
#include <cstdlib>

namespace scp::dx11
{
// Specialize only known VCS interfaces before DXUP generates SM5. No archive edits.
// r32+ and c253+ are private to the translator (legacy PS ends at r31/c223).
inline void ProjectProbe(std::vector<uint32_t>& code, ProbeBinding binding)
{
    using U = uint32_t;
    if (binding.slot < 0 || code.size() < 5) return;
    const U major = (code[0] >> 8) & 255;
    if (major != 2 && major != 3) return;
    auto reg = [](U type, U id) -> U { return 0x80000000u | ((type & 7) << 28) | ((type & 24) << 8) | id; };
    constexpr U xyz = 7u << 16, all = 15u << 16, sw = 0xe40000u, neg = 1u << 24;
    auto channel = [](U i) { return i * 0x550000u; };
    const U sampler = reg(D3DSPR_SAMPLER, binding.slot);
    const U lo = reg(D3DSPR_CONST,253), hi = lo+1, center = lo+2;
    const U ray = reg(D3DSPR_TEMP,32), gap = ray+1, dist = ray+2, work = ray+3;
    U pos = 0;
    // Generic model VS always exports worldPos even if FXC stripped the PS input.
    if (major == 2 && binding.slot == 1) pos = reg(D3DSPR_TEXTURE,binding.worldTexCoord) | sw;
    bool declared = false;
    bool cube = false;
    std::vector<U> out;
    out.push_back(code.front());
    unsigned samples = 0;
    for (size_t i = 1; i < code.size(); )
    {
        const U op = code[i] & 65535;
        const size_t count = 1 + (op == D3DSIO_COMMENT ? (code[i] >> 16) & 32767 : (code[i] >> 24) & 15);
        if (count > code.size()-i) return;
        if (pos && !declared && op != D3DSIO_COMMENT && op != D3DSIO_DCL && op != D3DSIO_DEF &&
            op != D3DSIO_DEFB && op != D3DSIO_DEFI)
        {
            out.insert(out.end(),{U(D3DSIO_DCL)|(2u<<24),0x80000000u,(pos & ~sw)|xyz});
            declared = true;
        }
        if (op == D3DSIO_DCL && count == 3)
        {
            const U dst = code[i+2] & 0xf0001fffu;
            if (dst == sampler && (code[i+1] & D3DSP_TEXTURETYPE_MASK) == D3DSTT_CUBE) cube = true;
            if (major == 2 && binding.slot == 1 && (dst|sw) == pos)
            {
                declared = true;
                out.insert(out.end(),{code[i],code[i+1],code[i+2]|xyz});
                i += count;
                continue;
            }
            if ((code[i+2] & xyz) == xyz &&
                ((major == 2 && dst == reg(D3DSPR_TEXTURE,binding.worldTexCoord)) ||
                 (major == 3 && (dst & 0xf0001800u) == reg(D3DSPR_INPUT,0) &&
                  (code[i+1] & 0xf000fu) == (U(binding.worldTexCoord)<<16 | D3DDECLUSAGE_TEXCOORD))))
            { pos = dst | sw; declared = true; }
        }
        if (cube && pos && (op == D3DSIO_TEX || op == D3DSIO_TEXLDL) && count == 4 &&
            ((code[i] & 0x00ff0000u) == 0 || (code[i] & 0x00ff0000u) == 0x20000u) && (code[i+3] & 0xf0001fffu) == sampler)
        {
            auto emit = [&](U opcode, std::initializer_list<U> args) {
                out.push_back(opcode | (U(args.size()) << 24));
                out.insert(out.end(), args);
            };
            auto min3 = [&](U r) {
                emit(D3DSIO_MIN,{r|1<<16,r,r|channel(1)});
                emit(D3DSIO_MIN,{r|1<<16,r,r|channel(2)});
            };
            // Preserve explicit LOD in w. For each axis choose the forward face.
            emit(D3DSIO_MOV,{ray|(code[i] == (D3DSIO_TEX | (3u<<24)) ? xyz : all),code[i+2]});
            emit(D3DSIO_ADD,{gap|xyz,hi|sw,pos|neg});
            emit(D3DSIO_ADD,{dist|xyz,pos,lo|sw|neg});
            emit(D3DSIO_MIN,{work|xyz,gap|sw,dist|sw});
            min3(work); // negative outside the volume
            emit(D3DSIO_CMP,{gap|xyz,ray|sw,gap|sw,dist|sw});
            emit(D3DSIO_ABS,{dist|xyz,ray|sw});
            emit(D3DSIO_ADD,{work|14<<16,dist|0x900000u,lo|channel(3)|neg}); // xxyz
            emit(D3DSIO_MAX,{dist|xyz,dist|sw,lo|channel(3)});
            for (U j=0;j<3;++j) emit(D3DSIO_RCP,{dist|(1u<<(16+j)),dist|channel(j)});
            emit(D3DSIO_MUL,{dist|xyz,dist|sw,gap|sw});
            emit(D3DSIO_CMP,{dist|xyz,work|0xf90000u,dist|sw,hi|channel(3)}); // yzww
            min3(dist);
            // No valid axis for a degenerate vector. Supply a finite +X direction.
            emit(D3DSIO_ADD,{dist|2<<16,hi|channel(3),dist|neg});
            emit(D3DSIO_ADD,{dist|2<<16,dist|channel(1),lo|channel(3)|neg});
            emit(D3DSIO_MOV,{gap|xyz,center|channel(3)});
            emit(D3DSIO_MOV,{gap|1<<16,lo|channel(3)});
            emit(D3DSIO_CMP,{ray|xyz,dist|channel(1),ray|sw,gap|sw});
            emit(D3DSIO_MIN,{work|1<<16,work,dist|channel(1)});
            emit(D3DSIO_ADD,{gap|xyz,pos,center|sw|neg});
            emit(D3DSIO_MAD,{gap|xyz,ray|sw,dist,gap|sw});
            emit(D3DSIO_CMP,{ray|xyz,work,gap|sw,ray|sw});
            out.insert(out.end(),{code[i],code[i+1],ray|sw,code[i+3]});
            ++samples;
        }
        else out.insert(out.end(), code.begin()+i, code.begin()+i+count);
        i += count;
    }
    if (samples) code.swap(out);
    if (std::getenv("SCP_DX11_PROBE_TRACE"))
        std::fprintf(stderr,"Probe PS%u slot%d pos%u cube%d samples%u\n",major,binding.slot,pos,cube,samples);
}
}
