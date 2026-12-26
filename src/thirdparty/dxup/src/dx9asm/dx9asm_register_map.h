#pragma once
#include "dx9asm_register_mapping.h"
#include "dx9asm_meta.h"

namespace dxup {

  namespace dx9asm {

    class ShaderCodeTranslator;

    struct TransientRegisterMapping {
      uint32_t dxbcRegNum;

      uint32_t d3d9UsageIndex;
      uint32_t d3d9Usage;

      const char* dxbcSemanticName;
      uint32_t dxbcSemanticIndex;
    };

    class RegisterMap {
    public:
      inline void reset() {
        m_registerMap.clear();
        // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
        m_nextTemp = 0;
        m_valid = true;
        // ---> Chest-Software
      }

      // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
      bool isValid() const { return m_valid; }
      // ---> Chest-Software

      inline const RegisterMapping* getRegisterMapping(const DX9Operand& operand) const {
        return getRegisterMapping(operand);
      }

      inline RegisterMapping* getRegisterMapping(const DX9Operand& operand) {
        return getRegisterMapping(operand.getRegType(), operand.getRegNumber());
      }

      inline const RegisterMapping* getRegisterMapping(uint32_t type, uint32_t index) const {
        return getRegisterMapping(type, index);
      }

      inline RegisterMapping* getRegisterMapping(uint32_t type, uint32_t index) {
        for (RegisterMapping& mapping : m_registerMap) {
          if (mapping.dx9Type == type && mapping.dx9Id == index)
            return &mapping;
        }
        return nullptr;
      }

      inline uint32_t getHighestIdForDXBCType(uint32_t type) const {
        const uint32_t invalidId = UINT32_MAX;

        uint32_t highestIdForType = invalidId;

        for (const RegisterMapping& lum : m_registerMap) {
          const DXBCOperand& lumOperand = lum.dxbcOperand;

          if (lumOperand.getRegisterType() == type) {
            highestIdForType = std::max(highestIdForType, lumOperand.getRegNumber());

            if (highestIdForType == invalidId)
              highestIdForType = lumOperand.getRegNumber();
          }
        }

        return highestIdForType;
      }

      // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
      static const std::vector<TransientRegisterMapping>& getTransientMappings();
      // ---> Chest-Software

      inline uint32_t getDXBCTypeCount(uint32_t type) const {
        uint32_t highestId = getHighestIdForDXBCType(type);
        if (highestId == UINT32_MAX)
          return 0;

        return highestId + 1;
      }

      RegisterMapping* lookupOrCreateRegisterMapping(const ShaderCodeTranslator& translator, uint32_t regType, uint32_t regNum, uint32_t readMask, uint32_t writeMask, bool readingLikeVSOutput = false);

      RegisterMapping* lookupOrCreateRegisterMapping(const ShaderCodeTranslator& translator, const DX9Operand& operand, uint32_t regOffset = 0);

      uint32_t getTransientId(DclInfo& info);

      inline void addRegisterMapping(bool transient, bool generateDXBCId, RegisterMapping& mapping) {
        DXBCOperand& dxbcOperand = mapping.dxbcOperand;
        if (generateDXBCId) {
          uint32_t& regNumber = dxbcOperand.getRegNumber();

          // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
          if (dxbcOperand.getRegisterType() == D3D10_SB_OPERAND_TYPE_TEMP) {
            regNumber = m_nextTemp++;
          }
          else if (!transient) {
          // ---> Chest-Software
            uint32_t highestIdForType = getHighestIdForDXBCType(dxbcOperand.getRegisterType());

            highestIdForType++;
            regNumber = highestIdForType;
          }
          else
            regNumber = getTransientId(mapping.dclInfo);
        }

        m_registerMap.push_back(mapping);
      }

      // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
      uint32_t getTotalTempCount() const { return m_nextTemp; }
      // ---> Chest-Software

      inline DXBCOperand getNextInternalTemp() {
        // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
        const auto index = m_nextTemp++;
        // ---> Chest-Software
        DXBCOperand op{ D3D10_SB_OPERAND_TYPE_TEMP, 1 };
        op.stripModifier();
        op.setRepresentation(0, D3D10_SB_OPERAND_INDEX_IMMEDIATE32);
        // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
        op.setData(&index, 1);
        // ---> Chest-Software

        return op;
      }

      inline std::vector<RegisterMapping>& getRegisterMappings() {
        return m_registerMap;
      }
    private:
      // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
      uint32_t m_nextTemp = 0;
      bool m_valid = true;
      // ---> Chest-Software
      std::vector<RegisterMapping> m_registerMap;
    };

  }

}
