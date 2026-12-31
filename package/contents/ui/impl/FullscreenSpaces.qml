// SPDX-FileCopyrightText: 2026 Matt Hoffer <matt@adroited.com>
// SPDX-License-Identifier: GPL-2.0-or-later
// macOS-style fullscreen spaces: when FullscreenToNewDesktop is enabled,
// entering fullscreen or maximizing a normal window moves it to a new virtual
// desktop created right after its current desktop. Maximized windows are
// promoted to true fullscreen. Leaving fullscreen (or resizing/tiling out of
// it) moves the window back to its original desktop and removes the temporary
// space; closing the window switches back and removes the empty space.
import QtQuick
import org.kde.kwin as KWinComponents

QtObject {
    id: fs

    property bool enabled: false
    property QtObject dyn: null

    readonly property int maximizeFull: 3          // KWin::MaximizeFull (V=1 | H=2)
    readonly property int startupGraceMs: 2000     // don't rearrange existing windows on reload
    readonly property int pendingTimeoutMs: 1500   // Wayland async commit safety net
    readonly property int cooldownMs: 500          // avoid bounce-back right after leaving

    property double loadedAt: Date.now()
    // internalId -> { window, origDesktopId, spaceDesktopId, createdSpace,
    //                 promotedFromMaximize, pendingFullScreen, pendingUntil, moving }
    property var tracked: ({})
    // internalId -> { window, onFullScreen, onMaximized, onTile, onDesktops, onMoveResizeDone }
    property var watched: ({})
    // internalId -> ms timestamp until which re-entry is ignored
    property var cooldown: ({})

    onEnabledChanged: {
        console.info("kgnome-overview: fullscreen spaces", enabled ? "on" : "off");
        if (!enabled) {
            tracked = {};
            cooldown = {};
        }
    }

    function winKey(w) {
        return w ? String(w.internalId) : "";
    }

    function eligible(w) {
        return w && !w.deleted && w.normalWindow && !w.specialWindow
            && !w.dialog && !w.splash && !w.utility && !w.dock
            && !w.desktopWindow && !w.popupWindow
            && !w.onAllDesktops && !w.skipTaskbar
            && w.desktops && w.desktops.length === 1;
    }

    function desktopById(id) {
        if (!id) {
            return null;
        }
        const ds = KWinComponents.Workspace.desktops;
        for (let i = 0; i < ds.length; ++i) {
            if (String(ds[i].id) === String(id)) {
                return ds[i];
            }
        }
        return null;
    }

    function allWindows() {
        const list = KWinComponents.Workspace.windows;
        const out = [];
        for (let i = 0; i < list.length; ++i) {
            out.push(list[i]);
        }
        return out;
    }

    function otherWindowsOn(desktop, excludeWindow) {
        let count = 0;
        const wins = allWindows();
        for (let i = 0; i < wins.length; ++i) {
            const o = wins[i];
            if (o === excludeWindow || !o || o.deleted) {
                continue;
            }
            const counts = dyn
                ? dyn.counts(o)
                : (!o.onAllDesktops && !o.dock && !o.desktopWindow
                   && !o.popupWindow && !o.notification && !o.onScreenDisplay);
            if (counts && o.desktops && o.desktops.indexOf(desktop) >= 0) {
                count++;
            }
        }
        return count;
    }

    function insertSpaceAfter(desktop) {
        const ws = KWinComponents.Workspace;
        const ds = ws.desktops;
        const idx = ds.indexOf(desktop);
        const pos = idx >= 0 ? idx + 1 : ds.length;
        if (dyn) {
            return dyn.insertDesktop(pos);
        }
        ws.createDesktop(pos, "");
        return ws.desktops[pos] || null;
    }

    function removeSpace(desktop) {
        if (!desktop) {
            return false;
        }
        if (dyn) {
            return dyn.removeDesktop(desktop);
        }
        const ws = KWinComponents.Workspace;
        if (ws.desktops.length > 1) {
            ws.removeDesktop(desktop);
            return true;
        }
        return false;
    }

    function enterSpace(w, fromMaximize) {
        if (!enabled || !eligible(w) || w.move || w.resize) {
            return;
        }
        const k = winKey(w);
        if (!k || tracked[k] || (cooldown[k] || 0) > Date.now()) {
            return;
        }
        const origDesktop = w.desktops[0];
        if (!origDesktop) {
            return;
        }
        const needSpace = otherWindowsOn(origDesktop, w) > 0;
        const spaceDesktop = needSpace ? insertSpaceAfter(origDesktop) : origDesktop;
        if (!spaceDesktop) {
            return;
        }
        const promote = fromMaximize && !w.fullScreen && w.fullScreenable;
        // Record entry before calling setMaximize/fullScreen: X11 emits their
        // change signals synchronously.
        const entry = {
            window: w,
            origDesktopId: needSpace ? String(origDesktop.id) : "",
            spaceDesktopId: String(spaceDesktop.id),
            createdSpace: needSpace,
            promotedFromMaximize: promote,
            pendingFullScreen: promote,
            pendingUntil: promote ? Date.now() + pendingTimeoutMs : 0,
            moving: true,
        };
        tracked[k] = entry;

        if (promote) {
            // Unmaximize first so KWin saves the unmaximized geometry as the
            // fullscreen restore rect instead of the maximized size.
            w.setMaximize(false, false);
            w.fullScreen = true;
            if (w.fullScreen) {
                entry.pendingFullScreen = false;
                entry.pendingUntil = 0;
            } else {
                pendingTimer.restart();
            }
        }
        if (needSpace) {
            w.desktops = [spaceDesktop];
            KWinComponents.Workspace.currentDesktop = spaceDesktop;
            KWinComponents.Workspace.activeWindow = w;
        }
        entry.moving = false;
        console.info("kgnome-overview: fullscreen space enter",
                     w.resourceClass || w.caption,
                     needSpace ? "-> " + spaceDesktop.name : "(in place)");
    }

    function leaveSpace(w, closed) {
        const k = winKey(w);
        const entry = tracked[k];
        if (!entry) {
            return;
        }
        delete tracked[k];
        if (!closed) {
            cooldown[k] = Date.now() + cooldownMs;
        }
        const ws = KWinComponents.Workspace;
        const ds = ws.desktops;
        const spaceDesktop = desktopById(entry.spaceDesktopId);

        let target = desktopById(entry.origDesktopId);
        if (target === spaceDesktop) {
            target = null;
        }
        if (!target && spaceDesktop) {
            const idx = ds.indexOf(spaceDesktop);
            if (idx > 0) {
                target = ds[idx - 1];
            } else if (entry.createdSpace && ds.length > 1) {
                target = ds[idx + 1];
            }
        }

        if (!closed && w && !w.deleted) {
            if (entry.createdSpace && target) {
                entry.moving = true;
                w.desktops = [target];
                if (ws.currentDesktop === spaceDesktop) {
                    ws.currentDesktop = target;
                    ws.activeWindow = w;
                }
            }
            if (entry.createdSpace && spaceDesktop && otherWindowsOn(spaceDesktop, w) === 0) {
                removeSpace(spaceDesktop);
            }
        } else if (spaceDesktop && otherWindowsOn(spaceDesktop, w) === 0) {
            // On close, also clean up a sole fullscreen app on Desktop 2+
            // (Desktop 1 itself is never removed).
            const idx = ds.indexOf(spaceDesktop);
            if (entry.createdSpace || idx > 0) {
                if (ws.currentDesktop === spaceDesktop && target) {
                    ws.currentDesktop = target;
                }
                if (target) {
                    removeSpace(spaceDesktop);
                }
            }
        }
        console.info("kgnome-overview: fullscreen space leave",
                     w ? (w.resourceClass || w.caption) : k,
                     closed ? "(closed)" : (target ? "-> " + target.name : ""));
    }

    function onWindowFullScreen(w) {
        const k = winKey(w);
        const entry = tracked[k];
        if (w.fullScreen) {
            if (entry) {
                entry.pendingFullScreen = false;
                entry.pendingUntil = 0;
            } else if (enabled) {
                enterSpace(w, false);
            }
        } else if (entry && !entry.pendingFullScreen) {
            if (w.maximizeMode === maximizeFull && entry.promotedFromMaximize) {
                w.setMaximize(false, false);
            }
            leaveSpace(w, false);
        }
    }

    function onWindowMaximized(w) {
        const k = winKey(w);
        const entry = tracked[k];
        if (entry) {
            if (entry.pendingFullScreen) {
                // Waiting for Wayland fullscreen commit after setMaximize(false, false).
                return;
            }
            if (!w.fullScreen && w.maximizeMode !== maximizeFull) {
                leaveSpace(w, false);
            }
            return;
        }
        if (enabled && !w.fullScreen && !w.tile && w.maximizeMode === maximizeFull) {
            enterSpace(w, true);
        }
    }

    function onWindowTile(w) {
        const entry = tracked[winKey(w)];
        if (entry && !entry.pendingFullScreen && w.tile) {
            if (w.fullScreen) {
                w.fullScreen = false;
            } else {
                leaveSpace(w, false);
            }
        }
    }

    function onWindowMoveResizeDone(w) {
        const entry = tracked[winKey(w)];
        if (entry && !entry.pendingFullScreen && !w.fullScreen && w.maximizeMode !== maximizeFull) {
            leaveSpace(w, false);
        }
    }

    function onWindowDesktops(w) {
        const k = winKey(w);
        const entry = tracked[k];
        if (!entry || entry.moving) {
            return;
        }
        const onSpace = !w.onAllDesktops && w.desktops
            && w.desktops.map(d => String(d.id)).indexOf(entry.spaceDesktopId) >= 0;
        if (!onSpace) {
            // User moved the window manually; stop tracking it.
            delete tracked[k];
        }
    }

    function watch(w) {
        const k = winKey(w);
        if (!w || !k || watched[k]) {
            return;
        }
        const h = {
            window: w,
            onFullScreen: function() { fs.onWindowFullScreen(w); },
            onMaximized: function() { fs.onWindowMaximized(w); },
            onTile: function() { fs.onWindowTile(w); },
            onDesktops: function() { fs.onWindowDesktops(w); },
            onMoveResizeDone: function() { fs.onWindowMoveResizeDone(w); },
        };
        if (w.fullScreenChanged) w.fullScreenChanged.connect(h.onFullScreen);
        if (w.maximizedChanged) w.maximizedChanged.connect(h.onMaximized);
        if (w.tileChanged) w.tileChanged.connect(h.onTile);
        if (w.desktopsChanged) w.desktopsChanged.connect(h.onDesktops);
        if (w.interactiveMoveResizeFinished) w.interactiveMoveResizeFinished.connect(h.onMoveResizeDone);
        watched[k] = h;
    }

    function unwatch(w) {
        const k = winKey(w);
        const h = watched[k];
        if (!h) {
            return;
        }
        delete watched[k];
        const win = h.window;
        if (!win) {
            return;
        }
        try {
            if (win.fullScreenChanged) win.fullScreenChanged.disconnect(h.onFullScreen);
            if (win.maximizedChanged) win.maximizedChanged.disconnect(h.onMaximized);
            if (win.tileChanged) win.tileChanged.disconnect(h.onTile);
            if (win.desktopsChanged) win.desktopsChanged.disconnect(h.onDesktops);
            if (win.interactiveMoveResizeFinished) win.interactiveMoveResizeFinished.disconnect(h.onMoveResizeDone);
        } catch (e) {
            // window object may already be torn down
        }
    }

    property Connections _workspace: Connections {
        target: KWinComponents.Workspace
        function onWindowAdded(w) {
            fs.watch(w);
            if (fs.enabled && Date.now() - fs.loadedAt >= fs.startupGraceMs) {
                Qt.callLater(() => {
                    if (!w || w.deleted || !fs.enabled) {
                        return;
                    }
                    if (w.fullScreen) {
                        fs.enterSpace(w, false);
                    } else if (!w.tile && w.maximizeMode === fs.maximizeFull) {
                        fs.enterSpace(w, true);
                    }
                });
            }
        }
        function onWindowRemoved(w) {
            fs.leaveSpace(w, true);
            fs.unwatch(w);
            delete fs.cooldown[fs.winKey(w)];
        }
    }

    property Timer pendingTimer: Timer {
        id: pendingTimer
        interval: fs.pendingTimeoutMs
        onTriggered: {
            const now = Date.now();
            let reschedule = false;
            for (const k in fs.tracked) {
                const entry = fs.tracked[k];
                if (!entry.pendingFullScreen) {
                    continue;
                }
                if (now >= entry.pendingUntil) {
                    entry.pendingFullScreen = false;
                    const win = entry.window;
                    if (win && !win.deleted && !win.fullScreen && win.maximizeMode !== fs.maximizeFull) {
                        fs.leaveSpace(win, false);
                    }
                } else {
                    reschedule = true;
                }
            }
            if (reschedule) {
                pendingTimer.restart();
            }
        }
    }

    Component.onCompleted: {
        const wins = allWindows();
        for (let i = 0; i < wins.length; ++i) {
            watch(wins[i]);
        }
        console.info("kgnome-overview: fullscreen spaces", enabled ? "on" : "off");
    }

    Component.onDestruction: {
        const keys = Object.keys(watched);
        for (let i = 0; i < keys.length; ++i) {
            unwatch(watched[keys[i]].window);
        }
    }
}
