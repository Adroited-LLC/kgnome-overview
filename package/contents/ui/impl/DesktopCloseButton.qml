// SPDX-FileCopyrightText: 2026 Matt Hoffer <matt@adroited.com>
// SPDX-License-Identifier: GPL-2.0-or-later
// Hover "x" on workspace thumbnails, side peeks and the app grid's strip:
// closes the desktop. Not in GNOME (its workspaces only go away when empty);
// windows are never closed, DynamicWorkspaces.closeDesktop moves them to the
// neighbouring desktop. Hidden when the desktop can't be closed (the last one,
// or the trailing empty one with dynamic workspaces). Looks like GNOME's
// .window-close button.
import QtQuick
import org.kde.kirigami as Kirigami

Rectangle {
    id: button

    required property QtObject effect
    required property QtObject desktop
    property bool shown: false
    property real size: 22

    Accessible.role: Accessible.Button
    Accessible.name: "Close workspace"

    readonly property QtObject dyn: effect ? effect.dyn : null
    // updated imperatively: canClose() reads window lists that have no
    // change signals (a binding would warn about non-bindable properties).
    // Only while it can be seen: every window change bumps dyn.revision, for
    // every button on every screen; showing it updates it anyway.
    property bool closable: false
    function updateClosable() {
        closable = dyn !== null && effect.desktopCount > 1 && dyn.canClose(desktop);
    }
    onDesktopChanged: updateClosable()
    onShownChanged: if (shown) updateClosable()
    Component.onCompleted: updateClosable()
    Connections {
        target: button.dyn
        function onRevisionChanged() {
            if (button.shown || closeArea.containsMouse) {
                button.updateClosable();
            }
        }
    }

    width: size
    height: size
    radius: size / 2
    color: closeArea.containsMouse ? "#5a5a5f" : "#45454a"
    border.width: Math.max(1, Math.round(size / 22))
    border.color: Qt.rgba(1, 1, 1, 0.12)
    opacity: (shown || closeArea.containsMouse) && closable ? 1 : 0
    visible: opacity > 0
    Behavior on opacity { NumberAnimation { duration: 200 } }

    Kirigami.Icon {
        anchors.centerIn: parent
        width: Math.round(button.size * 0.55)
        height: width
        source: "window-close-symbolic"
        color: "white"
        isMask: true
    }
    MouseArea {
        id: closeArea
        anchors.fill: parent
        hoverEnabled: true
        onClicked: button.dyn.closeDesktop(button.desktop)
    }
}
