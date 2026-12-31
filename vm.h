#ifndef BUGZERO_VM_H
#define BUGZERO_VM_H

#include "lang.h"
#include "value.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define BUGZERO_CODE_MAX 65536
#define BUGZERO_VARIABLE_MAX 256
#define BUGZERO_STACK_MAX 4096
#define BUGZERO_FRAME_MAX 256

typedef enum OpCode {
    OP_PUSH,
    OP_LOAD,
    OP_STORE,
    OP_ADD,
    OP_SUBTRACT,
    OP_MULTIPLY,
    OP_DIVIDE,
    OP_REMAINDER,
    OP_NEGATE,
    OP_NOT,
    OP_EQUAL,
    OP_NOT_EQUAL,
    OP_LESS,
    OP_LESS_EQUAL,
    OP_GREATER,
    OP_GREATER_EQUAL,
    OP_JUMP,
    OP_JUMP_IF_FALSE,
    OP_PRINT,
    OP_HALT,
    OP_PUSH_STRING,
    OP_CONCAT,
    OP_STRING_EQUAL,
    OP_STRING_NOT_EQUAL,
    OP_LOAD_LOCAL,
    OP_STORE_LOCAL,
    OP_CALL,
    OP_RETURN,
    OP_RETURN_VALUE,
    OP_RETURN_MISSING,
    OP_NORMALIZE_BOOL,
    OP_ARRAY_NEW,
    OP_ARRAY_GET,
    OP_ARRAY_SET,
    OP_ARRAY_LEN,
    OP_BUILTIN_INPUT,
    OP_BUILTIN_EOF,
    OP_BUILTIN_TO_INT,
    OP_BUILTIN_TO_STRING,
    OP_BUILTIN_LENGTH
} OpCode;

typedef struct Instruction {
    OpCode op;
    int64_t operand;
    int line;
    int source_index;
    int slot;
    int function_index;
    bool discard_result;
    bool is_local;
    ValueType element_type;
    int64_t array_length;
    int array_initializer_count;
} Instruction;

typedef struct Symbol {
    char name[BUGZERO_IDENTIFIER_MAX + 1];
    int slot;
} Symbol;

typedef struct VMConstantPool {
    HeapString **strings;
    size_t count;
    size_t capacity;
} VMConstantPool;

typedef struct VMParam {
    char name[BUGZERO_IDENTIFIER_MAX + 1];
    ValueType type;
    bool is_array;
    int local_slot;
    int original_slot;
    int line;
} VMParam;

typedef struct VMFunction {
    char name[BUGZERO_IDENTIFIER_MAX + 1];
    int source_index;
    ValueType return_type;
    int first_slot;
    int slot_count;
    int scratch_base_slot;
    int scratch_slot_count;
    int frame_slot_count;
    int end_line;
    size_t entry_pc;
    VMParam *params;
    size_t param_count;
} VMFunction;

void vm_constant_pool_init(VMConstantPool *pool);
void vm_constant_pool_free(VMConstantPool *pool);
bool vm_constant_pool_add(VMConstantPool *pool, const char *bytes, size_t length,
                          size_t *out_index);
void vm_functions_free(VMFunction *functions, size_t count);

#endif
