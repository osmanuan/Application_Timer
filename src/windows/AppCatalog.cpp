// Resolves Windows AppsFolder entries to stable packaged IDs or executable paths.
// All Shell work runs in a COM apartment on a worker thread.
#include "AppCatalog.h"
#include "ShellIcon.h"
#include <QCoreApplication>
#include <QDirIterator>
#include <QFileInfo>
#include <QStandardPaths>
#include <QCollator>
#include <QSet>
#include <windows.h>
#include <shlobj.h>
#include <shobjidl.h>
#include <propsys.h>
#include <wrl/client.h>

using Microsoft::WRL::ComPtr;

// Expand platform variables and preserve the executable's full identity.
QString AppCatalog::pathId(QString path) {
    path = QDir::fromNativeSeparators(path.trimmed().remove('"'));
    if (!path.endsWith(".exe", Qt::CaseInsensitive) || !QDir::isAbsolutePath(path)) return {};
    return "exe:" + QDir::cleanPath(path).toLower();
}

// Convert and release memory allocated by the Windows Shell.
static QString takeString(PWSTR raw) {
    QString value = raw ? QString::fromWCharArray(raw) : QString();
    CoTaskMemFree(raw);
    return value;
}

// Fetch a string property only when the Shell item exposes it.
static QString property(IShellItem2 *item, const PROPERTYKEY &key) {
    PWSTR value = nullptr;
    if (FAILED(item->GetString(key, &value))) return {};
    return takeString(value);
}

// Resolve a shortcut without executing it or invoking a system search prompt.
static QString linkPath(const QString &path) {
    ComPtr<IShellLinkW> link;
    ComPtr<IPersistFile> file;
    if (FAILED(CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER,
                                IID_PPV_ARGS(&link))) || FAILED(link.As(&file))) return {};
    if (FAILED(file->Load(reinterpret_cast<LPCWSTR>(path.utf16()), STGM_READ))) return {};
    wchar_t buffer[32768] = {};
    if (FAILED(link->GetPath(buffer, 32768, nullptr, 0))) return {};
    return AppCatalog::pathId(QString::fromWCharArray(buffer));
}

// Index Start Menu shortcut names to resolve Shell entries with no exposed path.
static QHash<QString, QSet<QString>> shortcuts() {
    QHash<QString, QSet<QString>> result;
    auto folders = QStandardPaths::standardLocations(QStandardPaths::ApplicationsLocation);
    for (auto location : {CSIDL_PROGRAMS, CSIDL_COMMON_PROGRAMS}) {
        wchar_t path[MAX_PATH] = {};
        if (SUCCEEDED(SHGetFolderPathW(nullptr, location, nullptr, SHGFP_TYPE_CURRENT, path)))
            folders << QDir::fromNativeSeparators(QString::fromWCharArray(path));
    }
    folders.removeDuplicates();
    for (const auto &folder : folders) {
        QDirIterator it(folder, {"*.lnk"}, QDir::Files, QDirIterator::Subdirectories);
        while (it.hasNext()) {
            auto path = it.next();
            auto id = linkPath(QDir::toNativeSeparators(path));
            if (!id.isEmpty()) result[QFileInfo(path).completeBaseName().toLower()].insert(id);
        }
    }
    return result;
}

// Preserve alpha from the small Shell icon when converting to a Qt image.
static QImage shellIcon(IShellItem2 *item) {
    ComPtr<IShellItemImageFactory> factory;
    HBITMAP bitmap = nullptr;
    if (FAILED(item->QueryInterface(IID_PPV_ARGS(&factory))) ||
        FAILED(factory->GetImage({64, 64}, SIIGBF_ICONONLY, &bitmap))) return {};
    QImage image = shellIconImage(bitmap);
    DeleteObject(bitmap);
    return image;
}

// Walk installed app registrations. Never guess an ID from an executable basename.
static QList<AppInfo> readApps() {
    const auto paths = shortcuts();
    const auto self = AppCatalog::pathId(QCoreApplication::applicationFilePath());
    QList<AppInfo> apps;
    QSet<QString> seen;
    PROPERTYKEY appKey = {}, targetKey = {};
    PSGetPropertyKeyFromName(L"System.AppUserModel.ID", &appKey);
    PSGetPropertyKeyFromName(L"System.Link.TargetParsingPath", &targetKey);
    ComPtr<IShellItem> folder;
    ComPtr<IEnumShellItems> enumerator;
    // AppsFolder is a virtual shell namespace, independent of the UI language.
    if (FAILED(SHCreateItemFromParsingName(L"shell:AppsFolder", nullptr, IID_PPV_ARGS(&folder))) ||
        FAILED(folder->BindToHandler(nullptr, BHID_EnumItems, IID_PPV_ARGS(&enumerator)))) return apps;
    ComPtr<IShellItem> entry;
    while (enumerator->Next(1, entry.ReleaseAndGetAddressOf(), nullptr) == S_OK) {
        ComPtr<IShellItem2> item;
        PWSTR raw = nullptr;
        if (FAILED(entry.As(&item)) || FAILED(item->GetDisplayName(SIGDN_NORMALDISPLAY, &raw))) continue;
        QString name = takeString(raw).trimmed();
        if (name.isEmpty()) continue;
        const QString aumid = property(item.Get(), appKey);
        QString id = AppCatalog::pathId(property(item.Get(), targetKey));
        if (aumid.contains('!')) id = "app:" + aumid.toLower();
        if (id.isEmpty() && SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &raw))) {
            const auto path = takeString(raw);
            id = path.endsWith(".lnk", Qt::CaseInsensitive) ? linkPath(path) : AppCatalog::pathId(path);
        }
        if (id.isEmpty()) {
            const auto links = paths.value(name.toLower());
            if (links.size() == 1) id = *links.cbegin();
        }
        if (id.isEmpty() || id == self || seen.contains(id)) continue;
        seen.insert(id);
        apps.append({id, name, shellIcon(item.Get())});
    }
    return apps;
}

// Return a language-aware sorted catalog after releasing the COM apartment.
QList<AppInfo> AppCatalog::discover() {
    const HRESULT status = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    if (FAILED(status) && status != RPC_E_CHANGED_MODE) return {};
    auto apps = readApps();
    if (SUCCEEDED(status)) CoUninitialize();
    QCollator order;
    order.setCaseSensitivity(Qt::CaseInsensitive);
    order.setNumericMode(true);
    std::sort(apps.begin(), apps.end(), [&](const AppInfo &a, const AppInfo &b) {
        return order.compare(a.name, b.name) < 0;
    });
    return apps;
}
