#include "value.h"
#include "vm.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

Value value_uninit(void)
{
    Value value;
    value.tag = VALUE_UNINIT;
    value.as.integer = 0;
    return value;
}

Value value_int(int64_t integer)
{
    Value value;
    value.tag = VALUE_INT;
    value.as.integer = integer;
    return value;
}

Value value_string_take(HeapString *string)
{
    if (string == NULL) return value_uninit();
    Value value;
    value.tag = VALUE_STRING;
    value.as.string = string;
    return value;
}

Value value_array_take(HeapArray *array)
{
    if (array == NULL) return value_uninit();
    Value value;
    value.tag = VALUE_ARRAY;
    value.as.array = array;
    return value;
}

Value value_copy(const Value *value)
{
    if (value == NULL) return value_uninit();
    switch (value->tag) {
        case VALUE_UNINIT:
            return value_uninit();
        case VALUE_INT:
            return value_int(value->as.integer);
        case VALUE_STRING:
            if (value->as.string == NULL) return value_uninit();
            heap_string_retain(value->as.string);
            return value_string_take(value->as.string);
        case VALUE_ARRAY:
            if (value->as.array == NULL) return value_uninit();
            heap_array_retain(value->as.array);
            return value_array_take(value->as.array);
    }
    return value_uninit();
}

void value_release(Value *value)
{
    if (value == NULL) return;
    if (value->tag == VALUE_STRING) {
        heap_string_release(value->as.string);
    } else if (value->tag == VALUE_ARRAY) {
        heap_array_release(value->as.array);
    }
    value->tag = VALUE_UNINIT;
    value->as.integer = 0;
}

int64_t value_integer(const Value *value)
{
    if (value == NULL || value->tag != VALUE_INT) return 0;
    return value->as.integer;
}

bool value_is_string(const Value *value)
{
    return value != NULL && value->tag == VALUE_STRING;
}

HeapString *value_string_ptr(const Value *value)
{
    if (!value_is_string(value)) return NULL;
    return value->as.string;
}

bool value_is_array(const Value *value)
{
    return value != NULL && value->tag == VALUE_ARRAY;
}

HeapArray *value_array_ptr(const Value *value)
{
    if (!value_is_array(value)) return NULL;
    return value->as.array;
}

static HeapString *allocate_heap_string(size_t length)
{
    if (length > SIZE_MAX - sizeof(HeapString) - 1) return NULL;
    HeapString *string = malloc(sizeof(HeapString) + length + 1);
    if (string == NULL) return NULL;
    string->refs = 1;
    string->length = length;
    string->data[length] = '\0';
    return string;
}

HeapString *heap_string_new(const char *bytes, size_t length)
{
    if (bytes == NULL && length != 0) return NULL;
    HeapString *string = allocate_heap_string(length);
    if (string == NULL) return NULL;
    if (length > 0) memcpy(string->data, bytes, length);
    return string;
}

HeapString *heap_string_concat(const HeapString *left, const HeapString *right)
{
    if (left == NULL || right == NULL) return NULL;
    if (left->length > SIZE_MAX - right->length) return NULL;
    const size_t length = left->length + right->length;
    HeapString *combined = allocate_heap_string(length);
    if (combined == NULL) return NULL;
    if (left->length > 0) memcpy(combined->data, left->data, left->length);
    if (right->length > 0) memcpy(combined->data + left->length, right->data, right->length);
    return combined;
}

void heap_string_retain(HeapString *string)
{
    if (string != NULL) ++string->refs;
}

void heap_string_release(HeapString *string)
{
    if (string == NULL) return;
    if (string->refs > 0) --string->refs;
    if (string->refs == 0) free(string);
}

bool heap_string_equal(const HeapString *left, const HeapString *right)
{
    if (left == NULL || right == NULL) return left == right;
    if (left->length != right->length) return false;
    if (left->length == 0) return true;
    return memcmp(left->data, right->data, left->length) == 0;
}

HeapArray *heap_array_new(ValueType element_type, size_t length)
{
    if (element_type < VALUE_TYPE_INT || element_type > VALUE_TYPE_STRING) return NULL;
    if (length > BUGZERO_ARRAY_LENGTH_MAX) return NULL;
    if (length > (SIZE_MAX - sizeof(HeapArray)) / sizeof(Value)) return NULL;
    HeapArray *array = malloc(sizeof(HeapArray) + length * sizeof(Value));
    if (array == NULL) return NULL;
    array->refs = 1;
    array->element_type = element_type;
    array->length = length;
    if (length == 0) return array;
    if (element_type == VALUE_TYPE_STRING) {
        HeapString *empty = heap_string_new("", 0);
        if (empty == NULL) {
            free(array);
            return NULL;
        }
        array->elements[0] = value_string_take(empty);
        for (size_t i = 1; i < length; ++i) {
            array->elements[i] = value_copy(&array->elements[0]);
        }
    } else {
        for (size_t i = 0; i < length; ++i) {
            array->elements[i] = value_int(0);
        }
    }
    return array;
}

void heap_array_retain(HeapArray *array)
{
    if (array != NULL) ++array->refs;
}

void heap_array_release(HeapArray *array)
{
    if (array == NULL) return;
    if (array->refs > 0) --array->refs;
    if (array->refs == 0) {
        for (size_t i = 0; i < array->length; ++i) {
            value_release(&array->elements[i]);
        }
        free(array);
    }
}

void value_print_quoted_string(const char *bytes, size_t length)
{
    putchar('"');
    for (size_t i = 0; i < length; ++i) {
        const unsigned char byte = bytes != NULL ? (unsigned char)bytes[i] : 0;
        switch (byte) {
            case '"': fputs("\\\"", stdout); break;
            case '\\': fputs("\\\\", stdout); break;
            case '\n': fputs("\\n", stdout); break;
            case '\t': fputs("\\t", stdout); break;
            case '\r': fputs("\\r", stdout); break;
            default:
                if (byte >= 0x20 && byte <= 0x7e) {
                    putchar(byte);
                } else {
                    printf("\\x%02X", (unsigned int)byte);
                }
                break;
        }
    }
    putchar('"');
}

void vm_constant_pool_init(VMConstantPool *pool)
{
    if (pool == NULL) return;
    pool->strings = NULL;
    pool->count = 0;
    pool->capacity = 0;
}

void vm_constant_pool_free(VMConstantPool *pool)
{
    if (pool == NULL) return;
    for (size_t i = 0; i < pool->count; ++i) {
        heap_string_release(pool->strings[i]);
    }
    free(pool->strings);
    pool->strings = NULL;
    pool->count = 0;
    pool->capacity = 0;
}

bool vm_constant_pool_add(VMConstantPool *pool, const char *bytes, size_t length,
                          size_t *out_index)
{
    if (pool == NULL || (bytes == NULL && length != 0)) return false;
    if (pool->count == pool->capacity) {
        const size_t new_capacity = pool->capacity == 0 ? 8 : pool->capacity * 2;
        if (new_capacity <= pool->capacity
            || new_capacity > SIZE_MAX / sizeof *pool->strings) return false;
        HeapString **grown = realloc(pool->strings, new_capacity * sizeof *grown);
        if (grown == NULL) return false;
        pool->strings = grown;
        pool->capacity = new_capacity;
    }
    HeapString *string = heap_string_new(bytes, length);
    if (string == NULL) return false;
    const size_t index = pool->count;
    pool->strings[index] = string;
    pool->count = index + 1;
    if (out_index != NULL) *out_index = index;
    return true;
}
