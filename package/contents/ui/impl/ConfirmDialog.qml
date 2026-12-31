// SPDX-FileCopyrightText: 2026 Matt Hoffer <matt@adroited.com>
// SPDX-License-Identifier: GPL-2.0-or-later
// "Uninstall <app>?" confirmation, shown for effect.uninstallConfirm (the
// edit mode's red x and the app menu's "Uninstall…"). Styled like GNOME's
// modal dialogs (.modal-dialog on the overview: $system_overlay_bg_color,
// rounded, buttons at the bottom, destructive action in red) over the
// DIALOG_SHADE_NORMAL shade. Esc cancels, Return uninstalls
// (ScreenView.handleKey); clicking the shade cancels.
import QtQuick
import "Layout.js" as L

Item {
    id: dialog

    required property Item screenView
    readonly property QtObject effect: screenView.effect
    readonly property real s: screenView.s
    readonly property string appId: effect.uninstallConfirm
    readonly property bool open: appId.length > 0

    // keep the last app while the closing animation runs
    property string shownId: ""
    onAppIdChanged: if (appId.length > 0) shownId = appId
    readonly property var info: shownId.length > 0 ? effect.uninstallInfo(shownId) : null
    readonly property var app: {
        if (shownId.length === 0 || !effect.backend || !effect.appLayout) {
            return null;
        }
        const inst = effect.appLayout.installed[shownId];
        return inst ? effect.backend.appAt("apps", inst.row) : null;
    }
    readonly property string appName: app ? app.name : info && info.name ? info.name : shownId
    readonly property bool viaDiscover: info !== null && !info.removable

    readonly property string message: {
        if (!info) {
            return "";
        }
        if (viaDiscover) {
            return "Discover will open, where you can uninstall it.";
        }
        switch (info.kind) {
        case "flatpak":
            return "The Flatpak app will be removed; its settings and data are kept."
                   + (info.needsAuth ? " You may be asked for your password." : "");
        case "snap":
            return "The snap will be removed. You may be asked for your password.";
        case "local":
            return "Its launcher will be moved to the Trash.";
        case "package":
            return "The system package that provides it will be removed. You will be asked for your password.";
        }
        return "";
    }

    function accept() {
        if (open) {
            effect.confirmUninstall();
        }
    }
    function cancel() {
        if (open) {
            effect.cancelUninstall();
        }
    }

    visible: shade.opacity > 0
    enabled: open

    Rectangle {
        id: shade
        anchors.fill: parent
        color: Qt.rgba(0, 0, 0, 204 / 255)
        opacity: dialog.open ? 1 : 0
        Behavior on opacity { NumberAnimation { duration: 150; easing.type: Easing.OutQuad } }
        MouseArea {
            anchors.fill: parent
            acceptedButtons: Qt.AllButtons
            onClicked: dialog.cancel()
            onWheel: wheel => wheel.accepted = true
        }
    }

    Rectangle {
        id: panel
        anchors.centerIn: parent
        width: Math.round(420 * dialog.s)
        height: content.implicitHeight + 2 * Math.round(24 * dialog.s)
        radius: Math.round(28 * dialog.s)
        color: L.SYSTEM_OVERLAY_BG_COLOR
        opacity: shade.opacity
        scale: L.lerp(0.9, 1, shade.opacity)
        Accessible.role: Accessible.Dialog
        Accessible.name: title.text

        MouseArea {
            anchors.fill: parent   // swallow clicks on the panel
        }

        Column {
            id: content
            x: Math.round(24 * dialog.s)
            y: Math.round(24 * dialog.s)
            width: parent.width - 2 * x
            spacing: Math.round(12 * dialog.s)

            AsyncIcon {
                anchors.horizontalCenter: parent.horizontalCenter
                size: Math.round(64 * dialog.s)
                iconPath: dialog.app ? dialog.app.iconPath : ""
                fallback: dialog.app ? dialog.app.icon : dialog.info ? dialog.info.iconName : ""
            }
            Text {
                id: title
                width: parent.width
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.Wrap
                color: L.SYSTEM_FG_COLOR
                // %title_2: 15pt, weight 800
                font.pixelSize: Math.round(15 * 96 / 72 * dialog.s)
                font.weight: Font.ExtraBold
                text: "Uninstall \u201c" + dialog.appName + "\u201d?"
            }
            Text {
                width: parent.width
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.Wrap
                color: Qt.alpha(L.SYSTEM_FG_COLOR, 0.8)
                font.pixelSize: dialog.screenView.fontPx
                text: dialog.message
            }
            Item {
                width: 1
                height: Math.round(4 * dialog.s)
            }
            Row {
                width: parent.width
                spacing: Math.round(12 * dialog.s)
                Repeater {
                    model: [{text: "Cancel", destructive: false},
                            {text: dialog.viaDiscover ? "Open Discover" : "Uninstall", destructive: !dialog.viaDiscover}]
                    delegate: Rectangle {
                        required property var modelData
                        required property int index
                        width: (parent.width - parent.spacing) / 2
                        height: Math.round(40 * dialog.s)
                        radius: Math.round(12 * dialog.s)
                        readonly property real light: buttonArea.pressed ? 0.12 : buttonArea.containsMouse ? 0.06 : 0
                        color: modelData.destructive ? Qt.lighter("#c01c28", 1 + light * 2)
                                                     : Qt.rgba(1, 1, 1, 0.1 + light)
                        Accessible.role: Accessible.Button
                        Accessible.name: modelData.text
                        Text {
                            anchors.centerIn: parent
                            color: L.SYSTEM_FG_COLOR
                            font.pixelSize: dialog.screenView.fontPx
                            font.weight: Font.Bold
                            text: parent.modelData.text
                        }
                        MouseArea {
                            id: buttonArea
                            anchors.fill: parent
                            hoverEnabled: true
                            onClicked: parent.index === 0 ? dialog.cancel() : dialog.accept()
                        }
                    }
                }
            }
        }
    }
}
