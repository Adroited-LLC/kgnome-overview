// SPDX-FileCopyrightText: 2026 Matt Hoffer <matt@adroited.com>
// SPDX-License-Identifier: GPL-2.0-or-later
// App id helpers shared by the views. The views key apps by the desktop id
// without ".desktop" (like KWin's Window.desktopFileName); KDE's favourites
// and the backends use the full storage id, sometimes with "applications:".
.pragma library

// "applications:org.kde.kate.desktop" -> "org.kde.kate"
function bare(id) {
    var s = String(id || "");
    if (s.indexOf("applications:") === 0) {
        s = s.substring(13);
    }
    return s.endsWith(".desktop") ? s.slice(0, -8) : s;
}

// "org.kde.kate" -> "org.kde.kate.desktop"
function withDesktop(id) {
    var s = bare(id);
    return s.length > 0 ? s + ".desktop" : "";
}
