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
	
	// Also write a text log for quick reference
	const QString logPath = crashDir + "/crash_" + timestamp + ".txt";
	QFile log(logPath);
	if (log.open(QIODevice::WriteOnly | QIODevice::Text)) {
		QTextStream ts(&log);
		ts << "AxisGlam Crash Report\n";
		ts << "======================\n";
		ts << "Time: " << QDateTime::currentDateTime().toString(Qt::ISODate) << "\n";
		ts << "Exception Code: 0x" << QString::number(ep->ExceptionRecord->ExceptionCode, 16) << "\n";
		ts << "Exception Address: 0x" << QString::number(reinterpret_cast<quintptr>(ep->ExceptionRecord->ExceptionAddress), 16) << "\n";
		log.close();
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