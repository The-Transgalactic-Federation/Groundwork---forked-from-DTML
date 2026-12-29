// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// quiet::Crashes(), first thing in main(): a test program that fails never opens a window. Failed assertions, bad arguments
// to the C runtime, abort() and crashes print one line and end the program with an error code instead.
#pragma once
#include <windows.h>
#include <crtdbg.h>
#include <csignal>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cwchar>
#include <initializer_list>

namespace quiet {
[[noreturn]] inline void Die(unsigned code) {
    std::fflush(stderr);
    TerminateProcess(GetCurrentProcess(), code);
    for (;;) {}
}
inline void InvalidParameter(const wchar_t*, const wchar_t* function, const wchar_t*, unsigned, uintptr_t) {
    std::fwprintf(stderr, L"\nINVALID PARAMETER in %ls\n", function ? function : L"?");
    Die(135);
}
inline void Aborted(int) {
    std::fprintf(stderr, "\nabort() called\n");
    Die(3);
}
inline LONG WINAPI Unhandled(EXCEPTION_POINTERS* e) {
    const unsigned long code = e && e->ExceptionRecord ? e->ExceptionRecord->ExceptionCode : 0;
    std::fprintf(stderr, "\nCRASH: exception 0x%08lX\n", code);
    Die(code ? code : 139U);
}
inline void Crashes() {
    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX | SEM_NOOPENFILEERRORBOX);
    _set_error_mode(_OUT_TO_STDERR);
    _set_abort_behavior(0, _WRITE_ABORT_MSG | _CALL_REPORTFAULT);
    for ([[maybe_unused]] const int type : { _CRT_WARN, _CRT_ERROR, _CRT_ASSERT }) {
        _CrtSetReportMode(type, _CRTDBG_MODE_FILE);
        _CrtSetReportFile(type, _CRTDBG_FILE_STDERR);
    }
    _set_invalid_parameter_handler(InvalidParameter);
    std::signal(SIGABRT, Aborted);
    SetUnhandledExceptionFilter(Unhandled);
}
} // namespace quiet
