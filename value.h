#ifndef BUGZERO_VALUE_H
#define BUGZERO_VALUE_H

#include <stdint.h>

typedef enum ValueTag {
    VALUE_UNINIT = 0,
    VALUE_INT,
    VALUE_STRING
} ValueTag;

typedef struct Value {
    ValueTag tag;
    int64_t integer;
} Value;

Value value_uninit(void);
Value value_int(int64_t integer);
Value value_copy(const Value *value);
void value_release(Value *value);
int64_t value_integer(const Value *value);

#endif
