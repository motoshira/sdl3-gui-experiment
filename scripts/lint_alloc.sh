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
    function is_ident_char(ch) {
        return (ch ~ /[A-Za-z0-9_]/)
    }
    function is_target_alloc(tok) {
        return (tok == "malloc" || tok == "calloc" || tok == "realloc" ||
                tok == "SDL_malloc" || tok == "SDL_calloc" || tok == "SDL_realloc")
    }
    function flush_ident() {
        if (ident != "") {
            if (is_target_alloc(ident)) {
                pending_fn = ident
                pending_line = ident_line
            } else {
                pending_fn = ""
                pending_line = 0
            }
            ident = ""
            ident_line = 0
        }
    }
    BEGIN {
        in_block = 0
        block_buf = ""
        block_start_line = 0
        in_str = 0
        in_chr = 0
        ident = ""
        ident_line = 0
        pending_fn = ""
        pending_line = 0
        call_n = 0
    }
    {
        line = $0
        n = length(line)
        i = 1
        while (i <= n) {
            c = substr(line, i, 1)
            c2 = (i < n) ? substr(line, i, 2) : ""

            if (in_block) {
                if (c2 == "*/") {
                    if (block_buf ~ /^[[:space:]]*allow-alloc:[[:space:]]*[^[:space:]]/) {
                        allow_line[block_start_line] = 1
                        allow_line[NR] = 1
                    }
                    in_block = 0
                    block_buf = ""
                    i += 2
                } else {
                    block_buf = block_buf c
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
                # Block comments act as whitespace token separators in C.
                flush_ident()
                in_block = 1
                block_buf = ""
                block_start_line = NR
                i += 2
                continue
            }

            if (c2 == "//") {
                flush_ident()
                break
            }

            if (c == "\"") {
                flush_ident()
                pending_fn = ""
                in_str = 1
                i++
                continue
            }

            if (c == "\x27") {
                flush_ident()
                pending_fn = ""
                in_chr = 1
                i++
                continue
            }

            if (is_ident_char(c)) {
                if (ident == "") ident_line = NR
                ident = ident c
                i++
                continue
            }

            flush_ident()

            if (c ~ /[[:space:]]/) {
                i++
                continue
            }

            if (c == "(" && pending_fn != "") {
                call_n++
                call_fn[call_n] = pending_fn
                call_fn_line[call_n] = pending_line
                call_paren_line[call_n] = NR
                pending_fn = ""
                pending_line = 0
                i++
                continue
            }

            pending_fn = ""
            pending_line = 0
            i++
        }
        # End of line separates identifiers while preserving pending_fn across lines.
        flush_ident()
    }
    END {
        ann_count = 0
        viol_count = 0
        for (k = 1; k <= call_n; k++) {
            fl = call_fn_line[k]
            pl = call_paren_line[k]
            if (allow_line[fl] || allow_line[pl]) {
                ann_count++
            } else {
                viol_count++
                printf "VIOL|%d|%s\n", fl, call_fn[k]
            }
        }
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
                fn="${rest#*|}"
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
