#!/usr/bin/env sh
# Compare Bugzero output byte-for-byte against tests/golden/expected.
# Run from anywhere; paths are resolved relative to this script.
set -eu

cd "$(dirname "$0")/.."

cases=tests/golden/cases.txt
expected=tests/golden/expected
tmp=${TMPDIR:-/tmp}/bugzero-golden.$$
trap 'rm -rf "$tmp"' EXIT INT TERM

mkdir -p "$tmp"

failures=0
cases_seen=0

while IFS='|' read -r name mode source stdin_path || [ -n "$name" ]; do
    case "$name" in
        ''|'#'*) continue ;;
    esac
    cases_seen=$((cases_seen + 1))

    case "$mode" in
        run) set -- "$source" ;;
        tokens) set -- --tokens "$source" ;;
        bytecode) set -- --dump-bytecode "$source" ;;
        bytecode-unopt) set -- --dump-unoptimized-bytecode "$source" ;;
        ast) set -- --dump-ast "$source" ;;
        ir) set -- --dump-ir "$source" ;;
        opt-ir) set -- --dump-optimized-ir "$source" ;;
        *)
            printf 'FAIL %s: unknown mode <%s>\n' "$name" "$mode" >&2
            failures=$((failures + 1))
            continue
            ;;
    esac

    if [ -n "$stdin_path" ] && [ ! -f "$stdin_path" ]; then
        printf 'FAIL %s: missing stdin file %s\n' "$name" "$stdin_path" >&2
        failures=$((failures + 1))
        continue
    fi

    set +e
    if [ -n "$stdin_path" ]; then
        ./bugzero "$@" < "$stdin_path" > "$tmp/$name.stdout" 2> "$tmp/$name.stderr"
    else
        ./bugzero "$@" > "$tmp/$name.stdout" 2> "$tmp/$name.stderr"
    fi
    status=$?
    set -e

    ok=1
    for stream in stdout stderr; do
        if [ ! -f "$expected/$name.$stream" ]; then
            printf 'FAIL %s: missing %s\n' "$name" "$expected/$name.$stream" >&2
            ok=0
        elif ! cmp -s "$tmp/$name.$stream" "$expected/$name.$stream"; then
            printf 'FAIL %s: %s differs\n' "$name" "$stream" >&2
            diff -u "$expected/$name.$stream" "$tmp/$name.$stream" >&2 || true
            ok=0
        fi
    done

    if [ ! -f "$expected/$name.exit" ]; then
        printf 'FAIL %s: missing %s\n' "$name" "$expected/$name.exit" >&2
        ok=0
    else
        expected_status=$(cat "$expected/$name.exit")
        if [ "$status" -ne "$expected_status" ]; then
            printf 'FAIL %s: expected exit %s, got %s\n' \
                "$name" "$expected_status" "$status" >&2
            ok=0
        fi
    fi

    if [ "$ok" -eq 1 ]; then
        printf 'PASS %s\n' "$name"
    else
        failures=$((failures + 1))
    fi
done < "$cases"

if [ "$cases_seen" -eq 0 ]; then
    printf 'FAIL: no golden cases found in %s\n' "$cases" >&2
    exit 1
fi

if [ "$failures" -ne 0 ]; then
    printf '%s golden check(s) failed.\n' "$failures" >&2
    exit 1
fi

printf 'All golden checks passed.\n'
