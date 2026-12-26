// Copyright (c) 2026 Chest-Software (REKISX)
// SPDX-License-Identifier: LicenseRef-MITNC-1.0
#include "source_shader_vcs.h"

#include <cstddef>
#include <cstdlib>
#include <cstring>
#include <new>

#include "tier0/basetypes.h"
#include "materialsystem/shader_vcs_version.h"
#include "../../utils/lzma/C/LzmaDec.h"

namespace scp::dx11
{
namespace
{
constexpr auto InvalidFile = HRESULT_FROM_WIN32(ERROR_INVALID_DATA);
constexpr auto MissingCombo = HRESULT_FROM_WIN32(ERROR_NOT_FOUND);
constexpr std::uint32_t EndOfCombos = 0xffffffffu;
constexpr std::uint32_t EndOfProgram = 0x0000ffffu;
constexpr std::uint32_t LzmaMagic = 0x414d5a4cu;
constexpr size_t LzmaHeader = 12 + LZMA_PROPS_SIZE;

template <typename T>
T Read(const std::uint8_t* data)
{
    T value;
    std::memcpy(&value, data, sizeof(value));
    return value;
}

template <typename Record>
size_t MatchId(const std::uint8_t* dictionary, size_t count, std::uint32_t id)
{
    size_t first = 0;
    for (size_t past = count; first < past;)
    {
        const size_t middle = first + (past - first) / 2;
        if (Read<Record>(dictionary + middle * sizeof(Record)).m_nStaticComboID < id)
            first = middle + 1;
        else
            past = middle;
    }
    if (first < count && Read<Record>(dictionary + first * sizeof(Record)).m_nStaticComboID == id)
        return first;
    return count;
}

HRESULT ReadProgram(const std::uint8_t* data, size_t length, std::vector<std::uint32_t>& program)
{
    if (length < 2 * sizeof(std::uint32_t) || length % sizeof(std::uint32_t))
        return InvalidFile;
    const auto token = Read<std::uint32_t>(data);
    const auto stage = token >> 16;
    const auto majorVersion = (token >> 8) & 0xff;
    if ((stage != 0xfffe && stage != 0xffff) || majorVersion < 1 || majorVersion > 3 ||
        Read<std::uint32_t>(data + length - sizeof(token)) != EndOfProgram)
        return InvalidFile;
    program.resize(length / sizeof(std::uint32_t));
    std::memcpy(program.data(), data, length);
    return S_OK;
}

HRESULT ReadDiffProgram(const std::uint8_t* reference, size_t referenceSize,
    const std::uint8_t* diff, size_t diffSize, std::vector<std::uint32_t>& program)
{
    size_t cursor = 0;
    int referenceCursor = 0;
    std::vector<std::uint8_t> output;
    output.reserve(referenceSize);
    while (cursor < diffSize)
    {
        const std::uint8_t op = diff[cursor++];
        unsigned count = op & 0x7fu;
        int offset = 0;
        bool literal = op > 0 && op < 0x80;
        if (op == 0)
        {
            if (diffSize - cursor < 4)
                return InvalidFile;
            count = Read<std::uint16_t>(diff + cursor);
            offset = Read<std::int16_t>(diff + cursor + 2);
            cursor += 4;
        }
        else if (op == 0x80)
        {
            if (diffSize - cursor < 3)
                return InvalidFile;
            count = diff[cursor++];
            if (count)
            {
                offset = Read<std::int16_t>(diff + cursor);
                cursor += 2;
            }
            else
            {
                if (diffSize - cursor < 3)
                    return InvalidFile;
                literal = true;
                count = Read<std::uint16_t>(diff + cursor) | (static_cast<unsigned>(diff[cursor + 2]) << 16);
                cursor += 3;
            }
        }
        else if (!literal)
        {
            if (cursor == diffSize)
                return InvalidFile;
            offset = Read<std::int8_t>(diff + cursor++);
        }

        if (count > MAX_SHADER_UNPACKED_BLOCK_SIZE - output.size())
            return InvalidFile;
        if (literal)
        {
            if (count > diffSize - cursor)
                return InvalidFile;
            output.insert(output.end(), diff + cursor, diff + cursor + count);
            cursor += count;
        }
        else
        {
            const int begin = referenceCursor + offset;
            if (begin < 0 || static_cast<size_t>(begin) > referenceSize || count > referenceSize - begin)
                return InvalidFile;
            output.insert(output.end(), reference + begin, reference + begin + count);
            referenceCursor = begin + static_cast<int>(count);
        }
    }
    return ReadProgram(output.data(), output.size(), program);
}

HRESULT ReadDiffArchive(const std::uint8_t* data, size_t size, int staticIndex, int dynamicIndex,
    std::vector<std::uint32_t>& program)
{
    constexpr auto version2HeaderSize = offsetof(ShaderHeader_t_v4, m_nSourceCRC32);
    if (size < version2HeaderSize)
        return InvalidFile;
    const auto version = Read<std::int32_t>(data);
    const size_t headerSize = version == 4 ? sizeof(ShaderHeader_t_v4) : version2HeaderSize;
    const int total = Read<std::int32_t>(data + offsetof(ShaderHeader_t_v4, m_nTotalCombos));
    const int dynamic = Read<std::int32_t>(data + offsetof(ShaderHeader_t_v4, m_nDynamicCombos));
    const size_t referenceSize = Read<std::uint32_t>(data + offsetof(ShaderHeader_t_v4, m_nDiffReferenceSize));
    if (size < headerSize || referenceSize > size - headerSize || referenceSize > MAX_SHADER_UNPACKED_BLOCK_SIZE ||
        dynamic <= 0 || dynamicIndex >= dynamic || staticIndex % dynamic || staticIndex >= total || dynamicIndex >= total - staticIndex)
        return InvalidFile;

    const size_t dictionaryOffset = headerSize + referenceSize;
    if (static_cast<size_t>(total) > (size - dictionaryOffset) / sizeof(ShaderDictionaryEntry_t))
        return InvalidFile;
    const size_t dictionaryEnd = dictionaryOffset + static_cast<size_t>(total) * sizeof(ShaderDictionaryEntry_t);
    const size_t combo = static_cast<size_t>(staticIndex) + dynamicIndex;
    const auto entry = Read<ShaderDictionaryEntry_t>(data + dictionaryOffset + combo * sizeof(ShaderDictionaryEntry_t));
    if (entry.m_Offset == -1 || entry.m_Size == 0)
        return MissingCombo;
    if (entry.m_Offset < 0 || entry.m_Size < 0)
        return InvalidFile;
    const auto begin = static_cast<size_t>(entry.m_Offset);
    const auto length = static_cast<size_t>(entry.m_Size);
    if (begin < dictionaryEnd || begin > size || length > size - begin)
        return InvalidFile;
    return ReadDiffProgram(data + headerSize, referenceSize, data + begin, length, program);
}

HRESULT ReadProgramBlock(const std::uint8_t* data, size_t size, std::uint32_t requested,
    std::vector<std::uint32_t>& program)
{
    while (size >= 2 * sizeof(std::uint32_t))
    {
        const auto id = Read<std::uint32_t>(data);
        const auto length = Read<std::uint32_t>(data + sizeof(std::uint32_t));
        data += 2 * sizeof(std::uint32_t);
        size -= 2 * sizeof(std::uint32_t);

        if (length > size || length < 2 * sizeof(std::uint32_t) || length % sizeof(std::uint32_t))
            return InvalidFile;
        if (id == requested)
            return ReadProgram(data, length, program);
        data += length;
        size -= length;
    }
    return size ? InvalidFile : MissingCombo;
}

HRESULT ReadCombos(const std::uint8_t* data, size_t size, std::uint32_t dynamicIndex,
    std::vector<std::uint32_t>& program)
{
    std::vector<std::uint8_t> decoded;
    while (size >= sizeof(std::uint32_t))
    {
        const auto marker = Read<std::uint32_t>(data);
        data += sizeof(marker);
        size -= sizeof(marker);
        if (marker == EndOfCombos)
            return MissingCombo;

        const std::uint32_t length = marker & 0x3fffffffu;
        if (!length || length > MAX_SHADER_PACKED_SIZE || length > size)
            return InvalidFile;

        HRESULT result;
        switch (marker >> 30)
        {
        case 1:
        {
            if (length < LzmaHeader || Read<std::uint32_t>(data) != LzmaMagic)
                return InvalidFile;
            SizeT uncompressed = Read<std::uint32_t>(data + 4);
            SizeT compressed = Read<std::uint32_t>(data + 8);
            if (!uncompressed || uncompressed > MAX_SHADER_UNPACKED_BLOCK_SIZE ||
                compressed != length - LzmaHeader)
                return InvalidFile;

            decoded.resize(uncompressed);
            ISzAlloc allocator{[](void*, size_t bytes) { return std::malloc(bytes); },
                [](void*, void* buffer) { std::free(buffer); }};
            ELzmaStatus state;
            const auto status = LzmaDecode(decoded.data(), &uncompressed, data + LzmaHeader, &compressed,
                data + 12, LZMA_PROPS_SIZE, LZMA_FINISH_END, &state, &allocator);
            if (status != SZ_OK || uncompressed != decoded.size())
                return InvalidFile;
            result = ReadProgramBlock(decoded.data(), decoded.size(), dynamicIndex, program);
            break;
        }
        case 2:
            result = ReadProgramBlock(data, length, dynamicIndex, program);
            break;
        case 0:
            return E_NOTIMPL; // bzip2, used by older shader compilers
        default:
            return InvalidFile;
        }
        if (result != MissingCombo)
            return result;
        data += length;
        size -= length;
    }
    return InvalidFile;
}
}

HRESULT ReadSourceShader(const void* file, size_t size, int staticIndex, int dynamicIndex,
    std::vector<std::uint32_t>& program)
try
{
    program.clear();
    if (!file || size < sizeof(std::int32_t) || staticIndex < 0 || dynamicIndex < 0)
        return E_INVALIDARG;

    const auto* data = static_cast<const std::uint8_t*>(file);
    const auto version = Read<std::int32_t>(data);
    if (version == 2 || version == 4)
        return ReadDiffArchive(data, size, staticIndex, dynamicIndex, program);
    if (version != 5 && version != SHADER_VCS_VERSION_NUMBER)
        return E_NOTIMPL;
    if (size < sizeof(ShaderHeader_t))
        return InvalidFile;

    const auto header = Read<ShaderHeader_t>(data);
    if (header.m_nDynamicCombos <= 0 || dynamicIndex >= header.m_nDynamicCombos ||
        staticIndex % header.m_nDynamicCombos != 0 || header.m_nNumStaticCombos < 2)
        return InvalidFile;

    const auto* dictionary = data + sizeof(header);
    const size_t records = header.m_nNumStaticCombos;
    size_t remaining = size - sizeof(header);
    if (records > remaining / sizeof(StaticComboRecord_t))
        return InvalidFile;
    remaining -= records * sizeof(StaticComboRecord_t);

    auto id = static_cast<std::uint32_t>(staticIndex / header.m_nDynamicCombos);
    if (version == SHADER_VCS_VERSION_NUMBER)
    {
        const auto* aliasHeader = dictionary + records * sizeof(StaticComboRecord_t);
        if (remaining < sizeof(std::uint32_t))
            return InvalidFile;
        remaining -= sizeof(std::uint32_t);
        const size_t aliases = Read<std::uint32_t>(aliasHeader);
        const auto* aliasTable = aliasHeader + sizeof(std::uint32_t);
        if (aliases > remaining / sizeof(StaticComboAliasRecord_t))
            return InvalidFile;
        remaining -= aliases * sizeof(StaticComboAliasRecord_t);
        const auto alias = MatchId<StaticComboAliasRecord_t>(aliasTable, aliases, id);
        if (alias != aliases)
            id = Read<StaticComboAliasRecord_t>(aliasTable + alias * sizeof(StaticComboAliasRecord_t)).m_nSourceStaticCombo;
    }

    const size_t firstData = size - remaining;
    const auto headerEnd = Read<StaticComboRecord_t>(dictionary + (records - 1) * sizeof(StaticComboRecord_t));
    if (headerEnd.m_nStaticComboID != EndOfCombos || headerEnd.m_nFileOffset > size)
        return InvalidFile;

    const size_t entry = MatchId<StaticComboRecord_t>(dictionary, records - 1, id);
    if (entry == records - 1)
        return MissingCombo;

    const size_t begin = Read<StaticComboRecord_t>(dictionary + entry * sizeof(StaticComboRecord_t)).m_nFileOffset;
    const size_t end = Read<StaticComboRecord_t>(dictionary + (entry + 1) * sizeof(StaticComboRecord_t)).m_nFileOffset;
    if (begin < firstData || end > headerEnd.m_nFileOffset || begin >= end)
        return InvalidFile;

    return ReadCombos(data + begin, end - begin, static_cast<std::uint32_t>(dynamicIndex), program);
}
catch (const std::bad_alloc&)
{
    return E_OUTOFMEMORY;
}
}
