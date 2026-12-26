#include "log.h"

#include <stdarg.h>
#include <stdio.h>
#include "windows_includes.h"

namespace dxup {

  namespace log {

    void internal_write(const char* prefix, const char* fmt, va_list list) {
      char buffer[1024];
      char buffer2[1024];
      vsnprintf(buffer, 1024, fmt, list);

      // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
      snprintf(buffer2, 1024, "DXUP [%s] %s\n", prefix, buffer);
      // ---> Chest-Software
      
      OutputDebugStringA(buffer2);
    }

  }

}
