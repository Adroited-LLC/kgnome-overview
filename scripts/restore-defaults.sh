#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Matt Hoffer <matt@adroited.com>
# SPDX-License-Identifier: GPL-2.0-or-later
# Undo scripts/make-default.sh: put back the config files saved in
# ${XDG_STATE_HOME:-~/.local/state}/kgnome-overview/backup/<timestamp>/ (or the
# legacy backup/<timestamp>/ in this checkout) and make KWin and plasmashell
# pick them up without logging out. By default the oldest backup, i.e. the
# state before the first make-default run; it replaces the whole files, so
# later unrelated changes to them are lost too. The script lists the files and
# asks first (in a terminal), and saves the current files as
# pre-restore-<timestamp> so the restore itself can be undone.
#   scripts/restore-defaults.sh                   restore the oldest backup
#   scripts/restore-defaults.sh <timestamp>       restore that backup
#   scripts/restore-defaults.sh pre-restore-<ts>  undo a restore
#   scripts/restore-defaults.sh --yes [...]       don't ask
#   RESTORE_STATSRC=1 scripts/restore-defaults.sh also restore the favourites order
set -euo pipefail
cd "$(dirname "$(readlink -f "$0")")/.."
QDBUS=$(command -v qdbus6 || command -v qdbus-qt6 || command -v qdbus || ls /usr/lib*/qt6/bin/qdbus /usr/lib/*/qt6/bin/qdbus 2>/dev/null | head -n1 || true)
[[ -n "$QDBUS" ]] || { echo "qdbus (Qt 6 tools) not found; install it and run again" >&2; exit 1; }
CFG="${XDG_CONFIG_HOME:-$HOME/.config}"
BACKUP_ROOT="${XDG_STATE_HOME:-$HOME/.local/state}/kgnome-overview/backup"
LEGACY_ROOT="$PWD/backup"   # older versions kept backups in the checkout

YES=0
TS=
for arg in "$@"; do
    case "$arg" in
        -y|--yes) YES=1 ;;
        -h|--help) sed -n '4,16p' "$0" | sed 's/^# \{0,1\}//'; exit 0 ;;
        -*) echo "unknown option: $arg (see --help)" >&2; exit 2 ;;
        *) TS=$arg ;;
    esac
done

if [[ -z "$TS" ]]; then
    # oldest make-default backup in either place (install.sh's *-install and
    # our own pre-restore-* backups are not the pre-kgnome state)
    TS=$( { ls -1 "$BACKUP_ROOT" "$LEGACY_ROOT" 2>/dev/null || true; } \
          | grep -E '^[0-9]{8}-[0-9]{6}' | grep -v -- '-install$' | sort | head -n1 || true)
    if [[ -z "$TS" ]]; then
        echo "No backups found in $BACKUP_ROOT or $LEGACY_ROOT" >&2
        echo "(scripts/make-default.sh writes one before changing anything)" >&2
        exit 1
    fi
fi
if [[ -d "$BACKUP_ROOT/$TS" ]]; then
    SRC="$BACKUP_ROOT/$TS"
elif [[ -d "$LEGACY_ROOT/$TS" ]]; then
    SRC="$LEGACY_ROOT/$TS"
else
    echo "No backup $TS in $BACKUP_ROOT or $LEGACY_ROOT" >&2
    exit 1
fi

FILES=(kwinrc kglobalshortcutsrc kactivitymanagerdrc plasmashellrc plasma-org.kde.plasma.desktop-appletsrc)
# kactivitymanagerd-statsrc holds the favourites order; only restore it on request
if [[ "${RESTORE_STATSRC:-0}" == 1 ]]; then
    FILES+=(kactivitymanagerd-statsrc)
fi
RESTORE=()
for f in "${FILES[@]}"; do
    if [[ -f "$SRC/$f" ]]; then
        RESTORE+=("$f")
    fi
done
if (( ! ${#RESTORE[@]} )); then
    echo "Backup $SRC contains none of the config files" >&2
    exit 1
fi

echo ">> Restoring from $SRC"
echo "   These files in $CFG will be replaced by the backed-up copies"
echo "   (any change made to them since $TS is lost):"
printf '     %s\n' "${RESTORE[@]}"
if [[ $YES == 0 && -t 0 ]]; then
    read -r -p "Continue? [y/N] " answer
    [[ $answer == [yY]* ]] || { echo "Nothing changed."; exit 0; }
fi

# Save the current files first so the restore can be undone
UNDO="$BACKUP_ROOT/pre-restore-$(date +%Y%m%d-%H%M%S)"
mkdir -p "$UNDO"
for f in "${RESTORE[@]}" kactivitymanagerd-statsrc; do
    if [[ -f "$CFG/$f" ]]; then
        cp -p "$CFG/$f" "$UNDO/"
    fi
done
echo "   current files saved to $UNDO (undo: scripts/restore-defaults.sh $(basename "$UNDO"))"

# The System Menu came with the launcher; Kickoff has Log Out again
scripts/system-menu.sh remove || true

# The panel: re-create Kickoff where the launcher sits, so plasmashell does
# not have to be restarted. (The appletsrc copy below is the full record and
# wins at the next plasmashell start.)
"$QDBUS" org.kde.plasmashell /PlasmaShell org.kde.PlasmaShell.evaluateScript '
for (const p of panels()) {
    for (const w of p.widgets("org.kgnome.overview.showapps").concat(p.widgets("org.kgnome.overview.launcher"))) {
        const i = w.index;
        w.remove();
        const k = p.addWidget("org.kde.plasma.kickoff");
        k.index = i;
        print("re-added Kickoff " + k.id + " at " + i);
    }
}' || echo "   (plasmashell scripting failed; the appletsrc restore applies at next login)"

for f in "${RESTORE[@]}"; do
    cp -p "$SRC/$f" "$CFG/$f"
    echo "   $f"
done

# live shortcut registry (kglobalaccel lives in KWin): Meta+W back to the
# built-in Overview, ours back to Meta+O only, Meta back to the launcher
keys() {
    gdbus call --session --dest org.kde.kglobalaccel --object-path /kglobalaccel \
        --method org.kde.KGlobalAccel.setForeignShortcutKeys "['kwin','$1','KWin','$2']" "$3" >/dev/null || true
}
keys "Toggle GNOME Overview" "Toggle GNOME Overview" "[([268435535, 0, 0, 0],)]"
keys "Overview" "Toggle Overview" "[([268435543, 0, 0, 0],)]"
# Meta alone back to plasmashell's launcher (Meta, Alt+F1), off our cycle
keys "Cycle GNOME Overview" "Cycle GNOME Overview (window picker, app grid, close)" "@a(ai) []"
gdbus call --session --dest org.kde.kglobalaccel --object-path /kglobalaccel \
    --method org.kde.KGlobalAccel.setForeignShortcutKeys \
    "['plasmashell','activate application launcher','plasmashell','Activate Application Launcher']" \
    "[([16777250, 0, 0, 0],), ([150994992, 0, 0, 0],)]" >/dev/null || true

"$QDBUS" org.kde.KWin /KWin reconfigure >/dev/null
"$QDBUS" org.kde.KWin /Effects loadEffect overview >/dev/null || true
echo "   overview loaded: $("$QDBUS" org.kde.KWin /Effects isEffectLoaded overview)"
cat <<MSG
Done. KWin settings (Meta key, edges, effects, Meta+W) are live again. The
exact panel layout is fully back after the next login (the panel already has
Kickoff again if the script above ran).
MSG
