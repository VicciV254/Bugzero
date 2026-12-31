#include "codegen.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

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
    const IRProgram *ir;
    int current_source_index;
    int *temp_stack;
    size_t temp_capacity;
    size_t temp_depth;
    int current_function;
    VMFunction *functions;
    size_t function_count;
    size_t *label_addrs;
    bool *label_bound;
    size_t label_slots;
    JumpPatch **patches;
    size_t *patch_count;
    size_t *patch_capacity;
} CodegenState;

static const char *codegen_source_path(const CodegenState *state,
                                       int source_index)
{
    const IRSource *source = ir_source_at(state->ir, source_index);
    if (source != NULL && source->path != NULL) return source->path;
    return state->source_path != NULL ? state->source_path : "<input>";
}

static void report_codegen_error(const CodegenState *state, int line,
                                 const char *kind, const char *message)
{
    fprintf(stderr, "%s:%d: %s: %s\n",
            codegen_source_path(state, state->current_source_index), line,
            kind, message);
}

static int emit_vm_full(CodegenState *state, OpCode op, int64_t operand,
                        int line, int slot, int function_index,
                        bool discard_result)
{
    if (state->count >= state->max_code) {
        report_codegen_error(state, line, "semantic error",
                             "program is too large (maximum 65,536 instructions)");
        return -1;
    }
    Instruction *instruction = &state->code[state->count];
    instruction->op = op;
    instruction->operand = operand;
    instruction->line = line;
    instruction->source_index = state->current_source_index;
    instruction->slot = slot;
    instruction->function_index = function_index;
    instruction->discard_result = discard_result;
    instruction->is_local = false;
    instruction->element_type = VALUE_TYPE_INT;
    instruction->array_length = 0;
    instruction->array_initializer_count = 0;
    return (int)state->count++;
}

static int emit_vm(CodegenState *state, OpCode op, int64_t operand, int line)
{
    return emit_vm_full(state, op, operand, line, -1, -1, false);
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
    if (state->temp_depth == 0
        || state->temp_stack[state->temp_depth - 1] != temp_id) {
        report_codegen_error(state, line, "internal error",
                             "temporary evaluation order mismatch during target code generation");
        return false;
    }
    --state->temp_depth;
    return true;
}

static bool resolve_local_slot(const CodegenState *state, int slot,
                               int *out_local_index)
{
    if (state->current_function < 0) return false;
    const IRFunction *function = &state->ir->functions[state->current_function];
    if (slot >= function->first_slot
        && slot < function->first_slot + function->slot_count) {
        *out_local_index = slot - function->first_slot;
        return true;
    }
    if (function->scratch_slot_count > 0
        && slot >= function->scratch_base_slot
        && slot < function->scratch_base_slot + function->scratch_slot_count) {
        *out_local_index = function->slot_count
                         + (slot - function->scratch_base_slot);
        return true;
    }
    return false;
}

static bool is_bool_scalar_slot(const CodegenState *state, int slot)
{
    if (slot < 0) return false;
    const IRProgram *ir = state->ir;
    if (ir->source_symbols != NULL && (size_t)slot < ir->source_symbol_count) {
        return !ir->source_symbols[slot].is_array
               && ir->source_symbols[slot].type == VALUE_TYPE_BOOL;
    }
    if (state->current_function < 0) return false;
    const IRFunction *function = &ir->functions[state->current_function];
    for (size_t p = 0; p < function->param_count; ++p) {
        if (function->params[p].slot == slot) {
            return !function->params[p].is_array
                   && function->params[p].type == VALUE_TYPE_BOOL;
        }
    }
    return false;
}

static bool emit_load_operand(CodegenState *state, const IROperand *op, int line)
{
    switch (op->kind) {
        case IR_OPERAND_CONST:
            return emit_vm(state, OP_PUSH, op->value, line) >= 0;
        case IR_OPERAND_VAR: {
            int local_index = 0;
            if (resolve_local_slot(state, op->slot, &local_index)) {
                return emit_vm_full(state, OP_LOAD_LOCAL, local_index, line,
                                     op->slot, -1, false) >= 0;
            }
            return emit_vm(state, OP_LOAD, op->slot, line) >= 0;
        }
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

static bool emit_store_or_push_dst(CodegenState *state, const IROperand *dst,
                                   int line)
{
    if (dst->kind == IR_OPERAND_VAR) {
        if (is_bool_scalar_slot(state, dst->slot)
            && emit_vm(state, OP_NORMALIZE_BOOL, 0, line) < 0) {
            return false;
        }
        int local_index = 0;
        if (resolve_local_slot(state, dst->slot, &local_index)) {
            return emit_vm_full(state, OP_STORE_LOCAL, local_index, line,
                                dst->slot, -1, false) >= 0;
        }
        return emit_vm(state, OP_STORE, dst->slot, line) >= 0;
    }
    if (dst->kind == IR_OPERAND_TEMP) {
        return push_temp(state, dst->temp_id, line);
    }
    report_codegen_error(state, line, "internal error",
                         "invalid IR destination operand");
    return false;
}

static bool emit_store_array_dst(CodegenState *state, const IROperand *dst,
                                 int line)
{
    if (dst->kind == IR_OPERAND_VAR) {
        int local_index = 0;
        if (resolve_local_slot(state, dst->slot, &local_index)) {
            return emit_vm_full(state, OP_STORE_LOCAL, local_index, line,
                                dst->slot, -1, false) >= 0;
        }
        return emit_vm(state, OP_STORE, dst->slot, line) >= 0;
    }
    if (dst->kind == IR_OPERAND_TEMP) {
        return push_temp(state, dst->temp_id, line);
    }
    report_codegen_error(state, line, "internal error",
                         "invalid IR array destination operand");
    return false;
}

static bool resolve_array_storage(const CodegenState *state,
                                  const IROperand *array, int *out_storage,
                                  bool *out_local)
{
    if (array->kind != IR_OPERAND_VAR) return false;
    int local_index = 0;
    if (resolve_local_slot(state, array->slot, &local_index)) {
        *out_storage = local_index;
        *out_local = true;
    } else {
        *out_storage = array->slot;
        *out_local = false;
    }
    return true;
}

static int emit_array_op(CodegenState *state, OpCode op, int line,
                         int storage, bool is_local, int source_slot)
{
    const int idx = emit_vm_full(state, op, storage, line, source_slot,
                                 -1, false);
    if (idx >= 0) state->code[idx].is_local = is_local;
    return idx;
}

static bool emit_array_new_instruction(CodegenState *state,
                                       const IRInstr *instr)
{
    if (instr->arg_count > 0 && instr->args == NULL) {
        report_codegen_error(state, instr->line, "internal error",
                             "array creation is missing initializer operands");
        return false;
    }
    for (size_t i = instr->arg_count; i > 0; --i) {
        const IROperand *arg = &instr->args[i - 1];
        if (arg->kind != IR_OPERAND_TEMP) {
            report_codegen_error(state, instr->line, "internal error",
                                 "array initializer is not a temporary");
            return false;
        }
        if (!pop_expected_temp(state, arg->temp_id, instr->line)) {
            return false;
        }
    }
    const int idx = emit_vm_full(state, OP_ARRAY_NEW, 0, instr->line, -1,
                                 -1, false);
    if (idx < 0) return false;
    Instruction *emitted = &state->code[idx];
    emitted->element_type = instr->array_element_type;
    emitted->array_length = instr->array_length;
    emitted->array_initializer_count = (int)instr->arg_count;
    return emit_store_array_dst(state, &instr->dst, instr->line);
}

static bool emit_array_get_instruction(CodegenState *state,
                                       const IRInstr *instr)
{
    int storage = 0;
    bool is_local = false;
    if (!resolve_array_storage(state, &instr->src1, &storage, &is_local)) {
        report_codegen_error(state, instr->line, "internal error",
                             "invalid IR array operand");
        return false;
    }
    if (instr->src2.kind != IR_OPERAND_TEMP) {
        report_codegen_error(state, instr->line, "internal error",
                             "array index is not a temporary");
        return false;
    }
    if (!pop_expected_temp(state, instr->src2.temp_id, instr->line)) {
        return false;
    }
    if (emit_array_op(state, OP_ARRAY_GET, instr->line, storage, is_local,
                      instr->src1.slot) < 0) {
        return false;
    }
    return emit_store_or_push_dst(state, &instr->dst, instr->line);
}

static bool emit_array_set_instruction(CodegenState *state,
                                       const IRInstr *instr)
{
    int storage = 0;
    bool is_local = false;
    if (!resolve_array_storage(state, &instr->dst, &storage, &is_local)) {
        report_codegen_error(state, instr->line, "internal error",
                             "invalid IR array operand");
        return false;
    }
    if (instr->src1.kind != IR_OPERAND_TEMP
        || instr->src2.kind != IR_OPERAND_TEMP) {
        report_codegen_error(state, instr->line, "internal error",
                             "array assignment operand is not a temporary");
        return false;
    }
    if (!pop_expected_temp(state, instr->src2.temp_id, instr->line)
        || !pop_expected_temp(state, instr->src1.temp_id, instr->line)) {
        return false;
    }
    return emit_array_op(state, OP_ARRAY_SET, instr->line, storage, is_local,
                         instr->dst.slot) >= 0;
}

static bool emit_array_length_instruction(CodegenState *state,
                                          const IRInstr *instr)
{
    int storage = 0;
    bool is_local = false;
    if (!resolve_array_storage(state, &instr->src1, &storage, &is_local)) {
        report_codegen_error(state, instr->line, "internal error",
                             "invalid IR array operand");
        return false;
    }
    if (emit_array_op(state, OP_ARRAY_LEN, instr->line, storage, is_local,
                      instr->src1.slot) < 0) {
        return false;
    }
    return emit_store_or_push_dst(state, &instr->dst, instr->line);
}

static bool emit_call_instruction(CodegenState *state, const IRInstr *instr)
{
    if (instr->function_index < 0
        || (size_t)instr->function_index >= state->ir->function_count) {
        report_codegen_error(state, instr->line, "internal error",
                             "invalid IR call target");
        return false;
    }
    const size_t index = (size_t)instr->function_index;
    const IRFunction *target = &state->ir->functions[index];
    if (instr->arg_count != target->param_count) {
        report_codegen_error(state, instr->line, "internal error",
                             "IR call argument count mismatch");
        return false;
    }
    if (instr->arg_count > 0 && instr->args == NULL) {
        report_codegen_error(state, instr->line, "internal error",
                             "IR call is missing argument operands");
        return false;
    }
    const bool returns_value = target->return_type != VALUE_TYPE_VOID;
    if (!returns_value && instr->dst.kind != IR_OPERAND_NONE) {
        report_codegen_error(state, instr->line, "internal error",
                             "void call has a destination operand");
        return false;
    }
    if (instr->arg_count > 0 && instr->args[0].kind == IR_OPERAND_TEMP) {
        for (size_t i = instr->arg_count; i > 0; --i) {
            if (instr->args[i - 1].kind != IR_OPERAND_TEMP
                || !pop_expected_temp(state, instr->args[i - 1].temp_id,
                                      instr->line)) {
                return false;
            }
        }
    } else {
        for (size_t i = 0; i < instr->arg_count; ++i) {
            if (!emit_load_operand(state, &instr->args[i], instr->line)) {
                return false;
            }
        }
    }
    const bool discard = returns_value
                      && instr->dst.kind == IR_OPERAND_NONE;
    if (emit_vm_full(state, OP_CALL, (int64_t)index, instr->line, -1,
                     instr->function_index, discard) < 0) {
        return false;
    }
    if (instr->dst.kind == IR_OPERAND_TEMP) {
        if (!returns_value) {
            report_codegen_error(state, instr->line, "internal error",
                                 "void call has a temporary destination");
            return false;
        }
        return push_temp(state, instr->dst.temp_id, instr->line);
    }
    if (instr->dst.kind == IR_OPERAND_VAR) {
        if (!returns_value) {
            report_codegen_error(state, instr->line, "internal error",
                                 "void call has a variable destination");
            return false;
        }
        return emit_store_or_push_dst(state, &instr->dst, instr->line);
    }
    if (instr->dst.kind == IR_OPERAND_NONE) return true;
    report_codegen_error(state, instr->line, "internal error",
                         "invalid IR call destination");
    return false;
}

static bool emit_builtin_instruction(CodegenState *state, const IRInstr *instr)
{
    OpCode op;
    switch (instr->kind) {
        case IR_BUILTIN_INPUT: op = OP_BUILTIN_INPUT; break;
        case IR_BUILTIN_EOF: op = OP_BUILTIN_EOF; break;
        case IR_BUILTIN_TO_INT: op = OP_BUILTIN_TO_INT; break;
        case IR_BUILTIN_TO_STRING: op = OP_BUILTIN_TO_STRING; break;
        case IR_BUILTIN_LENGTH: op = OP_BUILTIN_LENGTH; break;
        default:
            report_codegen_error(state, instr->line, "internal error",
                                 "invalid built-in IR instruction");
            return false;
    }
    if (instr->kind == IR_BUILTIN_TO_INT
        || instr->kind == IR_BUILTIN_TO_STRING
        || instr->kind == IR_BUILTIN_LENGTH) {
        if (!emit_load_operand(state, &instr->src1, instr->line)) {
            return false;
        }
    }
    if (emit_vm(state, op, 0, instr->line) < 0) return false;
    return emit_store_or_push_dst(state, &instr->dst, instr->line);
}

static bool emit_return_instruction(CodegenState *state, const IRInstr *instr)
{
    if (state->current_function < 0) {
        report_codegen_error(state, instr->line, "internal error",
                             "return instruction outside a function");
        return false;
    }
    const IRFunction *function = &state->ir->functions[state->current_function];
    if (function->return_type == VALUE_TYPE_VOID) {
        if (instr->src1.kind != IR_OPERAND_NONE) {
            report_codegen_error(state, instr->line, "internal error",
                                 "void return has a value operand");
            return false;
        }
        if (state->temp_depth != 0) {
            report_codegen_error(state, instr->line, "internal error",
                                 "unbalanced temporary stack at void return");
            return false;
        }
        return emit_vm(state, OP_RETURN, 0, instr->line) >= 0;
    }
    if (!emit_load_operand(state, &instr->src1, instr->line)) return false;
    if (state->temp_depth != 0) {
        report_codegen_error(state, instr->line, "internal error",
                             "unbalanced temporary stack at value return");
        return false;
    }
    if (function->return_type == VALUE_TYPE_BOOL
        && emit_vm(state, OP_NORMALIZE_BOOL, 0, instr->line) < 0) {
        return false;
    }
    return emit_vm(state, OP_RETURN_VALUE, 0, instr->line) >= 0;
}

static bool append_patch(CodegenState *state, size_t instr_index,
                         int target_label, int line)
{
    if (*state->patch_count >= *state->patch_capacity) {
        size_t new_capacity = *state->patch_capacity == 0
                            ? 8 : *state->patch_capacity * 2;
        if (new_capacity <= *state->patch_capacity
            || new_capacity > SIZE_MAX / sizeof **state->patches) {
            report_codegen_error(state, line, "internal error",
                                 "too many jump patches");
            return false;
        }
        JumpPatch *grown = realloc(*state->patches,
                                   new_capacity * sizeof *grown);
        if (grown == NULL) {
            report_codegen_error(state, line, "internal error",
                                 "out of memory while patching jumps");
            return false;
        }
        *state->patches = grown;
        *state->patch_capacity = new_capacity;
    }
    (*state->patches)[(*state->patch_count)++] = (JumpPatch){
        .instr_index = instr_index,
        .target_label = target_label,
        .line = line
    };
    return true;
}

static bool emit_stream(CodegenState *state, const IRInstr *instructions,
                        size_t count)
{
    for (size_t i = 0; i < count; ++i) {
        const IRInstr *instr = &instructions[i];
        state->current_source_index = instr->source_index;
        switch (instr->kind) {
            case IR_NOP:
                break;
            case IR_COPY:
                if (!emit_load_operand(state, &instr->src1, instr->line)
                    || !emit_store_or_push_dst(state, &instr->dst, instr->line)) {
                    return false;
                }
                break;
            case IR_UNARY: {
                const OpCode op = instr->unary_op == IR_UNARY_NEGATE
                                ? OP_NEGATE : OP_NOT;
                if (!emit_load_operand(state, &instr->src1, instr->line)
                    || emit_vm(state, op, 0, instr->line) < 0
                    || !emit_store_or_push_dst(state, &instr->dst, instr->line)) {
                    return false;
                }
                break;
            }
            case IR_BINARY:
                if (instr->src2.kind == IR_OPERAND_TEMP) {
                    if (instr->src1.kind != IR_OPERAND_TEMP
                        || !pop_expected_temp(state, instr->src2.temp_id, instr->line)
                        || !pop_expected_temp(state, instr->src1.temp_id, instr->line)) {
                        return false;
                    }
                } else {
                    if (!emit_load_operand(state, &instr->src1, instr->line)
                        || !emit_load_operand(state, &instr->src2, instr->line)) {
                        return false;
                    }
                }
                if (emit_vm(state, binary_opcode(instr->binary_op), 0, instr->line) < 0
                    || !emit_store_or_push_dst(state, &instr->dst, instr->line)) {
                    return false;
                }
                break;
            case IR_PRINT:
                if (!emit_load_operand(state, &instr->src1, instr->line)
                    || emit_vm(state, OP_PRINT, 0, instr->line) < 0) {
                    return false;
                }
                break;
            case IR_LABEL:
                if (state->temp_depth != 0) {
                    report_codegen_error(state, instr->line, "internal error",
                                         "unbalanced temporary stack at IR label");
                    return false;
                }
                if (instr->label < 1 || (size_t)instr->label >= state->label_slots) {
                    report_codegen_error(state, instr->line, "internal error",
                                         "invalid IR label");
                    return false;
                }
                state->label_addrs[instr->label] = state->count;
                state->label_bound[instr->label] = true;
                break;
            case IR_JUMP: {
                if (state->temp_depth != 0) {
                    report_codegen_error(state, instr->line, "internal error",
                                         "unbalanced temporary stack at IR jump");
                    return false;
                }
                const int idx = emit_vm(state, OP_JUMP, -1, instr->line);
                if (idx < 0
                    || !append_patch(state, (size_t)idx, instr->label,
                                     instr->line)) {
                    return false;
                }
                break;
            }
            case IR_JUMP_IF_FALSE: {
                if (!emit_load_operand(state, &instr->src1, instr->line)) {
                    return false;
                }
                if (state->temp_depth != 0) {
                    report_codegen_error(state, instr->line, "internal error",
                                         "unbalanced temporary stack at IR conditional jump");
                    return false;
                }
                const int idx = emit_vm(state, OP_JUMP_IF_FALSE, -1, instr->line);
                if (idx < 0
                    || !append_patch(state, (size_t)idx, instr->label,
                                     instr->line)) {
                    return false;
                }
                break;
            }
            case IR_CALL:
                if (!emit_call_instruction(state, instr)) return false;
                break;
            case IR_RETURN:
                if (!emit_return_instruction(state, instr)) return false;
                break;
            case IR_ARRAY_NEW:
                if (!emit_array_new_instruction(state, instr)) return false;
                break;
            case IR_ARRAY_GET:
                if (!emit_array_get_instruction(state, instr)) return false;
                break;
            case IR_ARRAY_SET:
                if (!emit_array_set_instruction(state, instr)) return false;
                break;
            case IR_ARRAY_LENGTH:
                if (!emit_array_length_instruction(state, instr)) return false;
                break;
            case IR_BUILTIN_INPUT:
            case IR_BUILTIN_EOF:
            case IR_BUILTIN_TO_INT:
            case IR_BUILTIN_TO_STRING:
            case IR_BUILTIN_LENGTH:
                if (!emit_builtin_instruction(state, instr)) return false;
                break;
        }
    }
    return true;
}

void vm_functions_free(VMFunction *functions, size_t count)
{
    if (functions == NULL) return;
    for (size_t i = 0; i < count; ++i) {
        free(functions[i].params);
    }
    free(functions);
}

bool codegen_generate(const IRProgram *ir, Instruction *code, size_t max_code,
                      size_t *out_count, VMConstantPool *constants,
                      VMFunction **out_functions, size_t *out_function_count,
                      int end_line, const char *source_path)
{
    if (ir == NULL || code == NULL || out_count == NULL || constants == NULL
        || out_functions == NULL || out_function_count == NULL) return false;
    if (ir->string_count > 0 && ir->strings == NULL) return false;
    *out_count = 0;
    *out_functions = NULL;
    *out_function_count = 0;

    const size_t label_slots = (size_t)(ir->next_label > 1 ? ir->next_label : 2);
    const size_t temp_cap = (size_t)(ir->next_temp > 1 ? ir->next_temp : 2);

    size_t *label_addrs = calloc(label_slots, sizeof *label_addrs);
    bool *label_bound = calloc(label_slots, sizeof *label_bound);
    int *temp_stack = malloc(temp_cap * sizeof *temp_stack);
    JumpPatch *patches = NULL;
    size_t patch_count = 0;
    size_t patch_capacity = 0;
    VMFunction *functions = NULL;
    if (ir->function_count > 0) {
        functions = calloc(ir->function_count, sizeof *functions);
    }
    if (label_addrs == NULL || label_bound == NULL || temp_stack == NULL
        || (ir->function_count > 0 && functions == NULL)) {
        free(label_addrs);
        free(label_bound);
        free(temp_stack);
        free(functions);
        fprintf(stderr, "out of memory\n");
        return false;
    }

    bool ok = true;
    for (size_t f = 0; ok && f < ir->function_count; ++f) {
        const IRFunction *source = &ir->functions[f];
        VMFunction *target = &functions[f];
        snprintf(target->name, sizeof target->name, "%s", source->name);
        target->source_index = source->source_index;
        target->return_type = source->return_type;
        target->first_slot = source->first_slot;
        target->slot_count = source->slot_count;
        target->scratch_base_slot = source->scratch_base_slot;
        target->scratch_slot_count = source->scratch_slot_count;
        target->frame_slot_count = source->slot_count + source->scratch_slot_count;
        target->end_line = source->end_line;
        target->entry_pc = 0;
        target->param_count = source->param_count;
        if (source->param_count > 0) {
            target->params = calloc(source->param_count,
                                    sizeof *target->params);
            if (target->params == NULL) {
                ok = false;
                break;
            }
        }
        for (size_t p = 0; ok && p < source->param_count; ++p) {
            const IRParam *param = &source->params[p];
            const int local_slot = param->slot - source->first_slot;
            if (local_slot < 0 || local_slot >= source->slot_count) {
                const CodegenState error_state = {
                    .source_path = source_path != NULL ? source_path : "<input>",
                    .ir = ir,
                    .current_source_index = source->source_index
                };
                report_codegen_error(&error_state, param->line, "internal error",
                                     "function parameter is outside its frame");
                ok = false;
                break;
            }
            VMParam *target_param = &target->params[p];
            snprintf(target_param->name, sizeof target_param->name, "%s",
                     param->name);
            target_param->type = param->type;
            target_param->is_array = param->is_array;
            target_param->local_slot = local_slot;
            target_param->original_slot = param->slot;
            target_param->line = param->line;
        }
    }

    CodegenState state = {
        .code = code,
        .max_code = max_code,
        .count = 0,
        .source_path = source_path != NULL ? source_path : "<input>",
        .ir = ir,
        .current_source_index = ir->entry_source_index >= 0
                              ? ir->entry_source_index : 0,
        .temp_stack = temp_stack,
        .temp_capacity = temp_cap,
        .temp_depth = 0,
        .current_function = -1,
        .functions = functions,
        .function_count = ir->function_count,
        .label_addrs = label_addrs,
        .label_bound = label_bound,
        .label_slots = label_slots,
        .patches = &patches,
        .patch_count = &patch_count,
        .patch_capacity = &patch_capacity
    };

    for (size_t i = 0; ok && i < ir->string_count; ++i) {
        size_t index = 0;
        if (!vm_constant_pool_add(constants, ir->strings[i].bytes,
                                  ir->strings[i].length, &index)
            || index != i) {
            ok = false;
        }
    }

    if (ok) {
        state.current_function = -1;
        state.temp_depth = 0;
        if (!emit_stream(&state, ir->instructions, ir->count)
            || state.temp_depth != 0) {
            if (state.temp_depth != 0) {
                report_codegen_error(&state, end_line, "internal error",
                                     "unbalanced temporary stack at end of IR");
            }
            ok = false;
        }
    }
    if (ok) {
        state.current_source_index = ir->entry_source_index >= 0
                                   ? ir->entry_source_index : 0;
        if (emit_vm(&state, OP_HALT, 0, end_line) < 0) ok = false;
    }

    for (size_t f = 0; ok && f < ir->function_count; ++f) {
        const IRFunction *source = &ir->functions[f];
        functions[f].entry_pc = state.count;
        state.current_function = (int)f;
        state.current_source_index = source->source_index;
        state.temp_depth = 0;
        if (!emit_stream(&state, source->instructions, source->count)) {
            ok = false;
            break;
        }
        if (state.temp_depth != 0) {
            report_codegen_error(&state, source->end_line, "internal error",
                                 "unbalanced temporary stack at end of function");
            ok = false;
            break;
        }
        if (source->return_type == VALUE_TYPE_VOID) {
            if (emit_vm(&state, OP_RETURN, 0, source->end_line) < 0) {
                ok = false;
            }
        } else {
            if (emit_vm(&state, OP_RETURN_MISSING, 0, source->end_line) < 0) {
                ok = false;
            }
        }
    }
    state.current_function = -1;

    for (size_t i = 0; ok && i < patch_count; ++i) {
        const JumpPatch *patch = &patches[i];
        if (patch->target_label < 1 || (size_t)patch->target_label >= label_slots
            || !label_bound[patch->target_label]) {
            state.current_source_index = code[patch->instr_index].source_index;
            report_codegen_error(&state, patch->line, "internal error",
                                 "jump to unbound IR label");
            ok = false;
            break;
        }
        code[patch->instr_index].operand =
            (int64_t)label_addrs[patch->target_label];
    }

    free(patches);
    free(label_addrs);
    free(label_bound);
    free(temp_stack);

    if (!ok) {
        vm_constant_pool_free(constants);
        vm_functions_free(functions, ir->function_count);
        return false;
    }
    *out_count = state.count;
    *out_functions = functions;
    *out_function_count = ir->function_count;
    return true;
}
