#ifndef BUGZERO_IR_H
#define BUGZERO_IR_H

#include "lang.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef enum IROperandKind {
    IR_OPERAND_NONE = 0,
    IR_OPERAND_CONST,
    IR_OPERAND_VAR,
    IR_OPERAND_TEMP,
    IR_OPERAND_STRING
} IROperandKind;

typedef struct IROperand {
    IROperandKind kind;
    int64_t value;
    bool is_bool;
    int slot;
    char name[BUGZERO_IDENTIFIER_MAX + 1];
    int temp_id;
    size_t string_id;
} IROperand;

typedef enum IRUnaryOp {
    IR_UNARY_NEGATE,
    IR_UNARY_NOT
} IRUnaryOp;

typedef enum IRBinaryOp {
    IR_BINARY_ADD,
    IR_BINARY_SUBTRACT,
    IR_BINARY_MULTIPLY,
    IR_BINARY_DIVIDE,
    IR_BINARY_REMAINDER,
    IR_BINARY_EQUAL,
    IR_BINARY_NOT_EQUAL,
    IR_BINARY_LESS,
    IR_BINARY_LESS_EQUAL,
    IR_BINARY_GREATER,
    IR_BINARY_GREATER_EQUAL,
    IR_BINARY_CONCAT,
    IR_BINARY_STRING_EQUAL,
    IR_BINARY_STRING_NOT_EQUAL
} IRBinaryOp;

typedef enum IRInstrKind {
    IR_NOP = 0,
    IR_COPY,
    IR_UNARY,
    IR_BINARY,
    IR_PRINT,
    IR_LABEL,
    IR_JUMP,
    IR_JUMP_IF_FALSE,
    IR_CALL,
    IR_RETURN,
    IR_ARRAY_NEW,
    IR_ARRAY_GET,
    IR_ARRAY_SET,
    IR_ARRAY_LENGTH,
    IR_BUILTIN_INPUT,
    IR_BUILTIN_EOF,
    IR_BUILTIN_TO_INT,
    IR_BUILTIN_TO_STRING,
    IR_BUILTIN_LENGTH
} IRInstrKind;

typedef struct IRInstr {
    IRInstrKind kind;
    IROperand dst;
    IROperand src1;
    IROperand src2;
    IRUnaryOp unary_op;
    IRBinaryOp binary_op;
    int label;
    int line;
    int source_index;
    int function_index;
    IROperand *args;
    size_t arg_count;
    ValueType array_element_type;
    int64_t array_length;
} IRInstr;

typedef struct IRString {
    char *bytes;
    size_t length;
} IRString;

typedef struct IRParam {
    char name[BUGZERO_IDENTIFIER_MAX + 1];
    ValueType type;
    bool is_array;
    int line;
    int slot;
} IRParam;

typedef struct IRSymbolInfo {
    char name[BUGZERO_IDENTIFIER_MAX + 1];
    int slot;
    ValueType type;
    bool is_array;
} IRSymbolInfo;

typedef struct IRSource {
    char *path;
    char *identity;
    bool is_entry;
} IRSource;

typedef struct IRFunction {
    char name[BUGZERO_IDENTIFIER_MAX + 1];
    int source_index;
    ValueType return_type;
    IRParam *params;
    size_t param_count;
    int first_slot;
    int slot_count;
    int scratch_base_slot;
    int scratch_slot_count;
    int end_line;
    IRInstr *instructions;
    size_t count;
    size_t capacity;
} IRFunction;

typedef struct IRProgram {
    IRSource *sources;
    size_t source_count;
    size_t source_capacity;
    int entry_source_index;
    IRInstr *instructions;
    size_t count;
    size_t capacity;
    IRString *strings;
    size_t string_count;
    size_t string_capacity;
    int next_temp;
    int next_label;
    size_t source_symbol_count;
    size_t symbol_count;
    size_t global_slot_count;
    IRSymbolInfo *source_symbols;
    IRFunction *functions;
    size_t function_count;
    size_t function_capacity;
    int active_function;
    int active_source_index;
} IRProgram;

void ir_init(IRProgram *ir, size_t symbol_count);
void ir_free(IRProgram *ir);
int ir_add_source(IRProgram *ir, const char *path, const char *identity,
                  bool is_entry);
const IRSource *ir_source_at(const IRProgram *ir, int source_index);

IROperand ir_const(int64_t value, bool is_bool);
IROperand ir_var(int slot, const char *name);
IROperand ir_string(size_t string_id);
IROperand ir_new_temp(IRProgram *ir);
int ir_new_label(IRProgram *ir);
bool ir_intern_string(IRProgram *ir, const char *bytes, size_t length,
                      size_t *out_id);

IRFunction *ir_add_function(IRProgram *ir, const char *name,
                            ValueType return_type, int end_line);
bool ir_function_add_param(IRFunction *function, const char *name,
                           ValueType type, bool is_array, int slot, int line);

bool ir_emit(IRProgram *ir, IRInstr instr);
bool ir_validate(const IRProgram *ir);
void ir_dump(const IRProgram *ir);

#endif
