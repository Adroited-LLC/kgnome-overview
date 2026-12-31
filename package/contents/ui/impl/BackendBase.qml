// SPDX-FileCopyrightText: 2026 Matt Hoffer <matt@adroited.com>
// SPDX-License-Identifier: GPL-2.0-or-later
// Shared body of the two C++ module backends (BackendModule.qml imports the
// module by URI, BackendLocal.qml by absolute path); they only differ in how
// they import org.kgnome.overview and fill in the models below.
import QtQuick

QtObject {
    id: backend
    property string kind: ""
    property string searchText: ""
    property var favoriteIds: []

    // Typed as QtObject on purpose: Plasma's kicker plugin also has a C++
    // class called AppsModel, which confuses QML's type check if both are loaded.
    property QtObject apps: null
    property QtObject favorites: null
    property QtObject searchApps: null
    property QtObject launcher: null
    // KG.Uninstaller; null with a C++ module built before uninstall support
    // (the plugin can't be reloaded until the next login)
    property QtObject uninstaller: null

    // Bumped whenever a model's content changes, so JS lookups re-evaluate.
    // One counter per model: a search keystroke must not rebuild the grid.
    property int appsRevision: 0
    property int favoritesRevision: 0
    property int searchRevision: 0
    readonly property list<Connections> _watchers: [
        Connections { target: backend.apps; function onModelReset() { backend.appsRevision++ } function onCountChanged() { backend.appsRevision++ } },
        Connections { target: backend.favorites; function onModelReset() { backend.favoritesRevision++ } function onCountChanged() { backend.favoritesRevision++ } },
        Connections { target: backend.searchApps; function onModelReset() { backend.searchRevision++ } function onCountChanged() { backend.searchRevision++ } }
    ]

    function count(which) {
        return modelFor(which).count;
    }
    // Normalised entry: {name, iconName, iconPath, icon, storageId}
    function appAt(which, row) {
        const e = modelFor(which).get(row);
        if (!e || e.storageId === undefined) {
            return null;
        }
        return {name: e.name, iconName: e.iconName, iconPath: e.iconPath || "", icon: e.iconName, storageId: e.storageId};
    }

    function modelFor(which) {
        return which === "favorites" ? favorites : which === "search" ? searchApps : apps;
    }
    function launch(which, row) {
        return modelFor(which).launchRow(row);
    }
    function launchId(storageId) {
        return launcher ? launcher.launch(storageId) : false;
    }
}
