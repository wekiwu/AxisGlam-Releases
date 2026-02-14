#define NOMINMAX
#include <windows.h>

#include <dbghelp.h>

#include <cinttypes>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#pragma comment(lib, "dbghelp.lib")

namespace {

static size_t g_dumpSize = 0;

struct MappedFile {
    HANDLE file = INVALID_HANDLE_VALUE;
    HANDLE mapping = nullptr;
    void* view = nullptr;
    size_t size = 0;

    ~MappedFile() {
        if (view) {
            UnmapViewOfFile(view);
        }
        if (mapping) {
            CloseHandle(mapping);
        }
        if (file != INVALID_HANDLE_VALUE) {
            CloseHandle(file);
        }
    }

    static std::optional<MappedFile> openReadOnly(const wchar_t* path) {
        MappedFile mf;

        mf.file = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (mf.file == INVALID_HANDLE_VALUE) {
            return std::nullopt;
        }

        LARGE_INTEGER fileSize{};
        if (!GetFileSizeEx(mf.file, &fileSize) || fileSize.QuadPart <= 0) {
            return std::nullopt;
        }
        mf.size = static_cast<size_t>(fileSize.QuadPart);

        mf.mapping = CreateFileMappingW(mf.file, nullptr, PAGE_READONLY, 0, 0, nullptr);
        if (!mf.mapping) {
            return std::nullopt;
        }

        mf.view = MapViewOfFile(mf.mapping, FILE_MAP_READ, 0, 0, 0);
        if (!mf.view) {
            return std::nullopt;
        }

        return mf;
    }
};

static std::wstring_view readMinidumpString(void* base, RVA rva) {
    if (rva == 0) {
        return {};
    }

    if (static_cast<size_t>(rva) > g_dumpSize || (static_cast<size_t>(rva) + sizeof(MINIDUMP_STRING)) > g_dumpSize) {
        return {};
    }

    auto* s = reinterpret_cast<MINIDUMP_STRING*>(reinterpret_cast<unsigned char*>(base) + rva);
    // Length is bytes, not wchar count
    const size_t bytes = static_cast<size_t>(s->Length);
    const size_t headerBytes = offsetof(MINIDUMP_STRING, Buffer);
    if ((static_cast<size_t>(rva) + headerBytes + bytes) > g_dumpSize) {
        return {};
    }

    const size_t wcharCount = bytes / sizeof(wchar_t);
    return std::wstring_view{s->Buffer, wcharCount};
}

struct MemRange {
    ULONG64 start = 0;
    ULONG64 size = 0;
    ULONG64 dataRva = 0; // file RVA where bytes begin (for Memory64, this points into the sequential blob)
};

struct DumpMemory {
    void* base = nullptr;
    size_t dumpSize = 0;
    std::vector<MemRange> ranges;

    bool read(ULONG64 address, void* out, size_t bytes, size_t* bytesRead) const {
        if (bytesRead) {
            *bytesRead = 0;
        }
        auto* dst = reinterpret_cast<unsigned char*>(out);
        size_t remaining = bytes;
        ULONG64 cursor = address;

        while (remaining > 0) {
            const MemRange* hit = nullptr;
            for (const auto& r : ranges) {
                if (cursor >= r.start && cursor < (r.start + r.size)) {
                    hit = &r;
                    break;
                }
            }
            if (!hit) {
                return false;
            }

            const ULONG64 offset = cursor - hit->start;
            const ULONG64 available = hit->size - offset;
            const size_t chunk = static_cast<size_t>((std::min<ULONG64>)(available, static_cast<ULONG64>(remaining)));

            const ULONG64 fileOffset = hit->dataRva + offset;
            if (fileOffset > dumpSize || (fileOffset + chunk) > dumpSize) {
                return false;
            }

            const auto* src = reinterpret_cast<const unsigned char*>(base) + fileOffset;
            std::memcpy(dst, src, chunk);

            dst += chunk;
            cursor += chunk;
            remaining -= chunk;

            if (bytesRead) {
                *bytesRead += chunk;
            }
        }

        return true;
    }
};

struct DumpContext {
    DumpMemory memory;
};

static DumpContext* g_ctx = nullptr;

static BOOL CALLBACK ReadMemoryFromDump(HANDLE /*hProcess*/, DWORD64 qwBaseAddress, PVOID lpBuffer, DWORD nSize,
                                       LPDWORD lpNumberOfBytesRead) {
    if (!g_ctx) {
        if (lpNumberOfBytesRead) {
            *lpNumberOfBytesRead = 0;
        }
        return FALSE;
    }

    size_t bytesRead = 0;
    const bool ok = g_ctx->memory.read(static_cast<ULONG64>(qwBaseAddress), lpBuffer, nSize, &bytesRead);
    if (lpNumberOfBytesRead) {
        *lpNumberOfBytesRead = static_cast<DWORD>(bytesRead);
    }
    return ok ? TRUE : FALSE;
}

static std::string narrow(std::wstring_view ws) {
    if (ws.empty()) {
        return {};
    }
    int needed = WideCharToMultiByte(CP_UTF8, 0, ws.data(), static_cast<int>(ws.size()), nullptr, 0, nullptr, nullptr);
    if (needed <= 0) {
        return {};
    }
    std::string out(static_cast<size_t>(needed), '\0');
    WideCharToMultiByte(CP_UTF8, 0, ws.data(), static_cast<int>(ws.size()), out.data(), needed, nullptr, nullptr);
    return out;
}

static DWORD imageFileMachineFromDumpArch(USHORT arch) {
    switch (arch) {
        case PROCESSOR_ARCHITECTURE_AMD64:
            return IMAGE_FILE_MACHINE_AMD64;
        case PROCESSOR_ARCHITECTURE_INTEL:
            return IMAGE_FILE_MACHINE_I386;
        default:
            return 0;
    }
}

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

static bool getStream(void* base, size_t dumpSize, ULONG streamType, void** outPtr, ULONG* outSize) {
    if (outPtr) {
        *outPtr = nullptr;
    }
    if (outSize) {
        *outSize = 0;
    }
    if (!base || dumpSize < 16) {
        return false;
    }

    const auto* bytes = reinterpret_cast<const unsigned char*>(base);

    // MINIDUMP_HEADER layout (little-endian):
    // 0x00 Signature 'MDMP'
    // 0x04 Version
    // 0x08 NumberOfStreams (u32)
    // 0x0C StreamDirectoryRva (u32)
    uint32_t sig = 0;
    std::memcpy(&sig, bytes + 0, sizeof(sig));
    if (sig != 0x504D444Du) { // 'MDMP'
        return false;
    }

    uint32_t numStreams = 0;
    uint32_t dirRva32 = 0;
    std::memcpy(&numStreams, bytes + 8, sizeof(numStreams));
    std::memcpy(&dirRva32, bytes + 12, sizeof(dirRva32));

    const size_t dirRva = static_cast<size_t>(dirRva32);
    const size_t dirCount = static_cast<size_t>(numStreams);
    const size_t entrySize = 12; // MINIDUMP_DIRECTORY is 12 bytes (u32 type, u32 size, u32 rva)
    const size_t dirBytes = dirCount * entrySize;
    if (dirRva > dumpSize || (dirRva + dirBytes) > dumpSize) {
        return false;
    }

    for (size_t i = 0; i < dirCount; ++i) {
        const size_t off = dirRva + i * entrySize;
        uint32_t type = 0;
        uint32_t size32 = 0;
        uint32_t rva32 = 0;
        std::memcpy(&type, bytes + off + 0, sizeof(type));
        std::memcpy(&size32, bytes + off + 4, sizeof(size32));
        std::memcpy(&rva32, bytes + off + 8, sizeof(rva32));

        if (type != streamType) {
            continue;
        }

        const size_t rva = static_cast<size_t>(rva32);
        const size_t size = static_cast<size_t>(size32);
        if (rva > dumpSize || (rva + size) > dumpSize) {
            return false;
        }

        if (outPtr) {
            *outPtr = reinterpret_cast<unsigned char*>(base) + rva;
        }
        if (outSize) {
            *outSize = size32;
        }
        return true;
    }

    return false;
}

static void addMemoryRangesFromDump(void* base, DumpMemory& mem) {
    __try {
    ULONG streamSize = 0;
    void* streamPtr = nullptr;

    std::fprintf(stdout, "Searching for Memory64ListStream...\n");
    std::fflush(stdout);

    std::fprintf(stdout, "Memory64ListStream enum value=%lu\n", static_cast<unsigned long>(Memory64ListStream));
    std::fflush(stdout);

    // Prefer Memory64ListStream (large dumps)
    if (getStream(base, mem.dumpSize, Memory64ListStream, &streamPtr, &streamSize) && streamPtr) {
        std::fprintf(stdout, "Memory64ListStream located: rva=%zu size=%lu\n",
                     static_cast<size_t>(reinterpret_cast<unsigned char*>(streamPtr) - reinterpret_cast<unsigned char*>(base)),
                     streamSize);
        std::fflush(stdout);
        if (streamSize < offsetof(MINIDUMP_MEMORY64_LIST, MemoryRanges)) {
            return;
        }
        auto* list = reinterpret_cast<MINIDUMP_MEMORY64_LIST*>(streamPtr);
        if (list->BaseRva > mem.dumpSize) {
            return;
        }

        const size_t maxCount =
            (static_cast<size_t>(streamSize) - offsetof(MINIDUMP_MEMORY64_LIST, MemoryRanges)) / sizeof(MINIDUMP_MEMORY_DESCRIPTOR64);
        const ULONG64 count = (std::min<ULONG64>)(list->NumberOfMemoryRanges, static_cast<ULONG64>(maxCount));

        std::fprintf(stdout, "Memory64ListStream: streamSize=%lu count=%llu baseRva=%llu\n", streamSize,
                     static_cast<unsigned long long>(count), static_cast<unsigned long long>(list->BaseRva));
        std::fflush(stdout);

        ULONG64 rva = list->BaseRva;
        mem.base = base;
        mem.ranges.reserve(static_cast<size_t>(count));
        for (ULONG64 i = 0; i < count; ++i) {
            const auto& d = list->MemoryRanges[i];
            MemRange r;
            r.start = d.StartOfMemoryRange;
            r.size = d.DataSize;
            r.dataRva = rva;
            if (r.dataRva <= mem.dumpSize && (r.dataRva + r.size) <= mem.dumpSize) {
                mem.ranges.push_back(r);
            }
            rva += d.DataSize;
        }
        return;
    }

    // Fallback: MemoryListStream
    if (getStream(base, mem.dumpSize, MemoryListStream, &streamPtr, &streamSize) && streamPtr) {
        if (streamSize < offsetof(MINIDUMP_MEMORY_LIST, MemoryRanges)) {
            return;
        }
        auto* list = reinterpret_cast<MINIDUMP_MEMORY_LIST*>(streamPtr);
        mem.base = base;
        const size_t maxCount =
            (static_cast<size_t>(streamSize) - offsetof(MINIDUMP_MEMORY_LIST, MemoryRanges)) / sizeof(MINIDUMP_MEMORY_DESCRIPTOR);
        const ULONG32 count = (std::min<ULONG32>)(list->NumberOfMemoryRanges, static_cast<ULONG32>(maxCount));

        mem.ranges.reserve(static_cast<size_t>(count));
        for (ULONG32 i = 0; i < count; ++i) {
            const auto& d = list->MemoryRanges[i];
            MemRange r;
            r.start = d.StartOfMemoryRange;
            r.size = d.Memory.DataSize;
            r.dataRva = d.Memory.Rva;
            if (r.dataRva <= mem.dumpSize && (r.dataRva + r.size) <= mem.dumpSize) {
                mem.ranges.push_back(r);
            }
        }
        return;
    }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        std::fprintf(stderr, "Crash while parsing dump memory streams (continuing without stack memory).\n");
        return;
    }
}

static bool loadModulesIntoSymbols(void* base, HANDLE hProcess) {
    ULONG streamSize = 0;
    void* streamPtr = nullptr;
    if (!getStream(base, g_dumpSize, ModuleListStream, &streamPtr, &streamSize) || !streamPtr) {
        return false;
    }

    if (streamSize < offsetof(MINIDUMP_MODULE_LIST, Modules)) {
        return false;
    }

    auto* modules = reinterpret_cast<MINIDUMP_MODULE_LIST*>(streamPtr);
    const size_t maxCount =
        (static_cast<size_t>(streamSize) - offsetof(MINIDUMP_MODULE_LIST, Modules)) / sizeof(MINIDUMP_MODULE);
    const ULONG32 count = (std::min<ULONG32>)(modules->NumberOfModules, static_cast<ULONG32>(maxCount));
    for (ULONG32 i = 0; i < count; ++i) {
        const auto& m = modules->Modules[i];
        const auto nameW = readMinidumpString(base, m.ModuleNameRva);
        const std::string imageNameUtf8 = narrow(nameW);

        // DbgHelp prefers local paths. Often the dump contains the original full path.
        // If it's empty, we still load by base/size so SymGetModuleBase64 works.
        const char* imageName = imageNameUtf8.empty() ? nullptr : imageNameUtf8.c_str();

        SymLoadModuleEx(hProcess, nullptr, imageName, nullptr, static_cast<DWORD64>(m.BaseOfImage),
                        static_cast<DWORD>(m.SizeOfImage), nullptr, 0);
    }

    return true;
}

static void dumpExceptionAndStack(void* base) {
    __try {
    ULONG streamSize = 0;
    void* streamPtr = nullptr;

    MINIDUMP_SYSTEM_INFO* sysInfo = nullptr;
    if (getStream(base, g_dumpSize, SystemInfoStream, &streamPtr, &streamSize) && streamPtr) {
        sysInfo = reinterpret_cast<MINIDUMP_SYSTEM_INFO*>(streamPtr);
    }

    MINIDUMP_EXCEPTION_STREAM* exc = nullptr;
    streamPtr = nullptr;
    streamSize = 0;
    if (getStream(base, g_dumpSize, ExceptionStream, &streamPtr, &streamSize) && streamPtr) {
        exc = reinterpret_cast<MINIDUMP_EXCEPTION_STREAM*>(streamPtr);
    }

    if (!exc) {
        std::fprintf(stderr, "No ExceptionStream in dump.\n");
        return;
    }

    const auto& ex = exc->ExceptionRecord;
    std::fprintf(stdout, "ExceptionCode=0x%08lX\n", ex.ExceptionCode);
    std::fprintf(stdout, "ExceptionFlags=0x%08lX\n", ex.ExceptionFlags);
    const auto excAddr = static_cast<uint64_t>(ex.ExceptionAddress);
    std::fprintf(stdout, "ExceptionAddress=0x%016" PRIX64 "\n", excAddr);
    std::fprintf(stdout, "ThreadId=%lu\n", exc->ThreadId);
    std::fflush(stdout);

    if (std::getenv("DUMPANALYZE_NO_STACK")) {
        return;
    }

    CONTEXT ctx{};
    ctx.ContextFlags = CONTEXT_ALL;
    if (exc->ThreadContext.DataSize == 0 || exc->ThreadContext.Rva == 0) {
        std::fprintf(stderr, "No thread context in dump.\n");
        return;
    }

    const size_t ctxRva = static_cast<size_t>(exc->ThreadContext.Rva);
    const size_t ctxSize = static_cast<size_t>(exc->ThreadContext.DataSize);
    const size_t copySize = (std::min<size_t>)(sizeof(CONTEXT), ctxSize);
    if (ctxRva > g_dumpSize || (ctxRva + copySize) > g_dumpSize) {
        std::fprintf(stderr, "Thread context out of bounds.\n");
        return;
    }
    std::memcpy(&ctx, reinterpret_cast<unsigned char*>(base) + exc->ThreadContext.Rva,
                (std::min<size_t>)(sizeof(CONTEXT), exc->ThreadContext.DataSize));

    const DWORD machine = sysInfo ? imageFileMachineFromDumpArch(sysInfo->ProcessorArchitecture) : 0;
    if (machine != IMAGE_FILE_MACHINE_AMD64) {
        std::fprintf(stderr, "This tool currently supports x64 dumps only.\n");
        return;
    }

    HANDLE hProcess = GetCurrentProcess();

    // Symbols: keep it simple and rely on local PDBs when available.
    SymSetOptions(SYMOPT_UNDNAME | SYMOPT_DEFERRED_LOADS | SYMOPT_LOAD_LINES | SYMOPT_FAIL_CRITICAL_ERRORS);
    if (!SymInitialize(hProcess, nullptr, FALSE)) {
        printLastError("SymInitialize");
    }

    loadModulesIntoSymbols(base, hProcess);

    STACKFRAME64 frame{};
    frame.AddrPC.Offset = ctx.Rip;
    frame.AddrPC.Mode = AddrModeFlat;
    frame.AddrStack.Offset = ctx.Rsp;
    frame.AddrStack.Mode = AddrModeFlat;
    frame.AddrFrame.Offset = ctx.Rbp;
    frame.AddrFrame.Mode = AddrModeFlat;

    std::fprintf(stdout, "\nStackTrace:\n");

    for (int frameIndex = 0; frameIndex < 128; ++frameIndex) {
        const BOOL ok = StackWalk64(machine, hProcess, GetCurrentThread(), &frame, &ctx, ReadMemoryFromDump,
                                    SymFunctionTableAccess64, SymGetModuleBase64, nullptr);
        if (!ok || frame.AddrPC.Offset == 0) {
            break;
        }

        const DWORD64 addr = frame.AddrPC.Offset;

        IMAGEHLP_MODULE64 modInfo{};
        modInfo.SizeOfStruct = sizeof(modInfo);
        const bool haveMod = SymGetModuleInfo64(hProcess, addr, &modInfo) == TRUE;

        char symBuffer[sizeof(SYMBOL_INFO) + MAX_SYM_NAME]{};
        auto* sym = reinterpret_cast<SYMBOL_INFO*>(symBuffer);
        sym->SizeOfStruct = sizeof(SYMBOL_INFO);
        sym->MaxNameLen = MAX_SYM_NAME;

        DWORD64 disp = 0;
        const bool haveSym = SymFromAddr(hProcess, addr, &disp, sym) == TRUE;

        IMAGEHLP_LINE64 line{};
        line.SizeOfStruct = sizeof(line);
        DWORD disp32 = 0;
        const bool haveLine = SymGetLineFromAddr64(hProcess, addr, &disp32, &line) == TRUE;

        if (haveMod) {
            std::fprintf(stdout, "#%02d %s!0x%016" PRIX64, frameIndex, modInfo.ModuleName, static_cast<uint64_t>(addr));
        } else {
            std::fprintf(stdout, "#%02d 0x%016" PRIX64, frameIndex, static_cast<uint64_t>(addr));
        }

        if (haveSym) {
            std::fprintf(stdout, " %s+0x%llX", sym->Name, static_cast<unsigned long long>(disp));
        }

        if (haveLine) {
            std::fprintf(stdout, " (%s:%lu)", line.FileName, line.LineNumber);
        }

        std::fprintf(stdout, "\n");
    }

    SymCleanup(hProcess);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        std::fprintf(stderr, "Crash while reading exception/stack streams from dump.\n");
        return;
    }
}

} // namespace

int wmain(int argc, wchar_t** argv) {
    if (argc < 2) {
        std::fprintf(stderr, "Usage: DumpAnalyze <path-to-dmp>\n");
        return 2;
    }

    const wchar_t* dumpPath = argv[1];
    auto mapped = MappedFile::openReadOnly(dumpPath);
    if (!mapped) {
        printLastError("Open dump");
        return 1;
    }

    std::fprintf(stdout, "Mapped dump: %zu bytes\n", mapped->size);
    std::fflush(stdout);

    DumpContext ctx;
    ctx.memory.base = mapped->view;
    ctx.memory.dumpSize = mapped->size;
    g_dumpSize = mapped->size;

    std::fprintf(stdout, "Building memory map...\n");
    std::fflush(stdout);
    addMemoryRangesFromDump(mapped->view, ctx.memory);

    std::fprintf(stdout, "Memory ranges: %zu\n", ctx.memory.ranges.size());
    std::fflush(stdout);

    g_ctx = &ctx;
    std::fprintf(stdout, "Reading exception stream...\n");
    std::fflush(stdout);
    dumpExceptionAndStack(mapped->view);
    g_ctx = nullptr;

    return 0;
}
