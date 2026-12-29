// The few calls of Windows the process pages share: what NtQuerySystemInformation tells of every process at once
#pragma once
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <winternl.h>

#include <QByteArray>
#include <QHash>
#include <QImage>
#include <QList>
#include <QString>

namespace monitor::windows {

struct Thread { LARGE_INTEGER kernel, user, made; ULONG waited; void *start; HANDLE process, id; LONG priority, base; ULONG switches, state, why; };          // SYSTEM_THREAD_INFORMATION
struct Entry {          // SYSTEM_PROCESS_INFORMATION, whole; its threads follow
    ULONG next, threads;
    LARGE_INTEGER own;          // of the memory it has, what is shared with nobody
    ULONG hardFaults, mostThreads;
    ULONGLONG cycles;
    LARGE_INTEGER made, user, kernel;
    UNICODE_STRING name;
    LONG priority;
    HANDLE pid, parent;
    ULONG handles, session;
    ULONG_PTR key;
    SIZE_T peakVirtual, virtual_;
    ULONG faults;
    SIZE_T peakWorking, working, peakPaged, paged, peakNonPaged, nonPaged, pagefile, peakPagefile, promised;
    LARGE_INTEGER reads, writes, others, readBytes, writeBytes, otherBytes;
};
static_assert(sizeof(Thread) == 80 && sizeof(Entry) == 256);          // of 64 bits

template <class F> F nt(const char *name) { return reinterpret_cast<F>(reinterpret_cast<void *>(GetProcAddress(GetModuleHandleW(L"ntdll.dll"), name))); }
using QuerySystem = NTSTATUS(NTAPI *)(int, void *, ULONG, ULONG *);
using QueryProcess = NTSTATUS(NTAPI *)(HANDLE, int, void *, ULONG, ULONG *);

inline quint64 number(const FILETIME &f) { return quint64(f.dwHighDateTime) << 32 | f.dwLowDateTime; }
inline const wchar_t *wide(const QString &s) { return reinterpret_cast<const wchar_t *>(s.utf16()); }

QByteArray everyone();          // the whole list, as Windows gives it
template <class F> void each(const QByteArray &all, F f) {
    for (qsizetype at = 0; at + qsizetype(sizeof(Entry)) <= all.size();) { const auto *e = reinterpret_cast<const Entry *>(all.constData() + at); f(*e, reinterpret_cast<const Thread *>(e + 1)); if (!e->next) break; at += e->next; }
}
QString pathOf(int pid);          // of any process, even of the system's
QString commandOf(HANDLE process);
struct Said { QString about, maker, version; };
Said said(const QString &exe);          // what the program's file says of itself, kept
QImage picture(const QString &exe, int size);          // its icon
QHash<int, QStringList> services();          // the names each process of them runs
QList<HWND> windowsOf(const QList<int> &pids = {});          // the ones a person sees; of all when none is given

}  // namespace monitor::windows
