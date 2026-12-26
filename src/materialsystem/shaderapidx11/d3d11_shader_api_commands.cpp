// Copyright (c) 2026 Chest-Software (REKISX)
// SPDX-License-Identifier: LicenseRef-MITNC-1.0
#include "d3d11_shader_api.h"

#include <array>
#include <cstring>

#include "materialsystem/ishadersystem_declarations.h"
#include "shaderapi/commandbuffer.h"

namespace scp::dx11
{
namespace
{
template<typename T>
T Read(const uint8*& command)
{
    T value;
    std::memcpy(&value, command, sizeof(T));
    command += sizeof(T);
    return value;
}
}

void ShaderAPI::ExecuteCommandBuffer(uint8* begin)
{
    if (!begin || !m_commandsSupported)
        return;
    const uint8* command = begin;
    std::array<const uint8*, 32> returnAddresses{};
    size_t depth = 0;
    // The Source ABI provides an instruction pointer. Buffer writers guarantee the storage size.
    for (size_t i = 0; command && i < 65536; ++i)
    {
        const auto opcode = Read<int>(command);
        switch (opcode)
        {
        case CBCMD_END:
            if (!depth)
                return;
            command = returnAddresses[--depth];
            break;
        case CBCMD_JUMP:
            command = Read<const uint8*>(command);
            break;
        case CBCMD_JSR:
        {
            const auto* callee = Read<const uint8*>(command);
            if (depth == returnAddresses.size())
            {
                m_commandsSupported = false;
                return;
            }
            returnAddresses[depth++] = command;
            command = callee;
            break;
        }
        case CBCMD_SET_PIXEL_SHADER_FLOAT_CONST:
        case CBCMD_SET_VERTEX_SHADER_FLOAT_CONST:
        case CBCMD_SET_VERTEX_SHADER_FLOAT_CONST_REF:
        {
            const auto first = Read<int>(command);
            const auto count = Read<int>(command);
            if (first < 0 || count < 0 || first > 256 || count > 256 - first)
            {
                m_commandsSupported = false;
                return;
            }
            if (opcode == CBCMD_SET_VERTEX_SHADER_FLOAT_CONST_REF)
            {
                SetVertexShaderConstant(first, Read<const float*>(command), count, false);
            }
            else
            {
                std::array<float, 256 * 4> values;
                const size_t bytes = count * 4 * sizeof(float);
                std::memcpy(values.data(), command, bytes);
                command += bytes;
                if (opcode == CBCMD_SET_VERTEX_SHADER_FLOAT_CONST)
                    SetVertexShaderConstant(first, values.data(), count, false);
                else
                    SetPixelShaderConstant(first, values.data(), count, false);
            }
            break;
        }
        case CBCMD_SETPIXELSHADERFOGPARAMS:
            SetPixelShaderFogParams(Read<int>(command));
            break;
        case CBCMD_STORE_EYE_POS_IN_PSCONST:
        {
            const auto reg = Read<int>(command);
            float eye[4]{0, 0, 0, m_fogZ};
            GetWorldSpaceCameraPosition(eye);
            SetPixelShaderConstant(reg, eye, 1, false);
            break;
        }
        case CBCMD_COMMITPIXELSHADERLIGHTING:
            CommitPixelShaderLighting(Read<int>(command));
            break;
        case CBCMD_SETPIXELSHADERSTATEAMBIENTLIGHTCUBE:
            SetPixelShaderStateAmbientLightCube(Read<int>(command), false);
            break;
        case CBCMD_SETAMBIENTCUBEDYNAMICSTATEVERTEXSHADER:
            SetVertexShaderStateAmbientLightCube();
            break;
        case CBCMD_SET_DEPTH_FEATHERING_CONST:
        {
            const auto reg = Read<int>(command);
            SetDepthFeatheringPixelShaderConstant(reg, Read<float>(command));
            break;
        }
        case CBCMD_BIND_STANDARD_TEXTURE:
        {
            const auto sampler = static_cast<Sampler_t>(Read<int>(command));
            BindStandardTexture(sampler, static_cast<StandardTextureId_t>(Read<int>(command)));
            break;
        }
        case CBCMD_BIND_SHADERAPI_TEXTURE_HANDLE:
        {
            const auto sampler = static_cast<Sampler_t>(Read<int>(command));
            BindTexture(sampler, Read<ShaderAPITextureHandle_t>(command));
            break;
        }
        case CBCMD_SET_PSHINDEX:
            SetPixelShaderIndex(Read<int>(command));
            break;
        case CBCMD_SET_VSHINDEX:
            SetVertexShaderIndex(Read<int>(command));
            break;
        case CBCMD_SET_VERTEX_SHADER_FLASHLIGHT_STATE:
            SetVertexShaderConstant(Read<int>(command), &m_flashlightTransform[0][0], 4, false);
            break;
        default:
            Printf("SCP DX11: command buffer opcode %d is unsupported.\n", opcode);
            m_commandsSupported = false;
            return;
        }
    }
    m_commandsSupported = false;
}

void ShaderAPI::CommitPixelShaderLighting(int first)
{
    // Skin and Phong pixel shaders also use vertex-stage attenuation.
    CommitVertexLights();
    std::array<std::array<float, 4>, 6> packed{};
    for (size_t i = 0; i < 3; ++i)
    {
        const auto& light = m_lights[i];
        if (light.m_Type != MATERIAL_LIGHT_DISABLE)
        {
            packed[2 * i] = {light.m_Color.x, light.m_Color.y, light.m_Color.z, 0};
            packed[2 * i + 1] = {light.m_Position.x, light.m_Position.y, light.m_Position.z, 0};
        }
    }
    const auto& fourth = m_lights[3];
    if (fourth.m_Type != MATERIAL_LIGHT_DISABLE)
    {
        packed[0][3] = fourth.m_Color.x;
        packed[1][3] = fourth.m_Color.y;
        packed[2][3] = fourth.m_Color.z;
        packed[3][3] = fourth.m_Position.x;
        packed[4][3] = fourth.m_Position.y;
        packed[5][3] = fourth.m_Position.z;
    }
    SetPixelShaderConstant(first, packed.front().data(), packed.size(), false);
}
}
