#include "ir.h"
#include "value.h"

#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void ir_init(IRProgram *ir, size_t symbol_count)
{
    ir->instructions = NULL;
    ir->count = 0;
    ir->capacity = 0;
    ir->strings = NULL;
    ir->string_count = 0;
    ir->string_capacity = 0;
    ir->next_temp = 1;
    ir->next_label = 1;
    ir->symbol_count = symbol_count;
}

void ir_free(IRProgram *ir)
{
    if (ir == NULL) return;
    free(ir->instructions);
    ir->instructions = NULL;
    ir->count = 0;
    ir->capacity = 0;
    for (size_t i = 0; i < ir->string_count; ++i) {
        free(ir->strings[i].bytes);
    }
    free(ir->strings);
    ir->strings = NULL;
    ir->string_count = 0;
    ir->string_capacity = 0;
    ir->next_temp = 1;
    ir->next_label = 1;
    ir->symbol_count = 0;
}

IROperand ir_const(int64_t value, bool is_bool)
{
    IROperand op;
    memset(&op, 0, sizeof op);
    op.kind = IR_OPERAND_CONST;
    op.value = value;
    op.is_bool = is_bool;
    op.slot = -1;
    return op;
}

IROperand ir_var(int slot, const char *name)
{
    IROperand op;
    memset(&op, 0, sizeof op);
    op.kind = IR_OPERAND_VAR;
    op.slot = slot;
    if (name != NULL) {
        snprintf(op.name, sizeof op.name, "%s", name);
    }
    return op;
}

IROperand ir_string(size_t string_id)
{
    IROperand op;
    memset(&op, 0, sizeof op);
    op.kind = IR_OPERAND_STRING;
    op.slot = -1;
    op.string_id = string_id;
    return op;
}

IROperand ir_new_temp(IRProgram *ir)
{
    IROperand op;
    memset(&op, 0, sizeof op);
    op.kind = IR_OPERAND_TEMP;
    op.slot = -1;
    op.temp_id = ir->next_temp++;
    return op;
}

int ir_new_label(IRProgram *ir)
{
    return ir->next_label++;
}

bool ir_intern_string(IRProgram *ir, const char *bytes, size_t length,
                      size_t *out_id)
{
    if (ir == NULL || out_id == NULL) return false;
    if (bytes == NULL && length != 0) return false;
    if (length == SIZE_MAX) return false;
    if (ir->string_count == ir->string_capacity) {
        const size_t new_capacity = ir->string_capacity == 0 ? 8 : ir->string_capacity * 2;
        if (new_capacity <= ir->string_capacity
            || new_capacity > SIZE_MAX / sizeof *ir->strings) return false;
        IRString *grown = realloc(ir->strings, new_capacity * sizeof *grown);
        if (grown == NULL) return false;
        ir->strings = grown;
        ir->string_capacity = new_capacity;
    }
    char *copy = malloc(length + 1);
    if (copy == NULL) return false;
    if (length > 0) memcpy(copy, bytes, length);
    copy[length] = '\0';
    const size_t id = ir->string_count;
    ir->strings[id].bytes = copy;
    ir->strings[id].length = length;
    ir->string_count = id + 1;
    *out_id = id;
    return true;
}

bool ir_emit(IRProgram *ir, IRInstr instr)
{
    if (ir->count >= ir->capacity) {
        size_t new_capacity = ir->capacity == 0 ? 32 : ir->capacity * 2;
        if (new_capacity <= ir->capacity || new_capacity > SIZE_MAX / sizeof *ir->instructions) {
            return false;
        }
        IRInstr *grown = realloc(ir->instructions, new_capacity * sizeof *grown);
        if (grown == NULL) return false;
        ir->instructions = grown;
        ir->capacity = new_capacity;
    }
    ir->instructions[ir->count++] = instr;
    return true;
}

static bool valid_rvalue(const IROperand *op, const IRProgram *ir)
{
    switch (op->kind) {
        case IR_OPERAND_CONST:
            return true;
        case IR_OPERAND_VAR:
            return op->slot >= 0 && (size_t)op->slot < ir->symbol_count && op->name[0] != '\0';
        case IR_OPERAND_TEMP:
            return op->temp_id >= 1 && op->temp_id < ir->next_temp;
        case IR_OPERAND_STRING:
            return ir->strings != NULL && op->string_id < ir->string_count
                   && ir->strings[op->string_id].bytes != NULL;
        case IR_OPERAND_NONE:
            return false;
    }
    return false;
}

static bool valid_lvalue(const IROperand *op, const IRProgram *ir)
{
    if (op->kind == IR_OPERAND_VAR) {
        return op->slot >= 0 && (size_t)op->slot < ir->symbol_count && op->name[0] != '\0';
    }
    if (op->kind == IR_OPERAND_TEMP) {
        return op->temp_id >= 1 && op->temp_id < ir->next_temp;
    }
    return false;
}

bool ir_validate(const IRProgram *ir)
{
    if (ir == NULL) return false;
    if (ir->count > ir->capacity || (ir->count > 0 && ir->instructions == NULL)
        || ir->next_temp < 1 || ir->next_label < 1) return false;
    if (ir->string_count > ir->string_capacity
        || (ir->string_count > 0 && ir->strings == NULL)) return false;
    for (size_t i = 0; i < ir->string_count; ++i) {
        if (ir->strings[i].bytes == NULL) return false;
    }

    const size_t temp_slots = (size_t)(ir->next_temp > 1 ? ir->next_temp : 1);
    bool *defined_temps = calloc(temp_slots, sizeof *defined_temps);
    if (defined_temps == NULL) return false;

    const size_t label_slots = (size_t)(ir->next_label > 0 ? ir->next_label : 1);
    bool *defined_labels = calloc(label_slots, sizeof *defined_labels);
    if (defined_labels == NULL) {
        free(defined_temps);
        return false;
    }

    bool ok = true;
    for (size_t i = 0; i < ir->count; ++i) {
        const IRInstr *instr = &ir->instructions[i];
        if (instr->kind == IR_LABEL) {
            if (instr->label < 1 || instr->label >= ir->next_label
                || defined_labels[instr->label]) {
                ok = false;
                break;
            }
            defined_labels[instr->label] = true;
        }
    }

    for (size_t i = 0; ok && i < ir->count; ++i) {
        const IRInstr *instr = &ir->instructions[i];
        switch (instr->kind) {
            case IR_NOP:
                break;
            case IR_COPY:
                if (!valid_lvalue(&instr->dst, ir) || !valid_rvalue(&instr->src1, ir)
                    || (instr->src1.kind == IR_OPERAND_TEMP && !defined_temps[instr->src1.temp_id])
                    || (instr->dst.kind == IR_OPERAND_TEMP && defined_temps[instr->dst.temp_id])) {
                    ok = false;
                } else if (instr->dst.kind == IR_OPERAND_TEMP) defined_temps[instr->dst.temp_id] = true;
                break;
            case IR_UNARY:
                if (!valid_lvalue(&instr->dst, ir) || !valid_rvalue(&instr->src1, ir)
                    || (instr->src1.kind == IR_OPERAND_TEMP && !defined_temps[instr->src1.temp_id])
                    || (instr->dst.kind == IR_OPERAND_TEMP && defined_temps[instr->dst.temp_id])) {
                    ok = false;
                } else if (instr->dst.kind == IR_OPERAND_TEMP) defined_temps[instr->dst.temp_id] = true;
                break;
            case IR_BINARY:
                if (!valid_lvalue(&instr->dst, ir)
                    || !valid_rvalue(&instr->src1, ir)
                    || !valid_rvalue(&instr->src2, ir)
                    || (instr->src1.kind == IR_OPERAND_TEMP && !defined_temps[instr->src1.temp_id])
                           || (instr->src2.kind == IR_OPERAND_TEMP && !defined_temps[instr->src2.temp_id])
                           || (instr->dst.kind == IR_OPERAND_TEMP && defined_temps[instr->dst.temp_id])) {
                    ok = false;
                } else if (instr->dst.kind == IR_OPERAND_TEMP) defined_temps[instr->dst.temp_id] = true;
                break;
            case IR_PRINT:
                if (!valid_rvalue(&instr->src1, ir)
                    || (instr->src1.kind == IR_OPERAND_TEMP && !defined_temps[instr->src1.temp_id])) ok = false;
                break;
            case IR_LABEL:
                break;
            case IR_JUMP:
                if (instr->label < 1 || instr->label >= ir->next_label
                    || !defined_labels[instr->label]) {
                    ok = false;
                }
                break;
            case IR_JUMP_IF_FALSE:
                if (!valid_rvalue(&instr->src1, ir)
                    || (instr->src1.kind == IR_OPERAND_TEMP && !defined_temps[instr->src1.temp_id])
                    || instr->label < 1 || instr->label >= ir->next_label
                    || !defined_labels[instr->label]) {
                    ok = false;
                }
                break;
        }
    }

    free(defined_labels);
    free(defined_temps);
    return ok;
}

static bool operand_name_clashes(const IRProgram *ir, const IROperand *op)
{
    if (ir == NULL || op == NULL || op->kind != IR_OPERAND_VAR) return false;
    for (size_t i = 0; i < ir->count; ++i) {
        const IRInstr *instr = &ir->instructions[i];
        const IROperand *operands[3] = { &instr->dst, &instr->src1, &instr->src2 };
        for (size_t j = 0; j < 3; ++j) {
            if (operands[j]->kind == IR_OPERAND_VAR
                && operands[j]->slot != op->slot
                && strcmp(operands[j]->name, op->name) == 0) {
                return true;
            }
        }
    }
    return false;
}

static void print_operand(const IRProgram *ir, const IROperand *op)
{
    switch (op->kind) {
        case IR_OPERAND_CONST:
            if (op->is_bool) {
                printf("%s", op->value != 0 ? "true" : "false");
            } else {
                printf("%" PRId64, op->value);
            }
            break;
        case IR_OPERAND_VAR:
            if (operand_name_clashes(ir, op)) {
                printf("%s (slot %d)", op->name, op->slot);
            } else {
                printf("%s", op->name);
            }
            break;
        case IR_OPERAND_TEMP:
            printf("t%d", op->temp_id);
            break;
        case IR_OPERAND_STRING:
            if (ir != NULL && ir->strings != NULL && op->string_id < ir->string_count) {
                value_print_quoted_string(ir->strings[op->string_id].bytes,
                                          ir->strings[op->string_id].length);
            } else {
                printf("<invalid string>");
            }
            break;
        case IR_OPERAND_NONE:
            printf("<none>");
            break;
    }
}

static const char *unary_op_str(IRUnaryOp op)
{
    return op == IR_UNARY_NEGATE ? "-" : "!";
}

static const char *binary_op_str(IRBinaryOp op)
{
    switch (op) {
        case IR_BINARY_ADD: return "+";
        case IR_BINARY_SUBTRACT: return "-";
        case IR_BINARY_MULTIPLY: return "*";
        case IR_BINARY_DIVIDE: return "/";
        case IR_BINARY_REMAINDER: return "%";
        case IR_BINARY_EQUAL: return "==";
        case IR_BINARY_NOT_EQUAL: return "!=";
        case IR_BINARY_LESS: return "<";
        case IR_BINARY_LESS_EQUAL: return "<=";
        case IR_BINARY_GREATER: return ">";
        case IR_BINARY_GREATER_EQUAL: return ">=";
        case IR_BINARY_CONCAT: return "+";
        case IR_BINARY_STRING_EQUAL: return "==";
        case IR_BINARY_STRING_NOT_EQUAL: return "!=";
    }
    return "?";
}

void ir_dump(const IRProgram *ir)
{
    if (ir == NULL) return;
    for (size_t i = 0; i < ir->count; ++i) {
        const IRInstr *instr = &ir->instructions[i];
        switch (instr->kind) {
            case IR_NOP:
                break;
            case IR_COPY:
                printf("  ");
                print_operand(ir, &instr->dst);
                printf(" = ");
                print_operand(ir, &instr->src1);
                putchar('\n');
                break;
            case IR_UNARY:
                printf("  ");
                print_operand(ir, &instr->dst);
                printf(" = %s", unary_op_str(instr->unary_op));
                print_operand(ir, &instr->src1);
                putchar('\n');
                break;
            case IR_BINARY:
                printf("  ");
                print_operand(ir, &instr->dst);
                printf(" = ");
                print_operand(ir, &instr->src1);
                printf(" %s ", binary_op_str(instr->binary_op));
                print_operand(ir, &instr->src2);
                putchar('\n');
                break;
            case IR_PRINT:
                printf("  print ");
                print_operand(ir, &instr->src1);
                putchar('\n');
                break;
            case IR_LABEL:
                printf("L%d:\n", instr->label);
                break;
            case IR_JUMP:
                printf("  goto L%d\n", instr->label);
                break;
            case IR_JUMP_IF_FALSE:
                printf("  if_false ");
                print_operand(ir, &instr->src1);
                printf(" goto L%d\n", instr->label);
                break;
        }
    }
}
