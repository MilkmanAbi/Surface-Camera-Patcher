// Test: talk to the service.  svctest <commands: s=status h=hide v=show r=repair, digit=wait that many seconds>
#include "../src/core.h"
#include <stdio.h>
int main(int c, char** v) {
    HANDLE p = CreateFileW(SVC_PIPE, GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, SECURITY_SQOS_PRESENT | SECURITY_IDENTIFICATION, nullptr); if (p == INVALID_HANDLE_VALUE) { printf("no service %lu\n", GetLastError()); return 1; } DWORD m = PIPE_READMODE_MESSAGE; SetNamedPipeHandleState(p, &m, nullptr, nullptr);
    for (const char* s = c > 1 ? v[1] : "s"; *s; s++) { if (*s >= '0' && *s <= '9') { Sleep((*s - '0') * 1000); continue; } DWORD q = *s == 'h' ? CMD_HIDE : *s == 'v' ? CMD_SHOW : *s == 'r' ? CMD_REPAIR : *s == 's' ? CMD_STATUS : 99, n; SvcReply r{}; ULONGLONG t = GetTickCount64(); if (!WriteFile(p, &q, 4, &n, nullptr) || !ReadFile(p, &r, sizeof r, &n, nullptr)) { printf("%c lost %lu\n", *s, GetLastError()); return 1; } printf("%c ok %lu plug-in %lu hidden %lu  (%llu ms)\n", *s, r.ok, (DWORD)r.plug, r.hidden, GetTickCount64() - t); fflush(stdout); }
    return 0;
}
