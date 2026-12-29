#include "opt.h"
#include "eval.h"

#include <stdlib.h>
#include <string.h>

static EvalUnaryOp to_eval_unary(IRUnaryOp op)
{
    return op == IR_UNARY_NEGATE ? EVAL_UNARY_NEGATE : EVAL_UNARY_NOT;
}

static EvalBinaryOp to_eval_binary(IRBinaryOp op)
{
    switch (op) {
        case IR_BINARY_ADD: return EVAL_BINARY_ADD;
        case IR_BINARY_SUBTRACT: return EVAL_BINARY_SUBTRACT;
        case IR_BINARY_MULTIPLY: return EVAL_BINARY_MULTIPLY;
        case IR_BINARY_DIVIDE: return EVAL_BINARY_DIVIDE;
        case IR_BINARY_REMAINDER: return EVAL_BINARY_REMAINDER;
        case IR_BINARY_EQUAL: return EVAL_BINARY_EQUAL;
        case IR_BINARY_NOT_EQUAL: return EVAL_BINARY_NOT_EQUAL;
        case IR_BINARY_LESS: return EVAL_BINARY_LESS;
        case IR_BINARY_LESS_EQUAL: return EVAL_BINARY_LESS_EQUAL;
        case IR_BINARY_GREATER: return EVAL_BINARY_GREATER;
        case IR_BINARY_GREATER_EQUAL: return EVAL_BINARY_GREATER_EQUAL;
        case IR_BINARY_CONCAT:
        case IR_BINARY_STRING_EQUAL:
        case IR_BINARY_STRING_NOT_EQUAL:
            return EVAL_BINARY_ADD; /* String operations are never folded. */
    }
    return EVAL_BINARY_ADD;
}

static bool is_string_binary(IRBinaryOp op)
{
    return op == IR_BINARY_CONCAT || op == IR_BINARY_STRING_EQUAL
           || op == IR_BINARY_STRING_NOT_EQUAL;
}

static bool is_boolean_binary(IRBinaryOp op)
{
    switch (op) {
        case IR_BINARY_EQUAL:
        case IR_BINARY_NOT_EQUAL:
        case IR_BINARY_STRING_EQUAL:
        case IR_BINARY_STRING_NOT_EQUAL:
        case IR_BINARY_LESS:
        case IR_BINARY_LESS_EQUAL:
        case IR_BINARY_GREATER:
        case IR_BINARY_GREATER_EQUAL:
            return true;
        default:
            return false;
    }
}

static bool operand_const_value(const IROperand *op, const bool *is_const,
                                const int64_t *const_val, const bool *const_bool,
                                int64_t *out_val, bool *out_bool)
{
    if (op->kind == IR_OPERAND_CONST) {
        *out_val = op->value;
        *out_bool = op->is_bool;
        return true;
    }
    if (op->kind == IR_OPERAND_TEMP && is_const[op->temp_id]) {
        *out_val = const_val[op->temp_id];
        *out_bool = const_bool[op->temp_id];
        return true;
    }
    return false;
}

static bool is_same_temp(const IROperand *op, int temp_id)
{
    return op->kind == IR_OPERAND_TEMP && op->temp_id == temp_id;
}

static void count_temp_uses(const IRInstr *instructions, size_t count,
                            int *use_count, size_t num_temps)
{
    memset(use_count, 0, num_temps * sizeof *use_count);
    for (size_t i = 0; i < count; ++i) {
        const IRInstr *instr = &instructions[i];
        switch (instr->kind) {
            case IR_COPY:
            case IR_UNARY:
            case IR_PRINT:
            case IR_JUMP_IF_FALSE:
                if (instr->src1.kind == IR_OPERAND_TEMP) {
                    ++use_count[instr->src1.temp_id];
                }
                break;
            case IR_BINARY:
                if (instr->src1.kind == IR_OPERAND_TEMP) {
                    ++use_count[instr->src1.temp_id];
                }
                if (instr->src2.kind == IR_OPERAND_TEMP) {
                    ++use_count[instr->src2.temp_id];
                }
                break;
            case IR_CALL:
                for (size_t a = 0; a < instr->arg_count; ++a) {
                    if (instr->args[a].kind == IR_OPERAND_TEMP) {
                        ++use_count[instr->args[a].temp_id];
                    }
                }
                break;
            case IR_ARRAY_NEW:
                for (size_t a = 0; a < instr->arg_count; ++a) {
                    if (instr->args[a].kind == IR_OPERAND_TEMP) {
                        ++use_count[instr->args[a].temp_id];
                    }
                }
                break;
            case IR_ARRAY_GET:
                if (instr->src2.kind == IR_OPERAND_TEMP) {
                    ++use_count[instr->src2.temp_id];
                }
                break;
            case IR_ARRAY_SET:
                if (instr->src1.kind == IR_OPERAND_TEMP) {
                    ++use_count[instr->src1.temp_id];
                }
                if (instr->src2.kind == IR_OPERAND_TEMP) {
                    ++use_count[instr->src2.temp_id];
                }
                break;
            case IR_ARRAY_LENGTH:
                break;
            case IR_BUILTIN_INPUT:
            case IR_BUILTIN_EOF:
                break;
            case IR_BUILTIN_TO_INT:
            case IR_BUILTIN_TO_STRING:
            case IR_BUILTIN_LENGTH:
                if (instr->src1.kind == IR_OPERAND_TEMP) {
                    ++use_count[instr->src1.temp_id];
                }
                break;
            case IR_RETURN:
                if (instr->src1.kind == IR_OPERAND_TEMP) {
                    ++use_count[instr->src1.temp_id];
                }
                break;
            case IR_NOP:
            case IR_LABEL:
            case IR_JUMP:
                break;
        }
    }
}

static void compact_nops(IRInstr *instructions, size_t *count)
{
    size_t write = 0;
    for (size_t read = 0; read < *count; ++read) {
        if (instructions[read].kind != IR_NOP) {
            if (write != read) {
                instructions[write] = instructions[read];
            }
            ++write;
        }
    }
    *count = write;
}

static void optimize_stream(IRProgram *ir, IRInstr *instructions,
                            size_t *count, const size_t num_temps,
                            bool *is_const, int64_t *const_val,
                            bool *const_bool, int *use_count)
{
    (void)ir;
    if (*count == 0) return;
    bool changed;
    do {
        changed = false;
        memset(is_const, 0, num_temps * sizeof *is_const);

        /* 1. Constant folding within each basic block. */
        for (size_t i = 0; i < *count; ++i) {
            IRInstr *instr = &instructions[i];
            switch (instr->kind) {
                case IR_LABEL:
                case IR_JUMP:
                case IR_JUMP_IF_FALSE:
                    memset(is_const, 0, num_temps * sizeof *is_const);
                    break;
                case IR_COPY: {
                    int64_t v = 0;
                    bool vb = false;
                    const bool known = operand_const_value(&instr->src1, is_const,
                                                           const_val, const_bool, &v, &vb);
                    if (known && instr->src1.kind == IR_OPERAND_TEMP) {
                        instr->src1 = ir_const(v, vb);
                        changed = true;
                    }
                    if (instr->dst.kind == IR_OPERAND_TEMP) {
                        const int id = instr->dst.temp_id;
                        is_const[id] = known;
                        const_val[id] = v;
                        const_bool[id] = vb;
                    }
                    break;
                }
                case IR_UNARY: {
                    int64_t v = 0;
                    bool vb = false;
                    int64_t res = 0;
                    if (operand_const_value(&instr->src1, is_const, const_val, const_bool, &v, &vb)
                        && evaluate_unary(to_eval_unary(instr->unary_op), v, &res) == EVAL_OK) {
                        const bool res_bool = (instr->unary_op == IR_UNARY_NOT);
                        instr->kind = IR_COPY;
                        instr->src1 = ir_const(res, res_bool);
                        if (instr->dst.kind == IR_OPERAND_TEMP) {
                            const int id = instr->dst.temp_id;
                            is_const[id] = true;
                            const_val[id] = res;
                            const_bool[id] = res_bool;
                        }
                        changed = true;
                    } else if (instr->dst.kind == IR_OPERAND_TEMP) {
                        is_const[instr->dst.temp_id] = false;
                    }
                    break;
                }
                case IR_BINARY: {
                    int64_t v1 = 0;
                    int64_t v2 = 0;
                    bool b1 = false;
                    bool b2 = false;
                    int64_t res = 0;
                    if (!is_string_binary(instr->binary_op)
                        && operand_const_value(&instr->src1, is_const, const_val, const_bool, &v1, &b1)
                        && operand_const_value(&instr->src2, is_const, const_val, const_bool, &v2, &b2)
                        && evaluate_binary(to_eval_binary(instr->binary_op), v1, v2, &res) == EVAL_OK) {
                        const bool res_bool = is_boolean_binary(instr->binary_op);
                        instr->kind = IR_COPY;
                        instr->src1 = ir_const(res, res_bool);
                        memset(&instr->src2, 0, sizeof instr->src2);
                        if (instr->dst.kind == IR_OPERAND_TEMP) {
                            const int id = instr->dst.temp_id;
                            is_const[id] = true;
                            const_val[id] = res;
                            const_bool[id] = res_bool;
                        }
                        changed = true;
                    } else if (instr->dst.kind == IR_OPERAND_TEMP) {
                        is_const[instr->dst.temp_id] = false;
                    }
                    break;
                }
                case IR_CALL:
                    if (instr->dst.kind == IR_OPERAND_TEMP) {
                        is_const[instr->dst.temp_id] = false;
                    }
                    break;
                case IR_ARRAY_NEW:
                case IR_ARRAY_SET:
                    break;
                case IR_ARRAY_GET:
                case IR_ARRAY_LENGTH:
                case IR_BUILTIN_INPUT:
                case IR_BUILTIN_EOF:
                case IR_BUILTIN_TO_INT:
                case IR_BUILTIN_TO_STRING:
                case IR_BUILTIN_LENGTH:
                    if (instr->dst.kind == IR_OPERAND_TEMP) {
                        is_const[instr->dst.temp_id] = false;
                    }
                    break;
                case IR_RETURN:
                    memset(is_const, 0, num_temps * sizeof *is_const);
                    break;
                case IR_NOP:
                case IR_PRINT:
                    break;
            }
        }

        /* 2. Dead temporary elimination for pure copies. */
        count_temp_uses(instructions, *count, use_count, num_temps);
        for (size_t i = 0; i < *count; ++i) {
            IRInstr *instr = &instructions[i];
            if (instr->kind == IR_COPY
                && instr->dst.kind == IR_OPERAND_TEMP
                && use_count[instr->dst.temp_id] == 0) {
                instr->kind = IR_NOP;
                changed = true;
            }
        }

        /* 3. Adjacent single-use temporary copy propagation. */
        for (size_t i = 0; i + 1 < *count; ++i) {
            IRInstr *cur = &instructions[i];
            IRInstr *nxt = &instructions[i + 1];
            if (cur->kind != IR_COPY || cur->dst.kind != IR_OPERAND_TEMP) continue;
            if (cur->src1.kind != IR_OPERAND_CONST && cur->src1.kind != IR_OPERAND_VAR) continue;
            const int tid = cur->dst.temp_id;
            if (use_count[tid] != 1) continue;

            switch (nxt->kind) {
                case IR_COPY:
                case IR_UNARY:
                case IR_PRINT:
                case IR_JUMP_IF_FALSE:
                    if (is_same_temp(&nxt->src1, tid)) {
                        nxt->src1 = cur->src1;
                        cur->kind = IR_NOP;
                        changed = true;
                    }
                    break;
                case IR_RETURN:
                    if (is_same_temp(&nxt->src1, tid)) {
                        nxt->src1 = cur->src1;
                        cur->kind = IR_NOP;
                        changed = true;
                    }
                    break;
                case IR_BINARY:
                    if (is_same_temp(&nxt->src1, tid)
                        && !is_same_temp(&nxt->src2, tid)
                        && nxt->src2.kind != IR_OPERAND_TEMP) {
                        nxt->src1 = cur->src1;
                        cur->kind = IR_NOP;
                        changed = true;
                    } else if (is_same_temp(&nxt->src2, tid)
                               && !is_same_temp(&nxt->src1, tid)) {
                        nxt->src2 = cur->src1;
                        cur->kind = IR_NOP;
                        changed = true;
                    }
                    break;
                case IR_CALL:
                case IR_ARRAY_NEW:
                case IR_ARRAY_GET:
                case IR_ARRAY_SET:
                case IR_ARRAY_LENGTH:
                case IR_BUILTIN_INPUT:
                case IR_BUILTIN_EOF:
                case IR_BUILTIN_TO_INT:
                case IR_BUILTIN_TO_STRING:
                case IR_BUILTIN_LENGTH:
                case IR_NOP:
                case IR_LABEL:
                case IR_JUMP:
                    break;
            }
        }

        compact_nops(instructions, count);
    } while (changed);
}

bool ir_optimize(IRProgram *ir)
{
    if (!ir_validate(ir)) return false;
    bool any = ir->count > 0;
    for (size_t f = 0; !any && f < ir->function_count; ++f) {
        if (ir->functions[f].count > 0) any = true;
    }
    if (!any) return true;

    const size_t num_temps = (size_t)(ir->next_temp > 1 ? ir->next_temp : 2);
    bool *is_const = calloc(num_temps, sizeof *is_const);
    int64_t *const_val = calloc(num_temps, sizeof *const_val);
    bool *const_bool = calloc(num_temps, sizeof *const_bool);
    int *use_count = calloc(num_temps, sizeof *use_count);
    if (is_const == NULL || const_val == NULL || const_bool == NULL || use_count == NULL) {
        free(is_const);
        free(const_val);
        free(const_bool);
        free(use_count);
        return false;
    }

    optimize_stream(ir, ir->instructions, &ir->count, num_temps,
                    is_const, const_val, const_bool, use_count);
    for (size_t f = 0; f < ir->function_count; ++f) {
        optimize_stream(ir, ir->functions[f].instructions,
                        &ir->functions[f].count, num_temps,
                        is_const, const_val, const_bool, use_count);
    }

    free(is_const);
    free(const_val);
    free(const_bool);
    free(use_count);
    return ir_validate(ir);
}
