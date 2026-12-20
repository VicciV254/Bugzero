#include "value.h"

#include <stddef.h>

Value value_uninit(void)
{
    Value value = { VALUE_UNINIT, 0 };
    return value;
}

Value value_int(int64_t integer)
{
    Value value = { VALUE_INT, integer };
    return value;
}

Value value_copy(const Value *value)
{
    if (value == NULL) return value_uninit();
    return *value;
}

void value_release(Value *value)
{
    if (value == NULL) return;
    switch (value->tag) {
        case VALUE_UNINIT:
        case VALUE_INT:
        case VALUE_STRING:
            break;
    }
    value->tag = VALUE_UNINIT;
    value->integer = 0;
}

int64_t value_integer(const Value *value)
{
    return value != NULL ? value->integer : 0;
}
