#ifndef BUGZERO_VALUE_H
#define BUGZERO_VALUE_H

#include "lang.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define BUGZERO_STRING_RUNTIME_MAX 65536

typedef enum ValueTag {
    VALUE_UNINIT = 0,
    VALUE_INT,
    VALUE_STRING,
    VALUE_ARRAY
} ValueTag;

typedef struct HeapString {
    size_t refs;
    size_t length;
    char data[];
} HeapString;

typedef struct HeapArray HeapArray;

typedef struct Value {
    ValueTag tag;
    union {
        int64_t integer;
        HeapString *string;
        HeapArray *array;
    } as;
} Value;

struct HeapArray {
    size_t refs;
    ValueType element_type;
    size_t length;
    Value elements[];
};

Value value_uninit(void);
Value value_int(int64_t integer);
Value value_string_take(HeapString *string);
Value value_array_take(HeapArray *array);
Value value_copy(const Value *value);
void value_release(Value *value);
int64_t value_integer(const Value *value);
bool value_is_string(const Value *value);
HeapString *value_string_ptr(const Value *value);
bool value_is_array(const Value *value);
HeapArray *value_array_ptr(const Value *value);

HeapString *heap_string_new(const char *bytes, size_t length);
HeapString *heap_string_concat(const HeapString *left, const HeapString *right);
void heap_string_retain(HeapString *string);
void heap_string_release(HeapString *string);
bool heap_string_equal(const HeapString *left, const HeapString *right);

HeapArray *heap_array_new(ValueType element_type, size_t length);
void heap_array_retain(HeapArray *array);
void heap_array_release(HeapArray *array);

void value_print_quoted_string(const char *bytes, size_t length);

#endif
