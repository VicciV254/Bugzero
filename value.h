#ifndef BUGZERO_VALUE_H
#define BUGZERO_VALUE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define BUGZERO_STRING_RUNTIME_MAX 65536

typedef enum ValueTag {
    VALUE_UNINIT = 0,
    VALUE_INT,
    VALUE_STRING
} ValueTag;

typedef struct HeapString {
    size_t refs;
    size_t length;
    char data[];
} HeapString;

typedef struct Value {
    ValueTag tag;
    union {
        int64_t integer;
        HeapString *string;
    } as;
} Value;

Value value_uninit(void);
Value value_int(int64_t integer);
Value value_string_take(HeapString *string);
Value value_copy(const Value *value);
void value_release(Value *value);
int64_t value_integer(const Value *value);
bool value_is_string(const Value *value);
HeapString *value_string_ptr(const Value *value);

HeapString *heap_string_new(const char *bytes, size_t length);
HeapString *heap_string_concat(const HeapString *left, const HeapString *right);
void heap_string_retain(HeapString *string);
void heap_string_release(HeapString *string);
bool heap_string_equal(const HeapString *left, const HeapString *right);

void value_print_quoted_string(const char *bytes, size_t length);

#endif
