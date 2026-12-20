#include "codegen.h"

#include <stdio.h>
#include <stdlib.h>

typedef struct JumpPatch {
    size_t instr_index;
    int target_label;
    int line;
} JumpPatch;

typedef struct CodegenState {
    Instruction *code;
    size_t max_code;
    size_t count;
    const char *source_path;
    int *temp_stack;
    size_t temp_capacity;
    size_t temp_depth;
} CodegenState;

static void report_codegen_error(const CodegenState *state, int line,
                                 const char *kind, const char *message)
{
    fprintf(stderr, "%s:%d: %s: %s\n", state->source_path, line, kind, message);
}

static int emit_vm(CodegenState *state, OpCode op, int64_t operand, int line)
{
    if (state->count >= state->max_code) {
        report_codegen_error(state, line, "semantic error",
                             "program is too large (maximum 65,536 instructions)");
        return -1;
    }
    state->code[state->count].op = op;
    state->code[state->count].operand = operand;
    state->code[state->count].line = line;
    return (int)state->count++;
}

static bool push_temp(CodegenState *state, int temp_id, int line)
{
    if (state->temp_depth >= state->temp_capacity) {
        report_codegen_error(state, line, "internal error",
                             "temporary stack overflow during target code generation");
        return false;
    }
    state->temp_stack[state->temp_depth++] = temp_id;
    return true;
}

static bool pop_expected_temp(CodegenState *state, int temp_id, int line)
{
    if (state->temp_depth == 0 || state->temp_stack[state->temp_depth - 1] != temp_id) {
        report_codegen_error(state, line, "internal error",
                             "temporary evaluation order mismatch during target code generation");
        return false;
    }
    --state->temp_depth;
    return true;
}

static bool emit_load_operand(CodegenState *state, const IROperand *op, int line)
{
    switch (op->kind) {
        case IR_OPERAND_CONST:
            return emit_vm(state, OP_PUSH, op->value, line) >= 0;
        case IR_OPERAND_VAR:
            return emit_vm(state, OP_LOAD, op->slot, line) >= 0;
        case IR_OPERAND_TEMP:
            return pop_expected_temp(state, op->temp_id, line);
        case IR_OPERAND_STRING:
            if (op->string_id > (size_t)INT64_MAX) {
                report_codegen_error(state, line, "internal error",
                                     "invalid IR string operand");
                return false;
            }
            return emit_vm(state, OP_PUSH_STRING, (int64_t)op->string_id, line) >= 0;
        case IR_OPERAND_NONE:
            report_codegen_error(state, line, "internal error",
                                 "missing IR operand during target code generation");
            return false;
    }
    return false;
}

static OpCode binary_opcode(IRBinaryOp op)
{
    switch (op) {
        case IR_BINARY_ADD: return OP_ADD;
        case IR_BINARY_SUBTRACT: return OP_SUBTRACT;
        case IR_BINARY_MULTIPLY: return OP_MULTIPLY;
        case IR_BINARY_DIVIDE: return OP_DIVIDE;
        case IR_BINARY_REMAINDER: return OP_REMAINDER;
        case IR_BINARY_EQUAL: return OP_EQUAL;
        case IR_BINARY_NOT_EQUAL: return OP_NOT_EQUAL;
        case IR_BINARY_LESS: return OP_LESS;
        case IR_BINARY_LESS_EQUAL: return OP_LESS_EQUAL;
        case IR_BINARY_GREATER: return OP_GREATER;
        case IR_BINARY_GREATER_EQUAL: return OP_GREATER_EQUAL;
        case IR_BINARY_CONCAT: return OP_CONCAT;
        case IR_BINARY_STRING_EQUAL: return OP_STRING_EQUAL;
        case IR_BINARY_STRING_NOT_EQUAL: return OP_STRING_NOT_EQUAL;
    }
    return OP_HALT;
}

static bool emit_store_or_push_dst(CodegenState *state, const IROperand *dst, int line)
{
    if (dst->kind == IR_OPERAND_VAR) {
        return emit_vm(state, OP_STORE, dst->slot, line) >= 0;
    }
    if (dst->kind == IR_OPERAND_TEMP) {
        return push_temp(state, dst->temp_id, line);
    }
    report_codegen_error(state, line, "internal error",
                         "invalid IR destination operand");
    return false;
}

bool codegen_generate(const IRProgram *ir, Instruction *code, size_t max_code,
                      size_t *out_count, VMConstantPool *constants,
                      int end_line, const char *source_path)
{
    if (ir == NULL || code == NULL || out_count == NULL || constants == NULL) return false;
    if (ir->string_count > 0 && ir->strings == NULL) return false;
    *out_count = 0;

    const size_t label_slots = (size_t)(ir->next_label > 1 ? ir->next_label : 2);
    const size_t temp_cap = (size_t)(ir->next_temp > 1 ? ir->next_temp : 2);
    const size_t patch_cap = ir->count > 0 ? ir->count : 1;

    size_t *label_addrs = calloc(label_slots, sizeof *label_addrs);
    bool *label_bound = calloc(label_slots, sizeof *label_bound);
    JumpPatch *patches = malloc(patch_cap * sizeof *patches);
    int *temp_stack = malloc(temp_cap * sizeof *temp_stack);
    if (label_addrs == NULL || label_bound == NULL || patches == NULL || temp_stack == NULL) {
        free(label_addrs);
        free(label_bound);
        free(patches);
        free(temp_stack);
        fprintf(stderr, "out of memory\n");
        return false;
    }

    CodegenState state = {
        .code = code,
        .max_code = max_code,
        .count = 0,
        .source_path = source_path != NULL ? source_path : "<input>",
        .temp_stack = temp_stack,
        .temp_capacity = temp_cap,
        .temp_depth = 0
    };
    size_t patch_count = 0;
    bool ok = true;

    for (size_t i = 0; ok && i < ir->string_count; ++i) {
        size_t index = 0;
        if (!vm_constant_pool_add(constants, ir->strings[i].bytes,
                                  ir->strings[i].length, &index)
            || index != i) {
            ok = false;
        }
    }

    for (size_t i = 0; ok && i < ir->count; ++i) {
        const IRInstr *instr = &ir->instructions[i];
        switch (instr->kind) {
            case IR_NOP:
                break;
            case IR_COPY:
                if (!emit_load_operand(&state, &instr->src1, instr->line)
                    || !emit_store_or_push_dst(&state, &instr->dst, instr->line)) {
                    ok = false;
                }
                break;
            case IR_UNARY: {
                const OpCode op = instr->unary_op == IR_UNARY_NEGATE ? OP_NEGATE : OP_NOT;
                if (!emit_load_operand(&state, &instr->src1, instr->line)
                    || emit_vm(&state, op, 0, instr->line) < 0
                    || !emit_store_or_push_dst(&state, &instr->dst, instr->line)) {
                    ok = false;
                }
                break;
            }
            case IR_BINARY:
                if (instr->src2.kind == IR_OPERAND_TEMP) {
                    if (instr->src1.kind != IR_OPERAND_TEMP
                        || !pop_expected_temp(&state, instr->src2.temp_id, instr->line)
                        || !pop_expected_temp(&state, instr->src1.temp_id, instr->line)) {
                        ok = false;
                        break;
                    }
                } else {
                    if (!emit_load_operand(&state, &instr->src1, instr->line)
                        || !emit_load_operand(&state, &instr->src2, instr->line)) {
                        ok = false;
                        break;
                    }
                }
                if (emit_vm(&state, binary_opcode(instr->binary_op), 0, instr->line) < 0
                    || !emit_store_or_push_dst(&state, &instr->dst, instr->line)) {
                    ok = false;
                }
                break;
            case IR_PRINT:
                if (!emit_load_operand(&state, &instr->src1, instr->line)
                    || emit_vm(&state, OP_PRINT, 0, instr->line) < 0) {
                    ok = false;
                }
                break;
            case IR_LABEL:
                if (state.temp_depth != 0) {
                    report_codegen_error(&state, instr->line, "internal error",
                                         "unbalanced temporary stack at IR label");
                    ok = false;
                    break;
                }
                if (instr->label < 1 || (size_t)instr->label >= label_slots) {
                    report_codegen_error(&state, instr->line, "internal error",
                                         "invalid IR label");
                    ok = false;
                    break;
                }
                label_addrs[instr->label] = state.count;
                label_bound[instr->label] = true;
                break;
            case IR_JUMP: {
                if (state.temp_depth != 0) {
                    report_codegen_error(&state, instr->line, "internal error",
                                         "unbalanced temporary stack at IR jump");
                    ok = false;
                    break;
                }
                const int idx = emit_vm(&state, OP_JUMP, -1, instr->line);
                if (idx < 0) {
                    ok = false;
                    break;
                }
                patches[patch_count++] = (JumpPatch){
                    .instr_index = (size_t)idx,
                    .target_label = instr->label,
                    .line = instr->line
                };
                break;
            }
            case IR_JUMP_IF_FALSE: {
                if (!emit_load_operand(&state, &instr->src1, instr->line)) {
                    ok = false;
                    break;
                }
                if (state.temp_depth != 0) {
                    report_codegen_error(&state, instr->line, "internal error",
                                         "unbalanced temporary stack at IR conditional jump");
                    ok = false;
                    break;
                }
                const int idx = emit_vm(&state, OP_JUMP_IF_FALSE, -1, instr->line);
                if (idx < 0) {
                    ok = false;
                    break;
                }
                patches[patch_count++] = (JumpPatch){
                    .instr_index = (size_t)idx,
                    .target_label = instr->label,
                    .line = instr->line
                };
                break;
            }
        }
    }

    if (ok && state.temp_depth != 0) {
        report_codegen_error(&state, end_line, "internal error",
                             "unbalanced temporary stack at end of IR");
        ok = false;
    }

    if (ok && emit_vm(&state, OP_HALT, 0, end_line) < 0) {
        ok = false;
    }

    for (size_t i = 0; ok && i < patch_count; ++i) {
        const JumpPatch *patch = &patches[i];
        if (patch->target_label < 1 || (size_t)patch->target_label >= label_slots
            || !label_bound[patch->target_label]) {
            report_codegen_error(&state, patch->line, "internal error",
                                 "jump to unbound IR label");
            ok = false;
            break;
        }
        code[patch->instr_index].operand = (int64_t)label_addrs[patch->target_label];
    }

    if (ok) {
        *out_count = state.count;
    } else {
        vm_constant_pool_free(constants);
    }

    free(label_addrs);
    free(label_bound);
    free(patches);
    free(temp_stack);
    return ok;
}
