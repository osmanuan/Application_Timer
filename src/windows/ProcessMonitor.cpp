// Match Windows processes and verify their identity again before closing a relaunch.
#include "ProcessMonitor.h"
#include "AppCatalog.h"
#include <windows.h>
#include <tlhelp32.h>
#include <QDir>
#include <QFileInfo>
#include <QRect>

// Read the Windows sleep-excluding clock in milliseconds.
qint64 ProcessMonitor::awakeTime() {
    ULONGLONG ticks = 0;
    QueryUnbiasedInterruptTime(&ticks);
    return qint64(ticks / 10000);
}

// A locked session cannot open the active input desktop for switching.
bool ProcessMonitor::desktopLocked() {
    HDESK desktop = OpenInputDesktop(0, FALSE, DESKTOP_READOBJECTS | DESKTOP_SWITCHDESKTOP);
    if (!desktop) return true;
    CloseDesktop(desktop);
    return false;
}

// Query a process's packaged identity when available.
static QString packageKey(HANDLE handle) {
    using ReadId = LONG (WINAPI *)(HANDLE, UINT32 *, PWSTR);
    // Cache the optional Windows package API once for all samples.
    static const auto read = reinterpret_cast<ReadId>(
        GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "GetApplicationUserModelId"));
    wchar_t id[512] = {};
    UINT32 size = 512;
    if (!read || read(handle, &size, id) != ERROR_SUCCESS) return {};
    return "app:" + QString::fromWCharArray(id).toLower();
}

// Collect candidate filenames for launcher handoffs without scanning the disk.
static QMultiHash<QString, QString> relatedPrograms(const QHash<QString, QString> &tracked) {
    QMultiHash<QString, QString> related;
    for (auto it = tracked.cbegin(); it != tracked.cend(); ++it) {
        if (!it.key().startsWith("exe:")) continue;
        const QFileInfo target(it.key().mid(4));
        if (target.dir().isRoot()) continue;
        const QString base = target.completeBaseName();
        if (base.endsWith("launcher")) {
            QString game;
            for (const auto c : it.value().toLower())
                if (c.isLetterOrNumber()) game += c;
            if (game.isEmpty()) continue;
            related.insert(game + "launcher.exe", it.key());
            related.insert(game + "launcherglobal.exe", it.key());
            for (const QString &client : {game, game + "client"}) {
                related.insert(client + ".exe", it.key());
                related.insert(client + "-win64-shipping.exe", it.key());
            }
        } else if (!base.endsWith("-win64-shipping")) {
            related.insert(base + "-win64-shipping.exe", it.key());
        }
    }
    return related;
}

// Only accept a related binary inside one unambiguous installation directory.
static QString launcherFor(const QString &pathId, const QMultiHash<QString, QString> &related) {
    const QString filename = pathId.section('/', -1);
    QString match;
    const auto range = related.equal_range(filename);
    for (auto it = range.first; it != range.second; ++it) {
        const auto &id = it.value();
        if (!pathId.startsWith(id.left(id.lastIndexOf('/') + 1))) continue;
        if (!match.isEmpty() && match != id) return {};
        match = id;
    }
    return match;
}

// Keep the full creation timestamp to distinguish reused process IDs.
static quint64 fileTicks(FILETIME time) {
    ULARGE_INTEGER ticks;
    ticks.LowPart = time.dwLowDateTime;
    ticks.HighPart = time.dwHighDateTime;
    return ticks.QuadPart;
}

// Use the same time base as GetProcessTimes for the expiry boundary.
quint64 ProcessMonitor::timestamp() {
    FILETIME now;
    GetSystemTimeAsFileTime(&now);
    return fileTicks(now);
}

// Query the executable behind the handle, including the installation path.
static QString imageKey(HANDLE process) {
    wchar_t path[32768];
    DWORD size = 32768;
    if (!QueryFullProcessImageNameW(process, 0, path, &size)) return {};
    return AppCatalog::pathId(QString::fromWCharArray(path, int(size)));
}

// An unknown creation time must never authorize a close.
static quint64 creationTime(HANDLE process) {
    FILETIME created, exited, kernel, user;
    return GetProcessTimes(process, &created, &exited, &kernel, &user) ? fileTicks(created) : 0;
}

// Filter by session, resolve exact paths, and collapse all instances per app.
ProcessSample ProcessMonitor::sample(const QHash<QString, QString> &tracked) {
    ProcessSample result;
    result.wall = QDateTime::currentDateTime();
    result.awakeMs = awakeTime();
    if (tracked.isEmpty()) return result;
    const auto now = timestamp();
    const auto related = relatedPrograms(tracked);
    QSet<QString> names(related.keyBegin(), related.keyEnd());
    bool packaged = false;
    for (const auto &id : tracked.keys()) {
        if (id.startsWith("app:")) packaged = true;
        else names.insert(QFileInfo(id.mid(4)).fileName().toLower());
    }
    DWORD session = 0;
    ProcessIdToSessionId(GetCurrentProcessId(), &session);
    HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snapshot == INVALID_HANDLE_VALUE) { result.valid = false; return result; }
    PROCESSENTRY32W entry = {};
    entry.dwSize = sizeof(entry);
    result.valid = Process32FirstW(snapshot, &entry);
    if (result.valid) do {
        const bool checkPath = names.contains(QString::fromWCharArray(entry.szExeFile).toLower());
        if (!checkPath && !packaged) continue;
        DWORD owner = 0;
        if (!ProcessIdToSessionId(entry.th32ProcessID, &owner) || owner != session) continue;
        HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, entry.th32ProcessID);
        if (!process) continue;
        QString identity = packaged ? packageKey(process) : QString();
        QString id = identity;
        if (!tracked.contains(id) && checkPath) {
            identity = imageKey(process);
            id = tracked.contains(identity) ? identity : launcherFor(identity, related);
        }
        if (tracked.contains(id)) {
            result.running.insert(id);
            result.pids[id].insert(entry.th32ProcessID);
            const auto created = creationTime(process);
            result.instances.insert(entry.th32ProcessID, {created, identity, entry.th32ParentProcessID});
            if (created && created <= now) {
                const qint64 age = (now - created) / 10000;
                result.ageMs[id] = qMax(result.ageMs.value(id), age);
            }
        }
        CloseHandle(process);
    } while (Process32NextW(snapshot, &entry));
    CloseHandle(snapshot);
    return result;
}

// Confirm the same user owns both processes, even in a shared desktop session.
static bool sameUser(HANDLE process) {
    auto userSid = [](HANDLE handle) {
        HANDLE token = nullptr;
        if (!OpenProcessToken(handle, TOKEN_QUERY, &token)) return QByteArray();
        alignas(TOKEN_USER) BYTE data[sizeof(TOKEN_USER) + SECURITY_MAX_SID_SIZE];
        DWORD bytes = 0;
        QByteArray sid;
        if (GetTokenInformation(token, TokenUser, data, sizeof(data), &bytes)) {
            auto value = reinterpret_cast<TOKEN_USER *>(data)->User.Sid;
            sid = QByteArray(static_cast<const char *>(value), GetLengthSid(value));
        }
        CloseHandle(token);
        return sid;
    };
    const auto owner = userSid(process);
    return !owner.isEmpty() && owner == userSid(GetCurrentProcess());
}

// Use one handle for validation and termination so a reused PID cannot redirect it.
static ProcessMonitor::CloseResult closeInstance(quint32 pid, const ProcessInstance &instance) {
    using Result = ProcessMonitor::CloseResult;
    DWORD shell = 0;
    GetWindowThreadProcessId(GetShellWindow(), &shell);
    if (!pid || pid == GetCurrentProcessId() || pid == shell) return Result::Failed;
    HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION | PROCESS_TERMINATE, FALSE, pid);
    if (!process) return GetLastError() == ERROR_INVALID_PARAMETER ? Result::None : Result::Failed;
    Result result = Result::Failed;
    using CriticalCheck = BOOL (WINAPI *)(HANDLE, PBOOL);
    // Some MinGW headers omit this API. Refuse to close if it is unavailable.
    static const auto criticalCheck = reinterpret_cast<CriticalCheck>(
        GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "IsProcessCritical"));
    BOOL critical = TRUE;
    const auto created = creationTime(process);
    if (created && created != instance.created) {
        result = Result::None;
    } else if (created && criticalCheck && criticalCheck(process, &critical) && !critical && sameUser(process)) {
        const auto identity = instance.identity.startsWith("app:") ? packageKey(process) : imageKey(process);
        if (!identity.isEmpty() && identity == instance.identity && TerminateProcess(process, 1))
            result = Result::Closed;
    }
    CloseHandle(process);
    return result;
}

// Group a launch's processes into one alert and leave pre-expiry sessions alone.
ProcessMonitor::CloseResult ProcessMonitor::closeRelaunches(const QString &id, quint64 since,
                                                          const ProcessSample &previous,
                                                          const ProcessSample &current) {
    auto result = CloseResult::None;
    for (auto pid : current.pids.value(id)) {
        const auto instance = current.instances.value(pid);
        if (!since || instance.created <= since || previous.instances.value(pid).created == instance.created)
            continue;
        // A running app can start more workers of its own executable after expiry.
        const auto parent = current.instances.value(instance.parent);
        if (parent.identity == instance.identity && parent.created <= since) continue;
        const auto status = closeInstance(pid, instance);
        if (status == CloseResult::Failed || result == CloseResult::None) result = status;
    }
    return result;
}

// Prefer the screen containing the largest visible window of the timed app.
QString ProcessMonitor::monitorName(const QSet<quint32> &pids) {
    struct Query { const QSet<quint32> &ids; long long area; HWND handle; };
    Query query{pids, 0, nullptr};
    EnumWindows([](HWND window, LPARAM ptr) -> BOOL {
        auto &q = *reinterpret_cast<Query *>(ptr);
        DWORD pid = 0;
        GetWindowThreadProcessId(window, &pid);
        RECT r;
        if (q.ids.contains(pid) && IsWindowVisible(window) && !IsIconic(window) &&
            GetWindowRect(window, &r)) {
            qint64 area = qint64(r.right - r.left) * (r.bottom - r.top);
            if (area > q.area) {
                q.area = area;
                q.handle = window;
            }
        }
        return TRUE;
    }, reinterpret_cast<LPARAM>(&query));
    if (!query.handle) return {};
    const auto display = MonitorFromWindow(query.handle, MONITOR_DEFAULTTOPRIMARY);
    MONITORINFOEXW info = {};
    info.cbSize = sizeof(info);
    if (!GetMonitorInfoW(display, &info)) return {};
    return QString::fromWCharArray(info.szDevice);
}
