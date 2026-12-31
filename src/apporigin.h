// SPDX-FileCopyrightText: 2026 Matt Hoffer <matt@adroited.com>
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <QString>
#include <QVariantMap>

/**
 * Where an installed application comes from, decided from its .desktop
 * file's location alone (no D-Bus, no subprocess), so it is cheap enough to
 * call from KWin for every icon shown in the app grid's edit mode.
 * Shared by the QML plugin (Uninstaller) and the kgnome-overview-uninstall
 * helper, which does the actual removal outside the compositor.
 */
namespace AppOrigin
{
enum class Kind {
    Unknown, ///< can't tell (Nix, a custom prefix, ...): offer Discover instead
    Flatpak, ///< flatpak uninstall [--user|--system] <ref>
    Snap, ///< snap remove <name>
    Local, ///< a launcher in ~/.local/share/applications: moved to the Trash
    Package, ///< a distribution package: PackageKit RemovePackages
};

struct Info {
    Kind kind = Kind::Unknown;
    QString storageId; ///< e.g. "org.kde.kate.desktop"
    QString entryPath; ///< the .desktop file that decided the kind
    QString name;
    QString iconName;
    QString flatpakRef; ///< Flatpak app id (X-Flatpak)
    bool flatpakUser = false;
    QString snapName;
    bool protectedApp = false; ///< part of the desktop itself: never offered
    bool valid = false; ///< the storage id is a known application

    /// Removing it needs an admin password prompt (polkit).
    bool needsAuth() const;
    /// Uninstall can be offered (a known, unprotected app of a known kind).
    bool removable() const;
    QString kindName() const;
    QVariantMap toMap() const;
};

/// Classify an application by storage id ("applications:" prefix and a
/// missing ".desktop" suffix are accepted).
Info classify(const QString &storageId);

/// Desktop ids that are part of Plasma (or that this project relies on),
/// which uninstall is never offered for.
bool isProtectedId(const QString &storageId);

/// Package names (distribution packages) that must never be removed this
/// way, even if a .desktop file of theirs shows up in the grid.
bool isProtectedPackage(const QString &packageName);
}
