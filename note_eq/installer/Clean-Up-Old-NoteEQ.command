#!/bin/bash
# Finds every copy of Note EQ on this Mac (plugin folders, Downloads, Desktop, Documents, Applications)
# and moves them to the Trash after you confirm. Run this, then run the NoteEQ installer.
# (The installer also removes old copies from the standard plugin folders by itself.)
HOME_DIR="${HOME}"
TRASH="$HOME_DIR/.Trash"; mkdir -p "$TRASH"
SEARCH=("$HOME_DIR/Library/Audio/Plug-Ins" "/Library/Audio/Plug-Ins" "$HOME_DIR/Downloads" "$HOME_DIR/Desktop" "$HOME_DIR/Documents" "$HOME_DIR/Music" "/Applications" "$HOME_DIR/Applications")

echo "Looking for copies of Note EQ..."
FOUND=()
for d in "${SEARCH[@]}"; do
    [ -d "$d" ] || continue
    while IFS= read -r -d '' f; do FOUND+=("$f"); done < <(find "$d" -maxdepth 7 \( -name "Note EQ*.component" -o -name "Note EQ*.vst3" -o -name "Note EQ*.app" -o -name "NoteEQ*.component" -o -name "NoteEQ*.vst3" \) -prune -print0 2>/dev/null)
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
