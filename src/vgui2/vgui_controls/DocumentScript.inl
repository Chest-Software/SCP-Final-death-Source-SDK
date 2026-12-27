// <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
// Compiled by the Windows-specific translation unit alongside WIC.
#include "DocumentScript.h"
#define USE_EDGEMODE_JSRT
#include <jsrt.h>
#include "DocumentP2CE.generated.inl"

struct SourceMenuScript::VM {
    HMODULE module = LoadLibraryExW(L"Chakra.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    JsRuntimeHandle runtime = nullptr;
    JsContextRef context = nullptr;
    JsSourceContext serial = 0;
    // Resolve at run time so Windows versions without JsRT can still use VGUI.
#define JS_API(name) decltype(&name) p##name = module ? reinterpret_cast<decltype(&name)>(GetProcAddress(module,#name)) : nullptr
    JS_API(JsCreateRuntime);
    JS_API(JsSetRuntimeMemoryLimit);
    JS_API(JsDisposeRuntime);
    JS_API(JsCreateContext);
    JS_API(JsSetCurrentContext);
    JS_API(JsGetCurrentContext);
    JS_API(JsAddRef);
    JS_API(JsRelease);
    JS_API(JsRunScript);
    JS_API(JsStringToPointer);
    JS_API(JsGetAndClearException);
    JS_API(JsConvertValueToString);
    JS_API(JsDisableRuntimeExecution);
    JS_API(JsEnableRuntimeExecution);
#undef JS_API
    bool init() {
        if (!pJsCreateRuntime || !pJsSetRuntimeMemoryLimit || !pJsDisposeRuntime ||
            !pJsCreateContext || !pJsSetCurrentContext || !pJsGetCurrentContext ||
            !pJsAddRef || !pJsRelease || !pJsRunScript || !pJsStringToPointer ||
            !pJsGetAndClearException || !pJsConvertValueToString ||
            !pJsDisableRuntimeExecution || !pJsEnableRuntimeExecution) return false;
        const auto flags = JsRuntimeAttributes(JsRuntimeAttributeDisableBackgroundWork |
            JsRuntimeAttributeDisableNativeCodeGeneration | JsRuntimeAttributeDisableEval |
            JsRuntimeAttributeAllowScriptInterrupt);
        JsContextRef created = nullptr;
        if (pJsCreateRuntime(flags,nullptr,&runtime) ||
            pJsSetRuntimeMemoryLimit(runtime,32u*1024*1024) ||
            pJsCreateContext(runtime,&created) || pJsAddRef(created,nullptr)) return false;
        context = created;
        return true;
    }
    ~VM() {
        if (context) pJsRelease(context,nullptr);
        if (runtime) pJsDisposeRuntime(runtime);
        if (module) FreeLibrary(module);
    }
    static void CALLBACK interrupt(void* data,BOOLEAN) {
        auto* vm=static_cast<VM*>(data);
        vm->pJsDisableRuntimeExecution(vm->runtime);
    }
    std::string run(const std::wstring& code) {
        JsContextRef previous = nullptr;
        if (pJsGetCurrentContext(&previous) || pJsSetCurrentContext(context)) return {};
        HANDLE timer=nullptr;
        if (!CreateTimerQueueTimer(&timer,nullptr,interrupt,this,serial?250:1500,0,WT_EXECUTEONLYONCE)) {
            pJsSetCurrentContext(previous);
            return {};
        }
        JsValueRef result = nullptr;
        auto status = pJsRunScript(code.c_str(),serial++,L"sourceui/panorama.js",&result);
        const wchar_t* text = nullptr;
        size_t count = 0;
        std::string out;
        if (status) {
            JsValueRef error = nullptr;
            if (!pJsGetAndClearException(&error) && !pJsConvertValueToString(error,&result) &&
                !pJsStringToPointer(result,&text,&count))
                OutputDebugStringW(text);
        } else if (!pJsStringToPointer(result,&text,&count) && count && count<=256*1024) {
            int size = WideCharToMultiByte(CP_UTF8,0,text,int(count),nullptr,0,nullptr,nullptr);
            if (size>0 && size<=256*1024) {
                out.resize(size);
                WideCharToMultiByte(CP_UTF8,0,text,int(count),&out[0],size,nullptr,nullptr);
            }
        }
        DeleteTimerQueueTimer(nullptr,timer,INVALID_HANDLE_VALUE);
        pJsEnableRuntimeExecution(runtime);
        pJsSetCurrentContext(previous);
        return out;
    }
};
SourceMenuScript::~SourceMenuScript() { delete vm; }
bool SourceMenuScript::Start(std::string& markup,const std::string& program,bool pause,unsigned modeCount) {
    if (vm) return false;
    vm = new VM;
    if (!vm->init()) return false;
    std::wstring code = pause ? L"var sourcePause=true;" : L"var sourcePause=false;";
    code += L"var sourceModeCount=" + std::to_wstring(modeCount>64?64:modeCount) + L";\n";
    for (const char* piece:panoramaAPI) while (*piece) code.push_back(*piece++);
    const int length=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,program.data(),int(program.size()),nullptr,0);
    if(length<=0) return false;
    const size_t offset=code.size();
    code.resize(offset+length);
    if(!MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,program.data(),int(program.size()),&code[offset],length)) return false;
    markup = vm->run(code);
    return !markup.empty();
}
std::string SourceMenuScript::Activate(unsigned index) {
    if (!vm || index>=1024) return {};
    return vm->run(L"sourceActivate("+std::to_wstring(index)+L")");
}
// ---> Chest-Software
