#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Matt Hoffer <matt@adroited.com>
# SPDX-License-Identifier: GPL-2.0-or-later
# Remove everything install.sh put in place (user-local only).
set -euo pipefail

PREFIX="${PREFIX:-$HOME/.local}"
EFFECT_ID=kgnomeoverview
QDBUS=$(command -v qdbus6 || command -v qdbus-qt6 || command -v qdbus || ls /usr/lib*/qt6/bin/qdbus /usr/lib/*/qt6/bin/qdbus 2>/dev/null | head -n1 || true)

if [[ -n "$QDBUS" ]] && "$QDBUS" org.kde.KWin /Effects >/dev/null 2>&1; then
    if [[ "$("$QDBUS" org.kde.KWin /Effects isEffectLoaded "$EFFECT_ID")" == "true" ]]; then
        echo ">> Unloading effect"
        "$QDBUS" org.kde.KWin /Effects unloadEffect "$EFFECT_ID" >/dev/null || true
    fi
fi
# Meta alone: if make-default moved it to our cycle action, hand it back to
# plasmashell's launcher so it isn't left doing nothing
GA=(gdbus call --session --dest org.kde.kglobalaccel --object-path /kglobalaccel)
CYCLE="['kwin','Cycle GNOME Overview','KWin','Cycle GNOME Overview (window picker, app grid, close)']"
if "${GA[@]}" --method org.kde.KGlobalAccel.shortcutKeys "$CYCLE" 2>/dev/null | grep -q '16777250'; then
    echo ">> Meta key back to the application launcher"
    "${GA[@]}" --method org.kde.KGlobalAccel.setForeignShortcutKeys "$CYCLE" "@a(ai) []" >/dev/null || true
    "${GA[@]}" --method org.kde.KGlobalAccel.setForeignShortcutKeys \
        "['plasmashell','activate application launcher','plasmashell','Activate Application Launcher']" \
        "[([16777250, 0, 0, 0],), ([150994992, 0, 0, 0],)]" >/dev/null || true
fi
if kreadconfig6 --file kwinrc --group ModifierOnlyShortcuts --key Meta | grep -q "GNOME Overview"; then
    kwriteconfig6 --file kwinrc --group ModifierOnlyShortcuts --key Meta --delete || true   # 0.1.0 leftover
fi
kwriteconfig6 --file kwinrc --group Plugins --key "${EFFECT_ID}Enabled" --delete || true
kwriteconfig6 --file kwinrc --group "Effect-$EFFECT_ID" --key ImplDir --delete || true

WAYLAND_LINK="${XDG_DATA_HOME:-$HOME/.local/share}/kwin-wayland/effects/$EFFECT_ID"
if [[ -L "$WAYLAND_LINK" ]]; then
    rm -f "$WAYLAND_LINK"
fi

echo ">> Removing the system menu"
"$(dirname "$(readlink -f "$0")")/scripts/system-menu.sh" remove || true
kpackagetool6 --type Plasma/Applet --remove org.kgnome.systemsheet 2>/dev/null || true

echo ">> Removing effect package"
kpackagetool6 --type KWin/Effect --remove "$EFFECT_ID" 2>/dev/null || true

# The panel launcher: if Show Apps is still on a panel, put Kickoff back in
# its place first (same swap as scripts/restore-defaults.sh), otherwise the
# panel is left with a broken applet
APPLETSRC="${XDG_CONFIG_HOME:-$HOME/.config}/plasma-org.kde.plasma.desktop-appletsrc"
REMOVE_LAUNCHER=1
if [[ -f "$APPLETSRC" ]] && grep -qxE 'plugin=org\.kgnome\.overview\.(showapps|launcher)' "$APPLETSRC"; then
    echo ">> Panel: Show Apps -> Kickoff"
    if [[ -n "$QDBUS" ]] && "$QDBUS" org.kde.plasmashell /PlasmaShell org.kde.PlasmaShell.evaluateScript '
for (const p of panels()) {
    for (const w of p.widgets("org.kgnome.overview.showapps").concat(p.widgets("org.kgnome.overview.launcher"))) {
        const i = w.index;
        w.remove();
        const k = p.addWidget("org.kde.plasma.kickoff");
        k.index = i;
        print("re-added Kickoff " + k.id + " at " + i);
    }
}' | sed 's/^/   /'; then
        :
    else
        REMOVE_LAUNCHER=0
        echo "   WARNING: Show Apps is still on a panel and plasmashell could not be scripted" >&2
        echo "   (no qdbus, or plasmashell not running). Kept the plasmoid so the panel" >&2
        echo "   isn't left with a broken applet: run scripts/restore-defaults.sh (or" >&2
        echo "   replace it by hand), then ./uninstall.sh again." >&2
    fi
fi
if [[ $REMOVE_LAUNCHER == 1 ]]; then
    kpackagetool6 --type Plasma/Applet --remove org.kgnome.overview.showapps 2>/dev/null || true
    # pre-1.1 id of the same plasmoid
    kpackagetool6 --type Plasma/Applet --remove org.kgnome.overview.launcher 2>/dev/null || true
fi

echo ">> Removing QML module"
for libdir in lib64 lib; do
    d="$PREFIX/$libdir/qml/org/kgnome/overview"
    if [[ -d "$d" ]]; then
        # Only the files we install.
        rm -f "$d"/libkgnomeoverviewplugin.so "$d"/qmldir "$d"/kgnomeoverviewplugin.qmltypes "$d"/kde-qmlmodule.version
        rmdir "$d" "$(dirname "$d")" 2>/dev/null || true
    fi
done

echo ">> Removing helper"
for d in "$PREFIX"/libexec "$PREFIX"/lib*/libexec; do
    if [[ -e "$d/kgnome-overview-uninstall" ]]; then
        rm -f "$d/kgnome-overview-uninstall"
        rmdir "$d" 2>/dev/null || true
    fi
done

echo ">> Removing env script"
rm -f "$HOME/.config/plasma-workspace/env/kgnome-overview.sh"

if [[ -n "$QDBUS" ]]; then
    "$QDBUS" org.kde.KWin /KWin reconfigure >/dev/null 2>&1 || true
fi
echo "Done. The global shortcuts stay listed in System Settings > Shortcuts > KWin until removed there; log out/in to drop the plugin from KWin's memory."
