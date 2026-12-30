#!/usr/bin/env sh
set -eu

cd "$(dirname "$0")/.."

ir_test_bin=${TMPDIR:-/tmp}/bugzero-ir-validation.$$
trap 'rm -f "$ir_test_bin"' EXIT INT TERM
${CC:-cc} ${CFLAGS:--std=c11 -Wall -Wextra -Wpedantic -O2} \
    -I. tests/test-ir-validation.c ast.c eval.c value.c ir.c icg.c opt.c -o "$ir_test_bin"
"$ir_test_bin"

check_output() {
    program=$1
    expected=$2
    actual=$(./bugzero "$program")
    if [ "$actual" != "$expected" ]; then
        printf 'FAIL %s: expected <%s>, got <%s>\n' "$program" "$expected" "$actual" >&2
        exit 1
    fi
    printf 'PASS %s\n' "$program"
}

check_failure() {
    program=$1
    pattern=$2
    output=$(./bugzero "$program" 2>&1) && {
        printf 'FAIL %s: expected a nonzero exit\n' "$program" >&2
        exit 1
    }
    case "$output" in
        *"$pattern"*) printf 'PASS %s (error detected)\n' "$program" ;;
        *) printf 'FAIL %s: expected error containing <%s>, got <%s>\n' "$program" "$pattern" "$output" >&2; exit 1 ;;
    esac
}

check_output examples/counter.bg '55'
check_output examples/branch.bg '1'
check_output examples/arithmetic.bg '13
0'
check_output examples/comments.bg '9'
check_failure examples/divide_by_zero.bg 'division by zero'
check_failure examples/invalid_token.bg 'unexpected character'
check_failure examples/syntax_error.bg 'syntax error'
check_failure examples/undeclared.bg 'not declared'
check_failure examples/duplicate.bg 'already declared'
check_failure examples/integer_overflow.bg 'overflow'
check_failure examples/uninitialized.bg 'not declared'
check_failure examples/integer_out_of_range.bg 'outside the signed 64-bit range'
check_failure examples/unterminated_comment.bg 'unterminated block comment'

tokens=$(./bugzero --tokens examples/tokens.bg)
case "$tokens" in
    *'LET'*'IDENTIFIER'*'answer'*'INTEGER'*'6'*'STAR'*'INTEGER'*'7'*'EOF'*)
        printf 'PASS token stream\n' ;;
    *) printf 'FAIL token stream: %s\n' "$tokens" >&2; exit 1 ;;
esac

set +e
folded=$(./bugzero tests/golden/programs/arithmetic_fold.bg)
folded_status=$?
unfolded=$(./bugzero tests/golden/programs/arithmetic_unfolded.bg)
unfolded_status=$?
set -e
if [ "$folded_status" -ne 0 ] || [ "$unfolded_status" -ne 0 ] \
        || [ "$folded" != "$unfolded" ]; then
    printf 'FAIL folded/unfolded: folded <%s> (exit %s), unfolded <%s> (exit %s)\n' \
        "$folded" "$folded_status" "$unfolded" "$unfolded_status" >&2
    exit 1
fi
printf 'PASS folded output matches unfolded output\n'

ir_unopt=$(./bugzero --dump-ir tests/golden/programs/arithmetic_fold.bg)
case "$ir_unopt" in
    *'t1 = 4 + 2'*'result (slot 0) = t1'*'print result (slot 0)'*)
        printf 'PASS unoptimized IR stream\n' ;;
    *) printf 'FAIL unoptimized IR stream: %s\n' "$ir_unopt" >&2; exit 1 ;;
esac

ir_opt=$(./bugzero --dump-optimized-ir tests/golden/programs/arithmetic_fold.bg)
case "$ir_opt" in
    *'result (slot 0) = 6'*'print result (slot 0)'*)
        printf 'PASS optimized IR stream\n' ;;
    *) printf 'FAIL optimized IR stream: %s\n' "$ir_opt" >&2; exit 1 ;;
esac

bytecode_opt=$(./bugzero --dump-bytecode tests/golden/programs/arithmetic_fold.bg)
bytecode_unopt=$(./bugzero --dump-unoptimized-bytecode tests/golden/programs/arithmetic_fold.bg)
case "$bytecode_opt" in
    *'PUSH            6'*) printf 'PASS optimized bytecode output\n' ;;
    *) printf 'FAIL optimized bytecode output: %s\n' "$bytecode_opt" >&2; exit 1 ;;
esac
case "$bytecode_unopt" in
    *'PUSH            4'*'PUSH            2'*'ADD'*)
        printf 'PASS unoptimized bytecode output\n' ;;
    *) printf 'FAIL unoptimized bytecode output: %s\n' "$bytecode_unopt" >&2; exit 1 ;;
esac

# IR inspection must not execute runtime-failing code, and must reject semantic errors.
./bugzero --dump-ir examples/divide_by_zero.bg > /dev/null
./bugzero --dump-optimized-ir examples/divide_by_zero.bg > /dev/null
./bugzero --dump-unoptimized-bytecode examples/divide_by_zero.bg > /dev/null
printf 'PASS IR inspection does not execute program\n'

if ./bugzero --dump-ir examples/undeclared.bg > /dev/null 2>&1; then
    printf 'FAIL --dump-ir should fail on undeclared variable\n' >&2
    exit 1
fi
printf 'PASS IR inspection rejects semantic errors\n'

sh tests/run-golden.sh

printf 'All Bugzero checks passed.\n'
