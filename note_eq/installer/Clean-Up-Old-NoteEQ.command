#!/bin/bash
# Finds every old copy of Note EQ on this Mac - plugin bundles (.component / .vst3 / .app) anywhere in the
# usual places, plus old downloaded builds (NoteEQ-AU.zip, NoteEQ-VST3.zip, NoteEQ-Standalone.zip,
# NoteEQ-macOS-... zips and folders) in Downloads/Desktop/Documents/Music - and moves them to the Trash
# after you confirm. Run this, then run the NoteEQ installer.
# It never touches: this installer folder, your source code (note_eq / eurorack folders), other plugins.
HOME_DIR="${HOME}"
TRASH="$HOME_DIR/.Trash"; mkdir -p "$TRASH"
SEARCH=("$HOME_DIR/Library/Audio/Plug-Ins" "/Library/Audio/Plug-Ins" "$HOME_DIR/Downloads" "$HOME_DIR/Desktop" "$HOME_DIR/Documents" "$HOME_DIR/Music" "/Applications" "$HOME_DIR/Applications")

SELF="$(cd "$(dirname "$0")" && pwd -P)"
# protected = this folder, anything inside it, or any folder that contains it
is_protected() { case "$SELF/" in "$1"/*) return 0;; esac; case "$1/" in "$SELF"/*) return 0;; esac; return 1; }

echo "Looking for copies of Note EQ..."
FOUND=()
for d in "${SEARCH[@]}"; do
    [ -d "$d" ] || continue
    while IFS= read -r -d '' f; do is_protected "$f" || FOUND+=("$f"); done < <(find "$d" -maxdepth 7 \( -name "Note EQ*.component" -o -name "Note EQ*.vst3" -o -name "Note EQ*.app" -o -name "NoteEQ*.component" -o -name "NoteEQ*.vst3" \) -prune -print0 2>/dev/null)
done
# old downloaded builds (the new installer is named NoteEQ-<version>-macOS and is left alone)
for d in "$HOME_DIR/Downloads" "$HOME_DIR/Desktop" "$HOME_DIR/Documents" "$HOME_DIR/Music"; do
    [ -d "$d" ] || continue
    while IFS= read -r -d '' f; do is_protected "$f" || FOUND+=("$f"); done < <(find "$d" -maxdepth 4 \( -name "NoteEQ-AU*" -o -name "NoteEQ-VST3*" -o -name "NoteEQ-Standalone*" -o -name "NoteEQ-macOS*" \) -prune -print0 2>/dev/null)
done
if [ ${#FOUND[@]} -eq 0 ]; then echo "Nothing found - already tidy."; exit 0; fi

echo; echo "Found ${#FOUND[@]} item(s):"
for f in "${FOUND[@]}"; do printf '  %s   (modified %s)\n' "$f" "$(stat -f '%Sm' -t '%Y-%m-%d %H:%M' "$f" 2>/dev/null || stat -c '%y' "$f" | cut -c1-16)"; done
echo
if [ "${NOTEEQ_YES:-}" = "1" ]; then ans=y; else read -r -p "Move all of these to the Trash? [y/N] " ans; fi
case "$ans" in y|Y|yes) ;; *) echo "Nothing changed."; exit 0;; esac

stamp="$(date +%H%M%S)"
for f in "${FOUND[@]}"; do
    dest="$TRASH/$(basename "$f") $stamp"
    if mv "$f" "$dest" 2>/dev/null || sudo mv "$f" "$dest"; then echo "trashed: $f"; else echo "COULD NOT MOVE: $f"; fi
done
echo; echo "Done. Now run the Note EQ installer, then restart Logic."
