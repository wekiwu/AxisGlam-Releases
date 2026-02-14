#define NOMINMAX
#include <windows.h>

#include <dbghelp.h>

#include <cinttypes>
#include <cstdio>
#include <cstdlib>
#include <string>

static std::string dirName(const std::string& path) {
    const auto pos = path.find_last_of("/\\");
    if (pos == std::string::npos) return std::string();
    return path.substr(0, pos);
}

static void appendEnvPath(std::string& base, const char* envName) {
    const char* v = std::getenv(envName);
    if (!v || !*v) return;
    if (!base.empty() && base.back() != ';') base.push_back(';');
    base.append(v);
}

#pragma comment(lib, "dbghelp.lib")

static void printLastError(const char* what) {
    const DWORD err = GetLastError();
    char* msg = nullptr;
    FormatMessageA(FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS, nullptr,
                   err, MAKELANGID(LANG_NEUTRAL, SUBLANG_DEFAULT), reinterpret_cast<LPSTR>(&msg), 0, nullptr);
    if (msg) {
        std::fprintf(stderr, "%s failed: %lu (%s)\n", what, err, msg);
        LocalFree(msg);
    } else {
        std::fprintf(stderr, "%s failed: %lu\n", what, err);
    }
}

static bool parseHex64(const wchar_t* s, uint64_t& out) {
    if (!s || !*s) return false;
    wchar_t* end = nullptr;
    out = std::wcstoull(s, &end, 16);
    return end && end != s;
}

int wmain(int argc, wchar_t** argv) {
    if (argc < 4) {
        std::fprintf(stderr, "Usage: Addr2Sym <module-path> <module-base-hex> <address-hex>\n");
        return 2;
    }

    const wchar_t* modulePathW = argv[1];
    uint64_t moduleBase = 0;
    uint64_t address = 0;
    if (!parseHex64(argv[2], moduleBase) || !parseHex64(argv[3], address)) {
        std::fprintf(stderr, "Invalid hex input. Provide base/address as hex without 0x prefix (or with it).\n");
        return 2;
    }

    char modulePathA[MAX_PATH * 4]{};
    WideCharToMultiByte(CP_UTF8, 0, modulePathW, -1, modulePathA, static_cast<int>(sizeof(modulePathA)), nullptr, nullptr);

    std::string symPath;
    const std::string moduleDir = dirName(modulePathA);
    if (!moduleDir.empty()) symPath = moduleDir;
    appendEnvPath(symPath, "_NT_SYMBOL_PATH");
    appendEnvPath(symPath, "_NT_ALT_SYMBOL_PATH");

    HANDLE hProcess = GetCurrentProcess();
    SymSetOptions(SYMOPT_UNDNAME | SYMOPT_DEFERRED_LOADS | SYMOPT_LOAD_LINES | SYMOPT_FAIL_CRITICAL_ERRORS);
    if (!SymInitialize(hProcess, symPath.empty() ? nullptr : symPath.c_str(), FALSE)) {
        printLastError("SymInitialize");
        return 1;
    }

    DWORD64 moduleSize = 0;
    {
        HANDLE hFile = CreateFileA(modulePathA, GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING,
                                   FILE_ATTRIBUTE_NORMAL, nullptr);
        if (hFile != INVALID_HANDLE_VALUE) {
            LARGE_INTEGER sz{};
            if (GetFileSizeEx(hFile, &sz)) {
                moduleSize = static_cast<DWORD64>(sz.QuadPart);
            }
            CloseHandle(hFile);
        }
    }

    const DWORD64 loadedBase = SymLoadModuleEx(hProcess, nullptr, modulePathA, nullptr, static_cast<DWORD64>(moduleBase),
                                               moduleSize, nullptr, 0);
    if (!loadedBase) {
        printLastError("SymLoadModuleEx");
        SymCleanup(hProcess);
        return 1;
    }

    char symBuffer[sizeof(SYMBOL_INFO) + MAX_SYM_NAME]{};
    auto* sym = reinterpret_cast<SYMBOL_INFO*>(symBuffer);
    sym->SizeOfStruct = sizeof(SYMBOL_INFO);
    sym->MaxNameLen = MAX_SYM_NAME;

    DWORD64 disp = 0;
    const bool haveSym = SymFromAddr(hProcess, static_cast<DWORD64>(address), &disp, sym) == TRUE;

    IMAGEHLP_LINE64 line{};
    line.SizeOfStruct = sizeof(line);
    DWORD disp32 = 0;
    const bool haveLine = SymGetLineFromAddr64(hProcess, static_cast<DWORD64>(address), &disp32, &line) == TRUE;

    std::fprintf(stdout, "Module=%s\n", modulePathA);
    std::fprintf(stdout, "Base=0x%016" PRIX64 "\n", moduleBase);
    std::fprintf(stdout, "LoadedBase=0x%016" PRIX64 "\n", static_cast<uint64_t>(loadedBase));
    std::fprintf(stdout, "Address=0x%016" PRIX64 "\n", address);
    std::fprintf(stdout, "Rva=0x%llX\n", static_cast<unsigned long long>(address - moduleBase));

    if (haveSym) {
        std::fprintf(stdout, "Symbol=%s+0x%llX\n", sym->Name, static_cast<unsigned long long>(disp));
    } else {
        std::fprintf(stdout, "Symbol=<unresolved>\n");
    }

    if (haveLine) {
        std::fprintf(stdout, "File=%s\n", line.FileName);
        std::fprintf(stdout, "Line=%lu\n", line.LineNumber);
    } else {
        std::fprintf(stdout, "File=<unresolved>\n");
    }

    SymCleanup(hProcess);
    return 0;
}
