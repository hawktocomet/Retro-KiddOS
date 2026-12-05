#!/bin/sh
# Reserve the shared volume rocker press for KiddOS mute while preserving all
# other controls in an existing per-device RetroArch autoconfig override.
set -eu

SOURCE=${1:?usage: seed-gamepad-profile.sh SOURCE TARGET}
TARGET=${2:?usage: seed-gamepad-profile.sh SOURCE TARGET}

[ -r "$SOURCE" ] || {
    echo "missing release gamepad profile: $SOURCE" >&2
    exit 1
}

mkdir -p "$(dirname "$TARGET")"
if [ ! -e "$TARGET" ] && [ ! -L "$TARGET" ]; then
    temporary="$TARGET.kiddos-new.$$"
    install -m 0644 "$SOURCE" "$temporary"
    mv "$temporary" "$TARGET"
    exit 0
fi

if grep -Fqx 'input_r2_btn = "nul"' "$TARGET" &&
   grep -Fqx 'input_toggle_fast_forward_btn = "nul"' "$TARGET"; then
    exit 0
fi

temporary="$TARGET.kiddos-new.$$"
trap 'unlink "$temporary" 2>/dev/null || true' EXIT HUP INT TERM
awk '
BEGIN { have_r2 = 0; have_fast_forward = 0 }
{
    if ($0 ~ /^[[:space:]]*input_r2_btn[[:space:]]*=/) {
        if (!have_r2) print "input_r2_btn = \"nul\""
        have_r2 = 1
        next
    }
    if ($0 ~ /^[[:space:]]*input_toggle_fast_forward_btn[[:space:]]*=/) {
        if (!have_fast_forward)
            print "input_toggle_fast_forward_btn = \"nul\""
        have_fast_forward = 1
        next
    }
    print
}
END {
    if (!have_r2) print "input_r2_btn = \"nul\""
    if (!have_fast_forward)
        print "input_toggle_fast_forward_btn = \"nul\""
}' "$TARGET" > "$temporary"
chmod 0644 "$temporary"
mv "$temporary" "$TARGET"
trap - EXIT HUP INT TERM
