#!/bin/sh
# Static lint enforcing the arena-first memory allocation policy.
# Restricts dynamic heap allocations (malloc/calloc/realloc and SDL_* equivalents)
# to explicitly allowlisted boundary files or inline-justified call sites.

set -eu

ALLOWLIST_FILES="
src/util/arena.c
src/util/json.c
src/main.c
src/gfx/canvas.c
src/gfx/text.c
"

is_allowlisted() {
    target="$1"
    for allowed in $ALLOWLIST_FILES; do
        if [ "$target" = "$allowed" ]; then
            return 0
        fi
    done
    return 1
}

checked=0
allowlisted=0
annotated=0
violations=0

FILES=$(find src -type f \( -name '*.c' -o -name '*.h' \) | sort)

for file in $FILES; do
    checked=$((checked + 1))
    if is_allowlisted "$file"; then
        allowlisted=$((allowlisted + 1))
        continue
    fi

    result=$(awk '
    BEGIN {
        in_block = 0
        ann_count = 0
        viol_count = 0
    }
    {
        raw = $0
        has_allow = (raw ~ /\/\*[[:space:]]*allow-alloc:[[:space:]]*[^[:space:]*][^\/]*\*\//)

        # Strip comments and string/char literals while tracking /* ... */ across lines
        line = raw
        code = ""
        i = 1
        n = length(line)
        in_str = 0
        in_chr = 0
        while (i <= n) {
            c = substr(line, i, 1)
            c2 = (i < n) ? substr(line, i, 2) : ""

            if (in_block) {
                if (c2 == "*/") {
                    in_block = 0
                    i += 2
                } else {
                    i++
                }
                continue
            }
            if (in_str) {
                if (c == "\\" && i < n) {
                    i += 2
                } else if (c == "\"") {
                    in_str = 0
                    i++
                } else {
                    i++
                }
                continue
            }
            if (in_chr) {
                if (c == "\\" && i < n) {
                    i += 2
                } else if (c == "\x27") {
                    in_chr = 0
                    i++
                } else {
                    i++
                }
                continue
            }

            if (c2 == "/*") {
                in_block = 1
                i += 2
                continue
            }
            if (c2 == "//") {
                break
            }
            if (c == "\"") {
                in_str = 1
                i++
                continue
            }
            if (c == "\x27") {
                in_chr = 1
                i++
                continue
            }

            code = code c
            i++
        }

        # Check for disallowed allocator calls on word boundaries followed by "("
        rest = code
        matched_fn = ""
        while (match(rest, /(SDL_)?(malloc|calloc|realloc)[[:space:]]*\(/)) {
            start = RSTART
            len = RLENGTH
            prev = (start > 1) ? substr(rest, start - 1, 1) : ""
            if (prev !~ /[A-Za-z0-9_]/) {
                token = substr(rest, start, len)
                sub(/[[:space:]]*\($/, "", token)
                matched_fn = token
                break
            }
            rest = substr(rest, start + len)
        }

        if (matched_fn != "") {
            if (has_allow) {
                ann_count++
            } else {
                viol_count++
                printf "VIOL|%d|%s|%s\n", NR, matched_fn, raw
            }
        }
    }
    END {
        printf "STAT|%d|%d\n", ann_count, viol_count
    }
    ' "$file")

    OLD_IFS="$IFS"
    IFS='
'
    for line in $result; do
        case "$line" in
            VIOL\|*)
                rest="${line#VIOL|}"
                lineno="${rest%%|*}"
                rest="${rest#*|}"
                fn="${rest%%|*}"
                printf '%s:%s: disallowed heap allocation '\''%s(...)'\''\n' "$file" "$lineno" "$fn" >&2
                printf '  Hint: use fixed-capacity buffers or Ui frame arenas (str_arena/data_arena), or annotate justified boundaries with /* allow-alloc: <reason> */\n' >&2
                violations=$((violations + 1))
                ;;
            STAT\|*)
                rest="${line#STAT|}"
                ann="${rest%%|*}"
                annotated=$((annotated + ann))
                ;;
        esac
    done
    IFS="$OLD_IFS"
done

if [ "$violations" -gt 0 ]; then
    printf 'lint_alloc: FAILED (%d violation(s) across %d files)\n' "$violations" "$checked" >&2
    exit 1
fi

printf 'lint_alloc: OK (%d files checked, %d allowlisted, %d inline-annotated)\n' \
    "$checked" "$allowlisted" "$annotated"
