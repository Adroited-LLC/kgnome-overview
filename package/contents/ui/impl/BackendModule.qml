// SPDX-FileCopyrightText: 2026 Matt Hoffer <matt@adroited.com>
// SPDX-License-Identifier: GPL-2.0-or-later
// Backend using the C++ module found through the QML import path
// (QML_IMPORT_PATH from ~/.config/plasma-workspace/env/kgnome-overview.sh,
// effective after the next login). The body is in BackendBase.qml.
import QtQuick
import org.kgnome.overview as KG

BackendBase {
    id: backend
    kind: "module"
    apps: KG.AppsModel {}
    favorites: KG.AppsModel {
        favoritesOnly: true
        favoriteIds: backend.favoriteIds
    }
    searchApps: KG.AppsModel {
        filterString: backend.searchText
        limit: 12
    }
    launcher: KG.Launcher
    uninstaller: {
        try {
            return KG.Uninstaller || null;
        } catch (e) {
            return null;
        }
    }
}
