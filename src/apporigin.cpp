// SPDX-FileCopyrightText: 2026 Matt Hoffer <matt@adroited.com>
// SPDX-License-Identifier: GPL-2.0-or-later
#include "apporigin.h"

#include <KConfigGroup>
#include <KDesktopFile>
#include <KService>

#include <QDir>
#include <QFileInfo>
#include <QStandardPaths>

namespace
{
QString normalizedId(const QString &idIn)
{
    QString id = idIn.trimmed();
    if (id.startsWith(QLatin1String("applications:"))) {
        id = id.mid(13);
    }
    if (!id.isEmpty() && !id.endsWith(QLatin1String(".desktop"))) {
        id += QLatin1String(".desktop");
    }
    return id;
}

QString dataHome()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation);
}

// The part of an entry path below ".../applications/", e.g. "kde4/foo.desktop".
QString relativeToApplications(const QString &path)
{
    const QLatin1String marker("/applications/");
    const int i = path.lastIndexOf(marker);
    return i < 0 ? QFileInfo(path).fileName() : path.mid(i + marker.size());
}
}

namespace AppOrigin
{
bool isProtectedId(const QString &storageIdIn)
{
    const QString id = normalizedId(storageIdIn);
    static const QStringList exact = {
        QStringLiteral("systemsettings.desktop"),
        QStringLiteral("org.kde.plasmashell.desktop"),
        QStringLiteral("org.kde.kinfocenter.desktop"),
        QStringLiteral("org.kde.polkit-kde-authentication-agent-1.desktop"),
        QStringLiteral("org.kde.krunner.desktop"),
        QStringLiteral("org.kde.plasma-welcome.desktop"),
        QStringLiteral("org.kde.konsole.desktop"), // see isProtectedPackage()
    };
    static const QStringList prefixes = {
        QStringLiteral("org.kde.discover"), // the fallback for everything else
        QStringLiteral("org.kde.kwin"),
        QStringLiteral("org.kde.plasma."),
        QStringLiteral("kcm_"),
    };
    if (exact.contains(id)) {
        return true;
    }
    for (const QString &p : prefixes) {
        if (id.startsWith(p)) {
            return true;
        }
    }
    return false;
}

bool isProtectedPackage(const QString &name)
{
    // exact names, or a name followed by "-..." (e.g. "kwin" covers "kwin-wayland")
    static const QStringList families = {
        QStringLiteral("kwin"), QStringLiteral("plasma-workspace"), QStringLiteral("plasma-desktop"),
        QStringLiteral("plasma-discover"), QStringLiteral("plasma-nm"), QStringLiteral("plasma-pa"),
        QStringLiteral("plasma-integration"), QStringLiteral("powerdevil"), QStringLiteral("bluedevil"),
        QStringLiteral("kscreen"), QStringLiteral("sddm"), QStringLiteral("systemsettings"),
        QStringLiteral("kinfocenter"), QStringLiteral("polkit"), QStringLiteral("PackageKit"),
        QStringLiteral("packagekit"), QStringLiteral("flatpak"), QStringLiteral("snapd"),
        QStringLiteral("dnf"), QStringLiteral("dnf5"), QStringLiteral("rpm"), QStringLiteral("apt"),
        QStringLiteral("dpkg"), QStringLiteral("pacman"), QStringLiteral("zypper"), QStringLiteral("libzypp"),
        QStringLiteral("glibc"), QStringLiteral("libc6"), QStringLiteral("systemd"), QStringLiteral("dbus"),
        QStringLiteral("NetworkManager"), QStringLiteral("network-manager"), QStringLiteral("pipewire"),
        QStringLiteral("wireplumber"), QStringLiteral("mesa"), QStringLiteral("xwayland"),
        QStringLiteral("xorg-x11-server-Xwayland"), QStringLiteral("kernel"), QStringLiteral("linux"),
        QStringLiteral("bash"), QStringLiteral("coreutils"), QStringLiteral("sudo"), QStringLiteral("util-linux"),
        QStringLiteral("filesystem"), QStringLiteral("base-files"), QStringLiteral("fedora-release"),
        QStringLiteral("konsole"), // the only terminal on many Plasma installs; keep a way to recover
    };
    // library families (any suffix)
    static const QStringList prefixes = {
        QStringLiteral("kf6-"), QStringLiteral("qt6-"), QStringLiteral("libkf6"), QStringLiteral("libqt6"),
        QStringLiteral("kf5-"), QStringLiteral("qt5-"),
    };
    for (const QString &f : families) {
        if (name == f || name.startsWith(f + QLatin1Char('-'))) {
            return true;
        }
    }
    for (const QString &p : prefixes) {
        if (name.startsWith(p)) {
            return true;
        }
    }
    return false;
}

bool Info::needsAuth() const
{
    switch (kind) {
    case Kind::Flatpak:
        return !flatpakUser;
    case Kind::Snap:
    case Kind::Package:
        return true;
    default:
        return false;
    }
}

bool Info::removable() const
{
    return valid && !protectedApp && kind != Kind::Unknown;
}

QString Info::kindName() const
{
    switch (kind) {
    case Kind::Flatpak:
        return QStringLiteral("flatpak");
    case Kind::Snap:
        return QStringLiteral("snap");
    case Kind::Local:
        return QStringLiteral("local");
    case Kind::Package:
        return QStringLiteral("package");
    case Kind::Unknown:
        break;
    }
    return QStringLiteral("unknown");
}

QVariantMap Info::toMap() const
{
    return {
        {QStringLiteral("valid"), valid},
        {QStringLiteral("kind"), kindName()},
        {QStringLiteral("storageId"), storageId},
        {QStringLiteral("entryPath"), entryPath},
        {QStringLiteral("name"), name},
        {QStringLiteral("iconName"), iconName},
        {QStringLiteral("flatpakRef"), flatpakRef},
        {QStringLiteral("flatpakUser"), flatpakUser},
        {QStringLiteral("snapName"), snapName},
        {QStringLiteral("protected"), protectedApp},
        {QStringLiteral("needsAuth"), needsAuth()},
        {QStringLiteral("removable"), removable()},
    };
}

Info classify(const QString &storageIdIn)
{
    Info info;
    info.storageId = normalizedId(storageIdIn);
    const KService::Ptr service = info.storageId.isEmpty() ? KService::Ptr() : KService::serviceByStorageId(info.storageId);
    if (!service || !service->isApplication()) {
        return info;
    }
    info.valid = true;
    info.storageId = service->storageId();
    info.name = service->name();
    info.iconName = service->icon();
    info.protectedApp = isProtectedId(info.storageId);

    QString path = QFileInfo(service->entryPath()).absoluteFilePath();
    const QString home = dataHome();
    const QString localApps = home + QStringLiteral("/applications/");

    // A file in ~/.local/share/applications that shadows a system-wide one
    // (an edited menu entry) isn't an app of its own: classify the original.
    if (path.startsWith(localApps)) {
        const QString rel = relativeToApplications(path);
        const QStringList all = QStandardPaths::locateAll(QStandardPaths::GenericDataLocation, QStringLiteral("applications/") + rel);
        for (const QString &candidate : all) {
            const QString abs = QFileInfo(candidate).absoluteFilePath();
            if (!abs.startsWith(localApps)) {
                path = abs;
                break;
            }
        }
    }
    info.entryPath = path;

    if (path.contains(QLatin1String("/flatpak/exports/share/applications/"))) {
        info.kind = Kind::Flatpak;
        info.flatpakUser = path.startsWith(home + QStringLiteral("/flatpak/"));
        const KDesktopFile df(path);
        info.flatpakRef = df.desktopGroup().readEntry("X-Flatpak", QString());
        if (info.flatpakRef.isEmpty()) {
            info.flatpakRef = QFileInfo(path).completeBaseName();
        }
    } else if (path.contains(QLatin1String("/snapd/desktop/applications/"))) {
        info.kind = Kind::Snap;
        const KDesktopFile df(path);
        info.snapName = df.desktopGroup().readEntry("X-SnapInstanceName", QString());
        if (info.snapName.isEmpty()) {
            // <snap>_<app>.desktop
            info.snapName = QFileInfo(path).completeBaseName().section(QLatin1Char('_'), 0, 0);
        }
    } else if (path.startsWith(localApps)) {
        info.kind = Kind::Local;
    } else if (path.startsWith(QLatin1String("/usr/")) || path.startsWith(QLatin1String("/opt/"))) {
        info.kind = Kind::Package;
    }
    // anything else (/nix/store, a custom XDG_DATA_DIRS prefix, ...): Unknown
    return info;
}
}
