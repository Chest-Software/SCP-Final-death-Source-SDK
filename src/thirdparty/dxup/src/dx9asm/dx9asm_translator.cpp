#include "dx9asm_translator.h"
#include "dx9asm_operations.h"
#include "dx9asm_modifiers.h"
#include "../util/config.h"
#include "../util/misc_helpers.h"
#include "dxbc_bytecode.h"

namespace dxup {

  namespace dx9asm {

    bool ShaderCodeTranslator::handleOperation(uint32_t token) {
      DX9Operation operation{ *this, token };
      // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
      if (m_invalid)
        return false;
      // ---> Chest-Software
      if (!operation.isValid()) {
        log::fail("Unknown opcode %lu encountered!", opcode(token));
        return false;
      }
      // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
      if (m_alphaTest.function != D3DCMP_ALWAYS && operation.getOpcode() == D3DSIO_RET)
        return false;
      // ---> Chest-Software

      if (config::getBool(config::ShaderSpew))
        log::msg("Translating operation %s.", operation.getName());

      if (operation.isUnique())
        return handleUniqueOperation(operation);
      else
        return handleStandardOperation(operation);

      return true;
    }

    // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
    DXBCOperand ShaderCodeTranslator::redirectPrimaryColor(DXBCOperand output) {
      if (m_alphaTest.function == D3DCMP_ALWAYS && !filter().code && !m_alphaTest.hdrOutput)
        return output;
      if (!m_redirectPrimaryColor) {
        m_primaryColor = getRegisterMap().getNextInternalTemp();
        m_redirectPrimaryColor = true;
      }
      return m_primaryColor;
    }

    void ShaderCodeTranslator::emitAlphaTest(DXBCOperand color) {
      if (m_alphaTest.function == D3DCMP_ALWAYS)
        return;
      const auto select = [](D3D10_SB_4_COMPONENT_NAME component) {
        return ENCODE_D3D10_SB_OPERAND_4_COMPONENT_SELECTION_MODE(D3D10_SB_OPERAND_4_COMPONENT_SELECT_1_MODE) |
          ENCODE_D3D10_SB_OPERAND_4_COMPONENT_SELECT_1(component);
      };
      color.setSwizzleOrWritemask(select(D3D10_SB_4_COMPONENT_W));
      auto test = getRegisterMap().getNextInternalTemp();
      test.setSwizzleOrWritemask(D3D10_SB_OPERAND_4_COMPONENT_MASK_X);

      const uint32_t ref = m_alphaTest.reference;
      DXBCOperand reference{ref, ref, ref, ref};
      DXBCOperation compare{D3D10_SB_OPCODE_EQ, false};
      compare.appendOperand(test);
      switch (m_alphaTest.function) {
        case D3DCMP_LESS: compare.setOpcode(D3D10_SB_OPCODE_LT).appendOperand(color).appendOperand(reference); break;
        case D3DCMP_EQUAL: compare.appendOperand(color).appendOperand(reference); break;
        case D3DCMP_LESSEQUAL: compare.setOpcode(D3D10_SB_OPCODE_GE).appendOperand(reference).appendOperand(color); break;
        case D3DCMP_GREATER: compare.setOpcode(D3D10_SB_OPCODE_LT).appendOperand(reference).appendOperand(color); break;
        case D3DCMP_NOTEQUAL: compare.setOpcode(D3D10_SB_OPCODE_NE).appendOperand(color).appendOperand(reference); break;
        case D3DCMP_GREATEREQUAL: compare.setOpcode(D3D10_SB_OPCODE_GE).appendOperand(color).appendOperand(reference); break;
        default: compare.setOpcode(D3D10_SB_OPCODE_MOV).appendOperand({0, 0, 0, 0}); break;
      }
      compare.push(*this);
      test.setSwizzleOrWritemask(select(D3D10_SB_4_COMPONENT_X));
      DXBCOperation{D3D10_SB_OPCODE_DISCARD, false}
        .setExtra(ENCODE_D3D10_SB_INSTRUCTION_TEST_BOOLEAN(D3D10_SB_INSTRUCTION_TEST_ZERO))
        .appendOperand(test).push(*this);
    }

    void ShaderCodeTranslator::emitColor(DXBCOperand source, DXBCOperand target) {
      emitAlphaTest(source);
      source.setSwizzleOrWritemask(noSwizzle);
      target.setSwizzleOrWritemask(writeAll);
      DXBCOperation{D3D10_SB_OPCODE_MOV, false}.appendOperand(target).appendOperand(source).push(*this);
    }
    // ---> Chest-Software

    bool ShaderCodeTranslator::translate() {
      // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
      // Reserve FXC scratch registers before mapping Source temporaries.
      DXBCOperand position, visibility;
      if (filter().code) {
        markIndirect(); // expose all of b0, including renderer constants c240..246
        for (uint32_t i = 0; i < filter().temps; ++i) m_map.getNextInternalTemp();
        position = m_map.getNextInternalTemp();
        visibility = m_map.getNextInternalTemp();
      }
      // ---> Chest-Software
      nextToken(); // Skip header.

      uint32_t token = nextToken();
      while (token != D3DPS_END()) {
        if (!handleOperation(token))
          return false;
        token = nextToken();
      }
      // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
      if (m_invalid || m_head != m_end || !m_map.isValid())
        return false;
      // ---> Chest-Software

      // r0 in SM1 is the colour output register. Move r0 -> target here.
      if (getShaderType() == ShaderType::Pixel && getMajorVersion() == 1) {
        RegisterMapping* r0 = getRegisterMap().getRegisterMapping(D3DSPR_TEMP, 0);
        if (r0 != nullptr) {
          DXBCOperand r0Op = r0->dxbcOperand;
          RegisterMapping* target = getRegisterMap().lookupOrCreateRegisterMapping(
            *this,
            D3DSPR_COLOROUT,
            0,
            0,
            writeAll
          );

          // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
          emitColor(r0Op, target->dxbcOperand);
          // ---> Chest-Software
        }
      // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
      }
      else if (m_redirectPrimaryColor) {
        const auto* target = getRegisterMap().getRegisterMapping(D3DSPR_COLOROUT, 0);
        if (filter().code) {
          bool found = false;
          for (const auto& m : m_map.getRegisterMappings()) {
            if (m.dclInfo.type != UsageType::Input || m.dclInfo.usage != D3DDECLUSAGE_TEXCOORD ||
                m.dclInfo.usageIndex != filter().texcoord || (m.readMask & 0x70) != 0x70) continue;
            auto input = m.dxbcOperand;
            position.setSwizzleOrWritemask(0x70);
            input.setSwizzleOrWritemask(noSwizzle);
            DXBCOperation{D3D10_SB_OPCODE_MOV, false}.appendOperand(position).appendOperand(input).push(*this);
            found = true;
            break;
          }
          if (!found) return false;
          m_dxbcCode.insert(m_dxbcCode.end(),filter().code,filter().code + filter().words);
          auto rgb = m_primaryColor;
          rgb.setSwizzleOrWritemask(0x70);
          m_primaryColor.setSwizzleOrWritemask(noSwizzle);
          visibility.setSwizzleOrWritemask(ENCODE_D3D10_SB_OPERAND_4_COMPONENT_SELECTION_MODE(D3D10_SB_OPERAND_4_COMPONENT_SELECT_1_MODE));
          DXBCOperation{D3D10_SB_OPCODE_MUL, false}.appendOperand(rgb).appendOperand(m_primaryColor)
            .appendOperand(visibility).push(*this);
        }
        emitColor(m_primaryColor, target->dxbcOperand);
        // Keep pre-UNORM radiance for the main view. Existing explicit MRT shaders
        // retain their own outputs. The second view is unbound on other passes.
        if (m_alphaTest.hdrOutput && !m_map.getRegisterMapping(D3DSPR_COLOROUT,1)) {
          auto* hdr=m_map.lookupOrCreateRegisterMapping(*this,D3DSPR_COLOROUT,1,0,writeAll);
          auto dest=hdr->dxbcOperand, src=m_primaryColor;
          dest.setSwizzleOrWritemask(writeAll);
          src.setSwizzleOrWritemask(noSwizzle);
          DXBCOperation{D3D10_SB_OPCODE_MOV,false}.appendOperand(dest).appendOperand(src).push(*this);
        }
      }
      else if (m_alphaTest.function != D3DCMP_ALWAYS) {
        return false;
      // ---> Chest-Software
      }

      DXBCOperation{ D3D10_SB_OPCODE_RET, false }.push(*this);

      return true;
    }
  
    // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
    void toDXBC(const uint32_t* dx9asm, size_t words, ShaderBytecode** dxbc, AlphaTest alpha) {
    // ---> Chest-Software
      InitReturnPtr(dxbc);

      if (dxbc == nullptr) {
        log::fail("toDXBC called with null ShaderBytecode to return.");
        return;
      }

      // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
      if (dx9asm == nullptr || words < 2)
        return;
      ShaderCodeTranslator translator;
      translator.reset(dx9asm, words, alpha);
      // ---> Chest-Software

      if (!translator.translate()) {
        log::fail("Failed to translate shader fatally!");
        return;
      }

      *dxbc = new ShaderBytecode{translator};
    }

  }

}
