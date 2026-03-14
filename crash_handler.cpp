// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "crash_handler.h"
#include "pch.h"

// ============================================================================
// Crash Handling & Recovery Infrastructure
// ============================================================================
#ifdef Q_OS_WIN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <dbghelp.h>
#pragma comment(lib, "dbghelp.lib")

static QString getCrashLogPath() {
	return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + "/crash_dumps";
}

static LONG WINAPI laserAppCrashHandler(EXCEPTION_POINTERS *ep) {
	const QString crashDir = getCrashLogPath();
	QDir().mkpath(crashDir);
	const QString timestamp = QDateTime::currentDateTime().toString("yyyyMMdd_HHmmss");
	const QString dumpPath = crashDir + "/crash_" + timestamp + ".dmp";

	HANDLE hFile = CreateFileW(
		reinterpret_cast<const wchar_t *>(dumpPath.utf16()),
		GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);

	if (hFile != INVALID_HANDLE_VALUE) {
		MINIDUMP_EXCEPTION_INFORMATION mei;
		mei.ThreadId = GetCurrentThreadId();
		mei.ExceptionPointers = ep;
		mei.ClientPointers = FALSE;

		MiniDumpWriteDump(
			GetCurrentProcess(), GetCurrentProcessId(), hFile,
			MiniDumpWithDataSegs, &mei, NULL, NULL);
		CloseHandle(hFile);
	}

	// Write a text log with stack trace for quick reference
	const QString logPath = crashDir + "/crash_" + timestamp + ".txt";
	HANDLE hLog = CreateFileW(
		reinterpret_cast<const wchar_t *>(logPath.utf16()),
		GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);

	if (hLog != INVALID_HANDLE_VALUE) {
		auto writeStr = [&](const char *s) {
			DWORD written = 0;
			WriteFile(hLog, s, static_cast<DWORD>(strlen(s)), &written, NULL);
		};
		auto writeHex = [&](const char *label, DWORD64 val) {
			char buf[128];
			sprintf_s(buf, sizeof(buf), "%s0x%016llX\n", label, static_cast<unsigned long long>(val));
			writeStr(buf);
		};
		auto writeHex32 = [&](const char *label, DWORD val) {
			char buf[128];
			sprintf_s(buf, sizeof(buf), "%s0x%08lX\n", label, val);
			writeStr(buf);
		};

		writeStr("AxisGlam Crash Report\n");
		writeStr("======================\n");
		// Use raw Win32 for time to avoid Qt allocations in crash handler
		SYSTEMTIME st;
		GetLocalTime(&st);
		char timeBuf[64];
		sprintf_s(timeBuf, sizeof(timeBuf), "Time: %04d-%02d-%02dT%02d:%02d:%02d\n",
			st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);
		writeStr(timeBuf);

		writeHex32("Exception Code: ", ep->ExceptionRecord->ExceptionCode);
		writeHex("Exception Address: ", reinterpret_cast<DWORD64>(ep->ExceptionRecord->ExceptionAddress));

		// Stack trace
		writeStr("\nStack Trace:\n");
		writeStr("------------\n");

		HANDLE hProcess = GetCurrentProcess();
		SymSetOptions(SYMOPT_UNDNAME | SYMOPT_DEFERRED_LOADS | SYMOPT_LOAD_LINES | SYMOPT_FAIL_CRITICAL_ERRORS);
		if (SymInitialize(hProcess, NULL, TRUE)) {
			CONTEXT ctx = *ep->ContextRecord;
			STACKFRAME64 frame = {};
			frame.AddrPC.Offset = ctx.Rip;
			frame.AddrPC.Mode = AddrModeFlat;
			frame.AddrStack.Offset = ctx.Rsp;
			frame.AddrStack.Mode = AddrModeFlat;
			frame.AddrFrame.Offset = ctx.Rbp;
			frame.AddrFrame.Mode = AddrModeFlat;

			for (int i = 0; i < 64; ++i) {
				if (!StackWalk64(IMAGE_FILE_MACHINE_AMD64, hProcess, GetCurrentThread(),
					&frame, &ctx, NULL, SymFunctionTableAccess64, SymGetModuleBase64, NULL)) {
					break;
				}
				if (frame.AddrPC.Offset == 0) break;

				const DWORD64 addr = frame.AddrPC.Offset;
				char line[512];

				// Module name
				IMAGEHLP_MODULE64 modInfo = {};
				modInfo.SizeOfStruct = sizeof(modInfo);
				bool haveMod = SymGetModuleInfo64(hProcess, addr, &modInfo) == TRUE;

				// Symbol name
				char symBuffer[sizeof(SYMBOL_INFO) + MAX_SYM_NAME] = {};
				SYMBOL_INFO *sym = reinterpret_cast<SYMBOL_INFO *>(symBuffer);
				sym->SizeOfStruct = sizeof(SYMBOL_INFO);
				sym->MaxNameLen = MAX_SYM_NAME;
				DWORD64 disp64 = 0;
				bool haveSym = SymFromAddr(hProcess, addr, &disp64, sym) == TRUE;

				// Source line
				IMAGEHLP_LINE64 srcLine = {};
				srcLine.SizeOfStruct = sizeof(srcLine);
				DWORD disp32 = 0;
				bool haveLine = SymGetLineFromAddr64(hProcess, addr, &disp32, &srcLine) == TRUE;

				if (haveMod && haveSym && haveLine) {
					sprintf_s(line, sizeof(line), "#%02d %s!%s+0x%llX (%s:%lu)\n",
						i, modInfo.ModuleName, sym->Name,
						static_cast<unsigned long long>(disp64),
						srcLine.FileName, srcLine.LineNumber);
				} else if (haveMod && haveSym) {
					sprintf_s(line, sizeof(line), "#%02d %s!%s+0x%llX\n",
						i, modInfo.ModuleName, sym->Name,
						static_cast<unsigned long long>(disp64));
				} else if (haveMod) {
					sprintf_s(line, sizeof(line), "#%02d %s!0x%016llX\n",
						i, modInfo.ModuleName, static_cast<unsigned long long>(addr));
				} else {
					sprintf_s(line, sizeof(line), "#%02d 0x%016llX\n",
						i, static_cast<unsigned long long>(addr));
				}
				writeStr(line);
			}

			SymCleanup(hProcess);
		} else {
			writeStr("(SymInitialize failed, no stack trace available)\n");
		}

		CloseHandle(hLog);
	}

	return EXCEPTION_EXECUTE_HANDLER;
}

void installCrashHandler() {
	SetUnhandledExceptionFilter(laserAppCrashHandler);
}
#else
void installCrashHandler() {
	// Non-Windows: could add signal handlers here
}
#endif
