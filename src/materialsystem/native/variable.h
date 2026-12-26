// Copyright (c) 2026 Chest-Software (REKISX)
// SPDX-License-Identifier: LicenseRef-MITNC-1.0
#pragma once
#include "materialsystem/imaterialvar.h"
#include <cmath>
#include <string>

namespace
{
// The engine and the client also read the SDK's inline Fast accessors.
// Keep the base-class numeric fields in sync with all typed setters.
class MaterialVariable final : public IMaterialVar
{
    IMaterial* owner;
    std::string name, text;
    ITexture* texture = nullptr;
    IMaterial* material = nullptr;
    FourCC code = FOURCC_UNKNOWN;
    void* data = nullptr;
    VMatrix matrix;

    void Store(MaterialVarType_t type, const std::string& value)
    {
        text = value;
        m_pStringVal = text.data();
        m_Type = type;
        m_intVal = 0;
        m_VecVal.Init(0,0,0,0);
        m_nNumVectorComps = 0;
        if (texture) texture->DecrementReferenceCount();
        texture = nullptr;
        material = nullptr;
    }

public:
    MaterialVariable(IMaterial* parent, const char* key) : owner(parent), name(key)
    {
        m_Name = CUtlSymbol(key);
        m_nTempIndex = m_bFakeMaterialVar = 0;
        matrix.Identity();
        SetUndefined();
    }
    ~MaterialVariable() { if (texture) texture->DecrementReferenceCount(); }
    MaterialVariable(const MaterialVariable&) = delete;
    MaterialVariable& operator=(const MaterialVariable&) = delete;
    const char* GetName() const override { return name.c_str(); }
    MaterialVarSym_t GetNameAsSymbol() const override { return m_Name; }
    IMaterial* GetOwningMaterial() override { return owner; }
    bool IsDefined() const override { return GetType() != MATERIAL_VAR_TYPE_UNDEFINED; }
    void SetUndefined() override { Store(MATERIAL_VAR_TYPE_UNDEFINED, ""); }
    void SetFloatValue(float f) override
    {
        Store(MATERIAL_VAR_TYPE_FLOAT, std::to_string(f));
        m_VecVal[0] = f;
        m_intVal = static_cast<int>(f);
    }
    void SetIntValue(int i) override
    {
        Store(MATERIAL_VAR_TYPE_INT, std::to_string(i));
        m_VecVal[0] = static_cast<float>(i);
        m_intVal = i;
    }
    void SetStringValue(const char* s) override
    {
        Store(MATERIAL_VAR_TYPE_STRING, s ? s : "");
        m_VecVal[0] = std::strtof(text.c_str(), nullptr);
        m_intVal = static_cast<int>(m_VecVal[0]);
    }
    const char* GetStringValue() const override { return text.c_str(); }
    void SetTextureValue(ITexture* t) override
    {
        if (GetType() == MATERIAL_VAR_TYPE_TEXTURE && texture == t) return;
        Store(MATERIAL_VAR_TYPE_TEXTURE, t ? t->GetName() : "");
        if (t) t->IncrementReferenceCount();
        texture = t;
    }
    ITexture* GetTextureValue() override { return texture; }
    void SetMaterialValue(IMaterial* m) override
    {
        Store(MATERIAL_VAR_TYPE_MATERIAL, m ? m->GetName() : "");
        material = m;
    }
    IMaterial* GetMaterialValue() override { return material; }
    void SetFourCCValue(FourCC tag, void* p) override
    {
        Store(MATERIAL_VAR_TYPE_FOURCC, "");
        code = tag; data = p;
    }
    void GetFourCCValue(FourCC* tag, void** p) override
    {
        if (tag) *tag = GetType() == MATERIAL_VAR_TYPE_FOURCC ? code : FOURCC_UNKNOWN;
        if (p) *p = GetType() == MATERIAL_VAR_TYPE_FOURCC ? data : nullptr;
    }
    void SetMatrixValue(const VMatrix& m) override
    {
        Store(MATERIAL_VAR_TYPE_MATRIX, "");
        std::memmove(&matrix[0][0], &m[0][0], sizeof(float)*16);
    }
    const VMatrix& GetMatrixValue() override { return matrix; }
    bool MatrixIsIdentity() const override { return matrix.IsIdentity(); }
    void SetVecValue(const float* v, int count) override
    {
        if (!v || count < 1 || count > 4) return;
        float values[4]{};
        std::copy_n(v, count, values);
        std::string formatted = "[";
        for (int i = 0; i < count; ++i) formatted += " " + std::to_string(values[i]);
        Store(MATERIAL_VAR_TYPE_VECTOR, formatted + " ]");
        m_nNumVectorComps = count;
        std::copy_n(values, 4, m_VecVal.Base());
        m_intVal = static_cast<int>(values[0]);
    }
    void SetVecValue(float x, float y) override { float v[]{x,y}; SetVecValue(v,2); }
    void SetVecValue(float x, float y, float z) override { float v[]{x,y,z}; SetVecValue(v,3); }
    void SetVecValue(float x, float y, float z, float w) override { float v[]{x,y,z,w}; SetVecValue(v,4); }
    void SetVecComponentValue(float f, int i) override
    {
        if (i < 0 || i > 3) return;
        m_VecVal[i] = f;
        SetVecValue(m_VecVal.Base(), std::max(i+1, VectorSizeFast()));
    }
    void GetLinearVecValue(float* v, int count) const override
    {
        if (!v) return;
        for (int i = 0; i < std::min(count,4); ++i)
            v[i] = i == 3 ? m_VecVal[i] : std::pow(std::max(0.f,m_VecVal[i]),2.2f);
    }
    void SetValueAutodetectType(const char* val) override
    {
        if (!val) return SetUndefined();
        const char* p = val + std::strspn(val, " \t");
        if (*p == '[' || *p == '{')
        {
            const float scale = *p++ == '{' ? 1.f/255.f : 1.f;
            float v[4]{};
            int n = 0;
            while (n < 4)
            {
                char* next;
                float component = std::strtof(p, &next);
                if (p == next) break;
                v[n++] = component*scale;
                p = next;
            }
            if (n) return SetVecValue(v,n);
        }
        char* end;
        long i = std::strtol(p,&end,10);
        if (end != p && !*end) return SetIntValue(i);
        float f = std::strtof(p,&end);
        if (end != p && !*end) return SetFloatValue(f);
        SetStringValue(val);
    }
    void CopyFrom(IMaterialVar* src) override
    {
        if (!src || src == this) return;
        switch (src->GetType())
        {
        case MATERIAL_VAR_TYPE_TEXTURE: return SetTextureValue(src->GetTextureValue());
        case MATERIAL_VAR_TYPE_MATERIAL: return SetMaterialValue(src->GetMaterialValue());
        case MATERIAL_VAR_TYPE_FLOAT: return SetFloatValue(src->GetFloatValue());
        case MATERIAL_VAR_TYPE_INT: return SetIntValue(src->GetIntValue());
        case MATERIAL_VAR_TYPE_VECTOR: return SetVecValue(src->GetVecValue(),src->VectorSize());
        case MATERIAL_VAR_TYPE_STRING: return SetStringValue(src->GetStringValue());
        case MATERIAL_VAR_TYPE_MATRIX: return SetMatrixValue(src->GetMatrixValue());
        case MATERIAL_VAR_TYPE_FOURCC:
        {
            FourCC tag; void* p;
            src->GetFourCCValue(&tag, &p);
            return SetFourCCValue(tag,p);
        }
        default: SetUndefined();
        }
    }
    int GetIntValueInternal() const override { return GetIntValueFast(); }
    float GetFloatValueInternal() const override { return GetFloatValueFast(); }
    const float* GetVecValueInternal() const override { return GetVecValueFast(); }
    void GetVecValueInternal(float* v, int n) const override
    {
        if (v && n > 0) GetVecValueFast(v, std::min(n,4));
    }
    int VectorSizeInternal() const override { return VectorSizeFast(); }
};
}
