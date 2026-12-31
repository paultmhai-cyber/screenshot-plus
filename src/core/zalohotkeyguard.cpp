// SPDX-License-Identifier: GPL-3.0-or-later
// Screenshot+ addition: see zalohotkeyguard.h for the policy.

#include "zalohotkeyguard.h"

#include <QKeySequence>

bool shortcutConflictsWithZalo(const QString& shortcut)
{
    const QKeySequence seq(shortcut);
    return seq == QKeySequence(QStringLiteral("Ctrl+Alt+S")) ||
           seq == QKeySequence(QStringLiteral("Ctrl+Alt+A"));
}

#if defined(Q_OS_WIN)

#include <qt_windows.h>
#include <tlhelp32.h>

namespace {

struct ZaloWindowInfo
{
    bool processRunning = false;
    bool hasVisibleWindow = false;
    bool hasLoginWindow = false;
    bool hasMainWindow = false;
};

bool isZaloProcess(DWORD pid)
{
    HANDLE process =
      OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!process) {
        return false;
    }
    wchar_t path[MAX_PATH];
    DWORD size = MAX_PATH;
    bool result = false;
    if (QueryFullProcessImageNameW(process, 0, path, &size)) {
        const QString image = QString::fromWCharArray(path, size);
        const QString base = image.section(QLatin1Char('\\'), -1);
        result = base.compare(QStringLiteral("Zalo.exe"),
                              Qt::CaseInsensitive) == 0;
    }
    CloseHandle(process);
    return result;
}

BOOL CALLBACK enumZaloWindows(HWND hwnd, LPARAM lParam)
{
    auto* info = reinterpret_cast<ZaloWindowInfo*>(lParam);
    DWORD pid = 0;
    GetWindowThreadProcessId(hwnd, &pid);
    if (pid == 0 || !isZaloProcess(pid)) {
        return TRUE;
    }
    info->processRunning = true;
    if (!IsWindowVisible(hwnd)) {
        return TRUE;
    }
    wchar_t titleBuffer[512];
    const int titleLength = GetWindowTextW(hwnd, titleBuffer, 512);
    const QString title = QString::fromWCharArray(titleBuffer, titleLength);
    if (title.isEmpty()) {
        return TRUE;
    }
    info->hasVisibleWindow = true;

    const QString lower = title.toLower();
    if (lower.contains(QStringLiteral("đăng nhập")) ||
        lower.contains(QStringLiteral("login")) ||
        lower.contains(QStringLiteral("quét mã")) ||
        lower.contains(QStringLiteral("qr"))) {
        info->hasLoginWindow = true;
        return TRUE;
    }

    RECT rect{};
    if (GetWindowRect(hwnd, &rect)) {
        const int width = rect.right - rect.left;
        const int height = rect.bottom - rect.top;
        // The logged-in main window is a large chat window; the login
        // window is comparatively small/portrait. This is a heuristic and
        // must be verified against real Zalo builds.
        if (title.contains(QStringLiteral("Zalo"), Qt::CaseInsensitive) &&
            width >= 900 && height >= 600) {
            info->hasMainWindow = true;
        }
    }
    return TRUE;
}

bool zaloProcessRunning()
{
    HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snapshot == INVALID_HANDLE_VALUE) {
        return false;
    }
    PROCESSENTRY32W entry{};
    entry.dwSize = sizeof(entry);
    bool found = false;
    if (Process32FirstW(snapshot, &entry)) {
        do {
            const QString base = QString::fromWCharArray(entry.szExeFile);
            if (base.compare(QStringLiteral("Zalo.exe"),
                             Qt::CaseInsensitive) == 0) {
                found = true;
                break;
            }
        } while (Process32NextW(snapshot, &entry));
    }
    CloseHandle(snapshot);
    return found;
}

} // namespace

ZaloState detectZaloState()
{
    ZaloWindowInfo info;
    EnumWindows(enumZaloWindows, reinterpret_cast<LPARAM>(&info));
    if (!info.processRunning) {
        info.processRunning = zaloProcessRunning();
    }
    if (!info.processRunning) {
        return ZaloState::NotRunning;
    }
    if (info.hasMainWindow) {
        return ZaloState::RunningLikelyLoggedIn;
    }
    if (info.hasLoginWindow && !info.hasVisibleWindow) {
        return ZaloState::RunningNotLoggedIn;
    }
    if (info.hasLoginWindow) {
        // A visible login-titled window and no main window: not logged in.
        return ZaloState::RunningNotLoggedIn;
    }
    // Running but hidden in tray or an unrecognised window: cannot prove
    // logged-out, so the caller yields the hotkey (safe fallback).
    return ZaloState::RunningUnknown;
}

#else

ZaloState detectZaloState()
{
    return ZaloState::NotRunning;
}

#endif
