// <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
#pragma once
#include <string>

// One isolated context per document. The host supplies local MOD scripts.
class SourceMenuScript {
public:
    SourceMenuScript() = default;
    SourceMenuScript(const SourceMenuScript&) = delete;
    SourceMenuScript& operator=(const SourceMenuScript&) = delete;
    ~SourceMenuScript();
    bool Start(std::string& markup, const std::string& program, bool pause=false, unsigned modeCount=0);
    std::string Activate(unsigned index);
private:
    struct VM;
    VM* vm = nullptr;
};
// ---> Chest-Software
