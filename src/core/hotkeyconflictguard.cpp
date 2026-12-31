// SPDX-License-Identifier: GPL-3.0-or-later
// Screenshot+ addition: see hotkeyconflictguard.h for the policy.

#include "hotkeyconflictguard.h"
#include "utils/shortcuttext.h"

#include <QKeySequence>
#include <QRegularExpression>
#include <QStringList>

namespace {

// The other screen-capture app is recognised by process image name so
// Screenshot+ can yield the hotkey proactively when that app logs in
// after Screenshot+ already holds the key (registration failure alone
// cannot detect that case, and holding the key would block the other
// app). The name is assembled from character codes so no plain-text
// product name sits in the source.
QString otherCaptureAppName()
{
    static const char codes[] = { 90, 97, 108, 111, 0 };
    return QString::fromLatin1(codes);
}

// Tight login-title match: a title segment (split on -, |, :, ...) must
// BE a login phrase, or start/end with one as a short login caption
// ("Đăng nhập <app>", "<app> Login", "Quét mã QR để đăng nhập"). A chat
// title merely mentioning login mid-sentence does not match.
bool isLoginTitle(const QString& title)
{
    static const QStringList phrases = {
        QStringLiteral("đăng nhập"), QStringLiteral("login"),
        QStringLiteral("log in"),    QStringLiteral("sign in"),
        QStringLiteral("quét mã"),   QStringLiteral("mã qr"),
        QStringLiteral("qr"),
    };
    const QString app = otherCaptureAppName().toLower();
    // "Log-in"/"Sign-in" are the same captions as "log in"/"sign in";
    // the hyphen would otherwise split them into meaningless segments
    // and the login window would read as unknown (yield for nothing).
    QString lowered = title.toLower();
    // Word boundaries only: a plain substring replace turned
    // "Blog-in"/"Catalog-in" into "...log in" and "Design-in" into
    // "...sign in", and a segment ending in that phrase then read
    // as a login caption.
    lowered.replace(
      QRegularExpression(QStringLiteral("(?<![\\p{L}\\p{N}])log-in(?![\\p{L}\\p{N}])")),
      QStringLiteral("log in"));
    lowered.replace(
      QRegularExpression(QStringLiteral("(?<![\\p{L}\\p{N}])sign-in(?![\\p{L}\\p{N}])")),
      QStringLiteral("sign in"));
    const QStringList segments = lowered.split(
      QRegularExpression(QStringLiteral("[-–—|:·/]")), Qt::SkipEmptyParts);
    for (const QString& rawSegment : segments) {
        QString segment = rawSegment.simplified();
        // A bracketed caption "(Đăng nhập)" is the same tight caption.
        if (segment.size() > 2 &&
            ((segment.startsWith(QLatin1Char('(')) &&
              segment.endsWith(QLatin1Char(')'))) ||
             (segment.startsWith(QLatin1Char('[')) &&
              segment.endsWith(QLatin1Char(']'))))) {
            segment = segment.mid(1, segment.size() - 2).simplified();
        }
        // Login captions are short; a long segment is a chat/window title
        // that happens to mention logging in.
        if (segment.isEmpty() || segment.size() > 40) {
            continue;
        }
        if (segment.contains(QStringLiteral("quét mã qr")) ||
            segment.contains(QStringLiteral("đăng nhập bằng mã qr"))) {
            return true;
        }
        for (const QString& phrase : phrases) {
            if (segment == phrase || segment == app + QLatin1Char(' ') + phrase ||
                segment.startsWith(phrase + QLatin1Char(' ')) ||
                segment.endsWith(QLatin1Char(' ') + phrase)) {
                return true;
            }
        }
    }
    return false;
}

} // namespace

OtherAppWindowKind classifyOtherAppWindow(const QString& title,
                                          int width,
                                          int height)
{
    // Size first: the logged-in main window is a large chat window, the
    // login window is comparatively small. A large window counts as
    // logged in whatever its title says -- checking the title first let
    // a main window whose chat title contained "login"/"đăng nhập" read
    // as the login screen, so Screenshot+ retook the hotkey and blocked
    // the other app. This is a heuristic and must be verified against
    // real builds of the other app.
    if (width >= 900 && height >= 600) {
        return OtherAppWindowKind::Main;
    }
    // A real login window is a few hundred px tall. A minimized main
    // window reports a tiny rect (and may carry a chat title that
    // matches a login phrase): never classify that as Login, or
    // Screenshot+ retakes the hotkey from a logged-in app.
    if (width >= 280 && width <= 720 && height >= 320 && height <= 860 &&
        isLoginTitle(title)) {
        return OtherAppWindowKind::Login;
    }
    return OtherAppWindowKind::Other;
}

OtherCaptureAppState otherCaptureAppStateForSnapshot(
  std::optional<int> matchingProcessCount)
{
    if (!matchingProcessCount.has_value()) {
        return OtherCaptureAppState::RunningUnknown;
    }
    if (matchingProcessCount.value() <= 0) {
        return OtherCaptureAppState::NotRunning;
    }
    // Running: window classification refines this further.
    return OtherCaptureAppState::RunningUnknown;
}

bool shortcutConflictsWithOtherCaptureApp(const QString& shortcut)
{
    const QKeySequence seq(normalizeShortcutText(shortcut));
    return seq == QKeySequence(QStringLiteral("Ctrl+Alt+S")) ||
           seq == QKeySequence(QStringLiteral("Ctrl+Alt+A"));
}

GlobalShortcutError validateGlobalShortcut(const QString& shortcut)
{
    const QString normalized = normalizeShortcutText(shortcut);
    if (normalized.isEmpty()) {
        return GlobalShortcutError::None; // disabled hotkey
    }
    const QKeySequence seq(normalized);
    if (seq.isEmpty()) {
        return GlobalShortcutError::InvalidKey;
    }
    if (seq.count() > 1) {
        return GlobalShortcutError::MultipleChords;
    }
    const int combined = seq[0].toCombined();
    const auto key =
      static_cast<Qt::Key>(combined & ~Qt::KeyboardModifierMask);
    const auto modifiers =
      static_cast<Qt::KeyboardModifiers>(combined & Qt::KeyboardModifierMask);
    switch (key) {
        case Qt::Key_unknown:
        case Qt::Key_Control:
        case Qt::Key_Shift:
        case Qt::Key_Alt:
        case Qt::Key_AltGr:
        case Qt::Key_Meta:
        case Qt::Key_Super_L:
        case Qt::Key_Super_R:
        case Qt::Key_Hyper_L:
        case Qt::Key_Hyper_R:
            return GlobalShortcutError::InvalidKey;
        default:
            break;
    }
    const bool functionKey = key >= Qt::Key_F1 && key <= Qt::Key_F12;
    const bool hasRealModifier =
      modifiers.testFlag(Qt::ControlModifier) ||
      modifiers.testFlag(Qt::AltModifier) ||
      modifiers.testFlag(Qt::MetaModifier);
    if (!functionKey && !hasRealModifier) {
        return GlobalShortcutError::NeedsModifier;
    }
    return GlobalShortcutError::None;
}

#if defined(Q_OS_WIN)

#include <qt_windows.h>
#include <tlhelp32.h>

#include <QSet>
#include <optional>
#include <utility>
#include <vector>

namespace {

QString otherCaptureAppImageName()
{
    return otherCaptureAppName() + QStringLiteral(".exe");
}

// PIDs of the other capture app are found with one Toolhelp snapshot (image-name compare
// only, no OpenProcess per window as before). The result is cached and
// revalidated cheaply by PID + process creation time, so a steady-state
// poll opens only the few known processes of the other app instead of enumerating
// every process. The cache is force-refreshed periodically so newly
// spawned helper/main processes of the other app are picked up; until then an
// unrecognised state falls back to "unknown" (yield), never to blocking.
// detectOtherCaptureAppState() is only called from the GUI thread (poll timer /
// config change), so the cache needs no locking.
struct CachedOtherAppProcess
{
    DWORD pid;
    FILETIME creationTime;
    // False when OpenProcess was denied at refresh time. The PID is
    // still cached: every poll re-checks the snapshot PID set (image
    // names included), so an unchanged set needs no OpenProcess and
    // no full refresh. Without this, a denied process made the cache
    // permanently incomplete and every poll rescanned from scratch.
    bool creationTimeValid;
};

std::vector<CachedOtherAppProcess> g_cachedOtherAppProcesses;
int g_pollsSinceCacheRefresh = 0;
constexpr int kCacheRefreshPolls = 15; // ~30s at the 2s poll interval

bool otherAppProcessCreationTime(DWORD pid,
                                 FILETIME& creationTime,
                                 bool verifyImageName,
                                 bool* openDenied = nullptr)
{
    if (openDenied) {
        *openDenied = false;
    }
    HANDLE process =
      OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!process) {
        if (openDenied) {
            *openDenied = GetLastError() == ERROR_ACCESS_DENIED;
        }
        return false;
    }
    bool ok = true;
    if (verifyImageName) {
        wchar_t path[MAX_PATH];
        DWORD size = MAX_PATH;
        ok = QueryFullProcessImageNameW(process, 0, path, &size) != FALSE;
        if (ok) {
            const QString image = QString::fromWCharArray(path, size);
            const QString base = image.section(QLatin1Char('\\'), -1);
            ok = base.compare(otherCaptureAppImageName(),
                              Qt::CaseInsensitive) == 0;
        }
    }
    if (ok) {
        FILETIME exitTime{};
        FILETIME kernelTime{};
        FILETIME userTime{};
        ok = GetProcessTimes(
               process, &creationTime, &exitTime, &kernelTime, &userTime) !=
             FALSE;
    }
    CloseHandle(process);
    return ok;
}

std::optional<QSet<DWORD>> refreshOtherAppPids()
{
    QSet<DWORD> pids;
    std::vector<CachedOtherAppProcess> newCache;
    HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snapshot == INVALID_HANDLE_VALUE) {
        // Snapshot failed: unknown, not "not running". Keep the
        // old cache; the caller yields the hotkey this poll.
        return std::nullopt;
    }
    PROCESSENTRY32W entry{};
    entry.dwSize = sizeof(entry);
    if (!Process32FirstW(snapshot, &entry)) {
        CloseHandle(snapshot);
        return std::nullopt;
    }
    {
        do {
            const QString base = QString::fromWCharArray(entry.szExeFile);
            if (base.compare(otherCaptureAppImageName(),
                             Qt::CaseInsensitive) != 0) {
                continue;
            }
            // The snapshot name already identifies the other app; keep the PID
            // even if OpenProcess is denied, so detection falls back to
            // "unknown" (yield) instead of wrongly reporting not running.
            pids.insert(entry.th32ProcessID);
            FILETIME creationTime{};
            // Verify the image name once here; later polls only compare
            // PID + creation time (guards against PID reuse). A denied
            // OpenProcess still caches the PID (creationTimeValid =
            // false) so the next poll does not rescan everything.
            // Other failures (exited/reused PID, name mismatch) are
            // not cached: the next poll refreshes and re-checks.
            bool openDenied = false;
            const bool creationTimeValid = otherAppProcessCreationTime(
              entry.th32ProcessID, creationTime, true, &openDenied);
            if (creationTimeValid || openDenied) {
                newCache.push_back(
                  { entry.th32ProcessID, creationTime, creationTimeValid });
            }
        } while (Process32NextW(snapshot, &entry));
    }
    const DWORD iterError = GetLastError();
    CloseHandle(snapshot);
    if (iterError != ERROR_NO_MORE_FILES) {
        // Truncated snapshot: unknown, never "not running".
        return std::nullopt;
    }
    // Only a successful snapshot replaces the cache.
    g_cachedOtherAppProcesses = std::move(newCache);
    g_pollsSinceCacheRefresh = 0;
    return pids;
}

std::optional<QSet<DWORD>> snapshotOtherAppPids()
{
    QSet<DWORD> pids;
    HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snapshot == INVALID_HANDLE_VALUE) {
        return std::nullopt;
    }
    PROCESSENTRY32W entry{};
    entry.dwSize = sizeof(entry);
    if (!Process32FirstW(snapshot, &entry)) {
        CloseHandle(snapshot);
        return std::nullopt;
    }
    {
        do {
            const QString base = QString::fromWCharArray(entry.szExeFile);
            if (base.compare(otherCaptureAppImageName(),
                             Qt::CaseInsensitive) == 0) {
                pids.insert(entry.th32ProcessID);
            }
        } while (Process32NextW(snapshot, &entry));
    }
    const DWORD iterError = GetLastError();
    CloseHandle(snapshot);
    if (iterError != ERROR_NO_MORE_FILES) {
        return std::nullopt;
    }
    return pids;
}

std::optional<QSet<DWORD>> otherAppPids()
{
    if (!g_cachedOtherAppProcesses.empty() &&
        ++g_pollsSinceCacheRefresh < kCacheRefreshPolls) {
        // A newly spawned process of the other app (helper/main
        // restart) must be picked up now, not at the periodic
        // refresh: its windows would otherwise be ignored and the
        // state misread for up to ~30s.
        const auto current = snapshotOtherAppPids();
        if (!current.has_value()) {
            return std::nullopt;
        }
        QSet<DWORD> cached;
        for (const CachedOtherAppProcess& process :
             g_cachedOtherAppProcesses) {
            cached.insert(process.pid);
        }
        if (current.value() != cached) {
            return refreshOtherAppPids();
        }
        QSet<DWORD> alive;
        for (const CachedOtherAppProcess& cached : g_cachedOtherAppProcesses) {
            if (!cached.creationTimeValid) {
                // OpenProcess was denied for this PID; the snapshot
                // set equality above already proved this PID still
                // belongs to the other app on this poll.
                alive.insert(cached.pid);
                continue;
            }
            FILETIME creationTime{};
            if (otherAppProcessCreationTime(cached.pid, creationTime, false) &&
                creationTime.dwLowDateTime ==
                  cached.creationTime.dwLowDateTime &&
                creationTime.dwHighDateTime ==
                  cached.creationTime.dwHighDateTime) {
                alive.insert(cached.pid);
            }
        }
        if (alive.size() ==
            static_cast<int>(g_cachedOtherAppProcesses.size())) {
            return alive;
        }
        if (!alive.isEmpty()) {
            // A cached PID died or was reused while others live:
            // the surviving subset could miss the main window and
            // misread the state as logged out. Refresh fully.
            return refreshOtherAppPids();
        }
        // Every cached process exited: the other app may have restarted under new
        // PIDs, so fall through to a full refresh right away.
    }
    return refreshOtherAppPids();
}

struct OtherAppWindowInfo
{
    const QSet<DWORD>* otherAppPids = nullptr;
    bool hasLoginWindow = false;
    bool hasOtherVisibleWindow = false;
    bool hasMainWindow = false;
};

BOOL CALLBACK enumOtherAppWindows(HWND hwnd, LPARAM lParam)
{
    auto* info = reinterpret_cast<OtherAppWindowInfo*>(lParam);
    DWORD pid = 0;
    GetWindowThreadProcessId(hwnd, &pid);
    if (pid == 0 || !info->otherAppPids->contains(pid) ||
        !IsWindowVisible(hwnd)) {
        return TRUE;
    }
    if (IsIconic(hwnd)) {
        // Minimized: logged-in main window in the taskbar, whatever
        // its chat title says (even an empty/unreadable one).
        // Unknown -> yield, never Login.
        info->hasOtherVisibleWindow = true;
        return TRUE;
    }
    wchar_t titleBuffer[512];
    const int titleLength = GetWindowTextW(hwnd, titleBuffer, 512);
    const QString title = QString::fromWCharArray(titleBuffer, titleLength);
    if (title.isEmpty()) {
        // Visible window we cannot identify: unknown -> yield,
        // never proof of logged out.
        info->hasOtherVisibleWindow = true;
        return TRUE;
    }

    // Size + tight title match decide (see classifyOtherAppWindow): a
    // large main window mentioning login in its title stays Main, and a
    // window whose rect cannot be read is Other (unknown -> yield),
    // never Login.
    RECT rect{};
    const bool haveRect = GetWindowRect(hwnd, &rect) != FALSE;
    const int width = haveRect ? static_cast<int>(rect.right - rect.left) : 0;
    const int height = haveRect ? static_cast<int>(rect.bottom - rect.top) : 0;
    switch (classifyOtherAppWindow(title, width, height)) {
        case OtherAppWindowKind::Main:
            info->hasMainWindow = true;
            return FALSE; // decisive: stop enumerating
        case OtherAppWindowKind::Login:
            info->hasLoginWindow = true;
            break;
        case OtherAppWindowKind::Other:
            info->hasOtherVisibleWindow = true;
            break;
    }
    return TRUE;
}

} // namespace

OtherCaptureAppState detectOtherCaptureAppState()
{
    const auto pidsOpt = otherAppPids();
    if (!pidsOpt.has_value() || pidsOpt->isEmpty()) {
        // Failed snapshot -> RunningUnknown (yield); successful
        // empty snapshot -> NotRunning (take the hotkey back).
        return otherCaptureAppStateForSnapshot(
          pidsOpt.has_value()
            ? std::optional<int>(static_cast<int>(pidsOpt->size()))
            : std::nullopt);
    }
    const QSet<DWORD> pids = pidsOpt.value();
    OtherAppWindowInfo info;
    info.otherAppPids = &pids;
    EnumWindows(enumOtherAppWindows, reinterpret_cast<LPARAM>(&info));
    if (info.hasMainWindow) {
        return OtherCaptureAppState::RunningLikelyLoggedIn;
    }
    if (info.hasLoginWindow && !info.hasOtherVisibleWindow) {
        // Only a login window is visible: clearly not logged in yet.
        return OtherCaptureAppState::RunningNotLoggedIn;
    }
    // Running but hidden in tray, a small/resized main window, or an
    // unrecognised window: cannot prove logged-out, so the caller yields
    // the hotkey (safe fallback).
    return OtherCaptureAppState::RunningUnknown;
}

#else

OtherCaptureAppState detectOtherCaptureAppState()
{
    return OtherCaptureAppState::NotRunning;
}

#endif
