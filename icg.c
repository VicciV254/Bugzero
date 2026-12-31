#include "icg.h"

#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static IRUnaryOp map_unary_op(UnaryOp op)
{
    return op == UNARY_NEGATE ? IR_UNARY_NEGATE : IR_UNARY_NOT;
}

static bool is_string_operand(const Expr *expr)
{
    return expr != NULL && expr->type == VALUE_TYPE_STRING;
}

static IRBinaryOp map_binary_op(const Expr *expr)
{
    switch (expr->binary_op) {
        case BINARY_ADD:
            return (expr->type == VALUE_TYPE_STRING || is_string_operand(expr->left)
                    || is_string_operand(expr->right))
                   ? IR_BINARY_CONCAT : IR_BINARY_ADD;
        case BINARY_SUBTRACT: return IR_BINARY_SUBTRACT;
        case BINARY_MULTIPLY: return IR_BINARY_MULTIPLY;
        case BINARY_DIVIDE: return IR_BINARY_DIVIDE;
        case BINARY_REMAINDER: return IR_BINARY_REMAINDER;
        case BINARY_EQUAL:
            return (is_string_operand(expr->left) || is_string_operand(expr->right))
                   ? IR_BINARY_STRING_EQUAL : IR_BINARY_EQUAL;
        case BINARY_NOT_EQUAL:
            return (is_string_operand(expr->left) || is_string_operand(expr->right))
                   ? IR_BINARY_STRING_NOT_EQUAL : IR_BINARY_NOT_EQUAL;
        case BINARY_LESS: return IR_BINARY_LESS;
        case BINARY_LESS_EQUAL: return IR_BINARY_LESS_EQUAL;
        case BINARY_GREATER: return IR_BINARY_GREATER;
        case BINARY_GREATER_EQUAL: return IR_BINARY_GREATER_EQUAL;
        case BINARY_LOGICAL_AND:
        case BINARY_LOGICAL_OR:
            return IR_BINARY_ADD; /* Lowered with branches before mapping. */
    }
    return IR_BINARY_ADD;
}

static bool is_compound_expr(const Expr *expr)
{
    return expr != NULL && (expr->kind == EXPR_UNARY || expr->kind == EXPR_BINARY
                            || expr->kind == EXPR_CALL || expr->kind == EXPR_INDEX);
}

static bool expr_has_control_flow(const Expr *expr)
{
    if (expr == NULL) return false;
    switch (expr->kind) {
        case EXPR_UNARY:
            return expr_has_control_flow(expr->left);
        case EXPR_BINARY:
            if (expr->binary_op == BINARY_LOGICAL_AND
                || expr->binary_op == BINARY_LOGICAL_OR) return true;
            return expr_has_control_flow(expr->left)
                   || expr_has_control_flow(expr->right);
        case EXPR_CALL:
            for (size_t i = 0; i < expr->argument_count; ++i) {
                if (expr_has_control_flow(expr->arguments[i])) return true;
            }
            return false;
        case EXPR_INTEGER:
        case EXPR_BOOLEAN:
        case EXPR_STRING:
        case EXPR_IDENTIFIER:
            return false;
        case EXPR_INDEX:
            return expr_has_control_flow(expr->index);
    }
    return false;
}

static IROperand ir_none(void)
{
    IROperand op;
    memset(&op, 0, sizeof op);
    op.kind = IR_OPERAND_NONE;
    op.slot = -1;
    return op;
}

static bool emit_copy(IRProgram *ir, IROperand dst, IROperand src, int line)
{
    IRInstr instr;
    memset(&instr, 0, sizeof instr);
    instr.kind = IR_COPY;
    instr.dst = dst;
    instr.src1 = src;
    instr.line = line;
    return ir_emit(ir, instr);
}

static bool emit_unary(IRProgram *ir, IROperand dst, IRUnaryOp op, IROperand src, int line)
{
    IRInstr instr;
    memset(&instr, 0, sizeof instr);
    instr.kind = IR_UNARY;
    instr.dst = dst;
    instr.unary_op = op;
    instr.src1 = src;
    instr.line = line;
    return ir_emit(ir, instr);
}

static bool emit_binary(IRProgram *ir, IROperand dst, IRBinaryOp op,
                        IROperand left, IROperand right, int line)
{
    IRInstr instr;
    memset(&instr, 0, sizeof instr);
    instr.kind = IR_BINARY;
    instr.dst = dst;
    instr.binary_op = op;
    instr.src1 = left;
    instr.src2 = right;
    instr.line = line;
    return ir_emit(ir, instr);
}

static bool emit_print(IRProgram *ir, IROperand src, int line)
{
    IRInstr instr;
    memset(&instr, 0, sizeof instr);
    instr.kind = IR_PRINT;
    instr.src1 = src;
    instr.line = line;
    return ir_emit(ir, instr);
}

static bool emit_label(IRProgram *ir, int label, int line)
{
    IRInstr instr;
    memset(&instr, 0, sizeof instr);
    instr.kind = IR_LABEL;
    instr.label = label;
    instr.line = line;
    return ir_emit(ir, instr);
}

static bool emit_jump(IRProgram *ir, int label, int line)
{
    IRInstr instr;
    memset(&instr, 0, sizeof instr);
    instr.kind = IR_JUMP;
    instr.label = label;
    instr.line = line;
    return ir_emit(ir, instr);
}

static bool emit_jump_if_false(IRProgram *ir, IROperand cond, int label, int line)
{
    IRInstr instr;
    memset(&instr, 0, sizeof instr);
    instr.kind = IR_JUMP_IF_FALSE;
    instr.src1 = cond;
    instr.label = label;
    instr.line = line;
    return ir_emit(ir, instr);
}

static bool emit_return(IRProgram *ir, IROperand value, bool has_value, int line)
{
    IRInstr instr;
    memset(&instr, 0, sizeof instr);
    instr.kind = IR_RETURN;
    instr.src1 = has_value ? value : ir_none();
    instr.line = line;
    return ir_emit(ir, instr);
}

static bool emit_array_new(IRProgram *ir, IROperand dst, ValueType element_type,
                           int64_t length, IROperand *args, size_t arg_count,
                           int line)
{
    IRInstr instr;
    memset(&instr, 0, sizeof instr);
    instr.kind = IR_ARRAY_NEW;
    instr.dst = dst;
    instr.array_element_type = element_type;
    instr.array_length = length;
    instr.args = args;
    instr.arg_count = arg_count;
    instr.line = line;
    return ir_emit(ir, instr);
}

static bool emit_array_get(IRProgram *ir, IROperand dst, IROperand array,
                           IROperand index, int line)
{
    IRInstr instr;
    memset(&instr, 0, sizeof instr);
    instr.kind = IR_ARRAY_GET;
    instr.dst = dst;
    instr.src1 = array;
    instr.src2 = index;
    instr.line = line;
    return ir_emit(ir, instr);
}

static bool emit_array_set(IRProgram *ir, IROperand array, IROperand index,
                           IROperand value, int line)
{
    IRInstr instr;
    memset(&instr, 0, sizeof instr);
    instr.kind = IR_ARRAY_SET;
    instr.dst = array;
    instr.src1 = index;
    instr.src2 = value;
    instr.line = line;
    return ir_emit(ir, instr);
}

static bool emit_array_length(IRProgram *ir, IROperand dst, IROperand array,
                              int line)
{
    IRInstr instr;
    memset(&instr, 0, sizeof instr);
    instr.kind = IR_ARRAY_LENGTH;
    instr.dst = dst;
    instr.src1 = array;
    instr.line = line;
    return ir_emit(ir, instr);
}

static bool emit_builtin(IRProgram *ir, IRInstrKind kind, IROperand dst,
                         IROperand src, bool has_src, int line)
{
    IRInstr instr;
    memset(&instr, 0, sizeof instr);
    instr.kind = kind;
    instr.dst = dst;
    instr.src1 = has_src ? src : ir_none();
    instr.line = line;
    return ir_emit(ir, instr);
}

static IROperand materialize_temp(IRProgram *ir, IROperand value, int line,
                                  bool *ok)
{
    if (value.kind == IR_OPERAND_TEMP) return value;
    const IROperand temp = ir_new_temp(ir);
    if (!emit_copy(ir, temp, value, line)) {
        *ok = false;
        return ir_const(0, false);
    }
    return temp;
}

static IROperand icg_new_scratch(IRProgram *ir, bool *ok)
{
    if (ir->symbol_count > (size_t)INT_MAX) {
        *ok = false;
        return ir_const(0, false);
    }
    const size_t slot = ir->symbol_count++;
    if (ir->active_function >= 0) {
        if ((size_t)ir->active_function >= ir->function_count) {
            *ok = false;
            return ir_const(0, false);
        }
        IRFunction *function = &ir->functions[ir->active_function];
        if (function->scratch_slot_count == 0) {
            function->scratch_base_slot = (int)slot;
            function->scratch_slot_count = 1;
        } else {
            if ((size_t)function->scratch_base_slot
                    + (size_t)function->scratch_slot_count != slot) {
                *ok = false;
                return ir_const(0, false);
            }
            ++function->scratch_slot_count;
        }
    } else {
        ++ir->global_slot_count;
    }
    char name[BUGZERO_IDENTIFIER_MAX + 1];
    snprintf(name, sizeof name, "$tmp%zu", slot);
    return ir_var((int)slot, name);
}

static IROperand icg_expr(const Expr *expr, IRProgram *ir, bool *ok);

static IROperand icg_logical_expr(const Expr *expr, IRProgram *ir, bool *ok)
{
    const bool is_and = expr->binary_op == BINARY_LOGICAL_AND;
    const IROperand result = icg_new_scratch(ir, ok);
    if (!*ok) return ir_const(0, false);

    if (is_and) {
        const int false_label = ir_new_label(ir);
        const int end_label = ir_new_label(ir);
        const IROperand left = icg_expr(expr->left, ir, ok);
        if (!*ok) return ir_const(0, false);
        if (!emit_jump_if_false(ir, left, false_label, expr->line)) {
            *ok = false;
            return ir_const(0, false);
        }
        const IROperand right = icg_expr(expr->right, ir, ok);
        if (!*ok) return ir_const(0, false);
        if (!emit_jump_if_false(ir, right, false_label, expr->line)) {
            *ok = false;
            return ir_const(0, false);
        }
        if (!emit_copy(ir, result, ir_const(1, false), expr->line)
            || !emit_jump(ir, end_label, expr->line)
            || !emit_label(ir, false_label, expr->line)
            || !emit_copy(ir, result, ir_const(0, false), expr->line)
            || !emit_label(ir, end_label, expr->line)) {
            *ok = false;
            return ir_const(0, false);
        }
    } else {
        const int right_label = ir_new_label(ir);
        const int false_label = ir_new_label(ir);
        const int end_label = ir_new_label(ir);
        const IROperand left = icg_expr(expr->left, ir, ok);
        if (!*ok) return ir_const(0, false);
        if (!emit_jump_if_false(ir, left, right_label, expr->line)
            || !emit_copy(ir, result, ir_const(1, false), expr->line)
            || !emit_jump(ir, end_label, expr->line)
            || !emit_label(ir, right_label, expr->line)) {
            *ok = false;
            return ir_const(0, false);
        }
        const IROperand right = icg_expr(expr->right, ir, ok);
        if (!*ok) return ir_const(0, false);
        if (!emit_jump_if_false(ir, right, false_label, expr->line)
            || !emit_copy(ir, result, ir_const(1, false), expr->line)
            || !emit_jump(ir, end_label, expr->line)
            || !emit_label(ir, false_label, expr->line)
            || !emit_copy(ir, result, ir_const(0, false), expr->line)
            || !emit_label(ir, end_label, expr->line)) {
            *ok = false;
            return ir_const(0, false);
        }
    }

    const IROperand dst = ir_new_temp(ir);
    if (!emit_copy(ir, dst, result, expr->line)) {
        *ok = false;
        return ir_const(0, false);
    }
    return dst;
}

static IROperand icg_call_expr(const Expr *expr, IRProgram *ir, bool *ok,
                               bool want_value)
{
    if (!*ok || expr == NULL || expr->kind != EXPR_CALL) {
        *ok = false;
        return ir_const(0, false);
    }
    if (expr->is_length_call) {
        if (expr->argument_count != 1
            || expr->arguments[0]->kind != EXPR_IDENTIFIER) {
            *ok = false;
            return ir_const(0, false);
        }
        const Expr *array = expr->arguments[0];
        IROperand dst;
        if (want_value) {
            dst = ir_new_temp(ir);
        } else {
            dst = icg_new_scratch(ir, ok);
            if (!*ok) return ir_const(0, false);
        }
        if (!emit_array_length(ir, dst, ir_var(array->slot, array->name),
                               expr->line)) {
            *ok = false;
            return ir_const(0, false);
        }
        return want_value ? dst : ir_none();
    }
    if (expr->builtin != BUILTIN_NONE) {
        IRInstrKind kind = IR_BUILTIN_INPUT;
        IROperand src = ir_none();
        bool has_src = false;
        switch (expr->builtin) {
            case BUILTIN_INPUT: kind = IR_BUILTIN_INPUT; break;
            case BUILTIN_EOF: kind = IR_BUILTIN_EOF; break;
            case BUILTIN_TO_INT:
            case BUILTIN_TO_STRING:
            case BUILTIN_LENGTH: {
                if (expr->argument_count != 1) {
                    *ok = false;
                    return ir_const(0, false);
                }
                IROperand value = icg_expr(expr->arguments[0], ir, ok);
                if (!*ok) return ir_const(0, false);
                if (value.kind != IR_OPERAND_TEMP) {
                    const IROperand temp = ir_new_temp(ir);
                    if (!emit_copy(ir, temp, value,
                                   expr->arguments[0]->line)) {
                        *ok = false;
                        return ir_const(0, false);
                    }
                    value = temp;
                }
                src = value;
                has_src = true;
                if (expr->builtin == BUILTIN_TO_INT) {
                    kind = IR_BUILTIN_TO_INT;
                } else if (expr->builtin == BUILTIN_TO_STRING) {
                    kind = IR_BUILTIN_TO_STRING;
                } else {
                    kind = IR_BUILTIN_LENGTH;
                }
                break;
            }
            case BUILTIN_NONE:
                *ok = false;
                return ir_const(0, false);
        }
        IROperand dst;
        if (want_value) {
            dst = ir_new_temp(ir);
        } else {
            dst = icg_new_scratch(ir, ok);
            if (!*ok) return ir_const(0, false);
        }
        if (!emit_builtin(ir, kind, dst, src, has_src, expr->line)) {
            *ok = false;
            return ir_const(0, false);
        }
        return want_value ? dst : ir_none();
    }
    const size_t arg_count = expr->argument_count;
    IROperand *args = NULL;
    if (arg_count > 0) {
        args = calloc(arg_count, sizeof *args);
        if (args == NULL) {
            *ok = false;
            return ir_const(0, false);
        }
    }
    bool has_array_arg = false;
    bool any_control = false;
    for (size_t i = 0; i < arg_count; ++i) {
        if (expr->arguments[i]->is_array) has_array_arg = true;
        if (expr_has_control_flow(expr->arguments[i])) {
            any_control = true;
        }
    }
    for (size_t i = 0; i < arg_count; ++i) {
        const Expr *arg_expr = expr->arguments[i];
        if (has_array_arg && arg_expr->is_array) {
            if (arg_expr->kind != EXPR_IDENTIFIER) {
                *ok = false;
                free(args);
                return ir_const(0, false);
            }
            args[i] = ir_var(arg_expr->slot, arg_expr->name);
            continue;
        }
        IROperand value = icg_expr(arg_expr, ir, ok);
        if (!*ok) {
            free(args);
            return ir_const(0, false);
        }
        if (has_array_arg) {
            const IROperand scratch = icg_new_scratch(ir, ok);
            if (!*ok) {
                free(args);
                return ir_const(0, false);
            }
            if (!emit_copy(ir, scratch, value, arg_expr->line)) {
                *ok = false;
                free(args);
                return ir_const(0, false);
            }
            args[i] = scratch;
        } else if (any_control) {
            const IROperand scratch = icg_new_scratch(ir, ok);
            if (!*ok) {
                free(args);
                return ir_const(0, false);
            }
            if (!emit_copy(ir, scratch, value, arg_expr->line)) {
                *ok = false;
                free(args);
                return ir_const(0, false);
            }
            args[i] = scratch;
        } else {
            if (value.kind != IR_OPERAND_TEMP) {
                const IROperand temp = ir_new_temp(ir);
                if (!emit_copy(ir, temp, value, arg_expr->line)) {
                    *ok = false;
                    free(args);
                    return ir_const(0, false);
                }
                value = temp;
            }
            args[i] = value;
        }
    }
    if (want_value && expr->call_return_type == VALUE_TYPE_VOID) {
        *ok = false;
        free(args);
        return ir_const(0, false);
    }
    IRInstr instr;
    memset(&instr, 0, sizeof instr);
    instr.kind = IR_CALL;
    instr.function_index = expr->function_index;
    instr.line = expr->line;
    instr.args = args;
    instr.arg_count = arg_count;
    if (want_value) {
        instr.dst = ir_new_temp(ir);
    } else {
        instr.dst = ir_none();
    }
    if (!ir_emit(ir, instr)) {
        *ok = false;
        free(args);
        return ir_const(0, false);
    }
    if (want_value) return instr.dst;
    return ir_none();
}

static IROperand icg_expr(const Expr *expr, IRProgram *ir, bool *ok)
{
    if (!*ok || expr == NULL) {
        *ok = false;
        return ir_const(0, false);
    }

    switch (expr->kind) {
        case EXPR_INTEGER:
            return ir_const(expr->value, false);
        case EXPR_BOOLEAN:
            return ir_const(expr->value ? 1 : 0, true);
        case EXPR_STRING: {
            size_t string_id = 0;
            if (!ir_intern_string(ir, expr->string, expr->string_length, &string_id)) {
                *ok = false;
                return ir_const(0, false);
            }
            return ir_string(string_id);
        }
        case EXPR_IDENTIFIER:
            return ir_var(expr->slot, expr->name);
        case EXPR_UNARY: {
            const IROperand operand = icg_expr(expr->left, ir, ok);
            if (!*ok) return ir_const(0, false);
            const IROperand dst = ir_new_temp(ir);
            if (!emit_unary(ir, dst, map_unary_op(expr->unary_op), operand, expr->line)) {
                *ok = false;
            }
            return dst;
        }
        case EXPR_BINARY: {
            if (expr->binary_op == BINARY_LOGICAL_AND
                || expr->binary_op == BINARY_LOGICAL_OR) {
                return icg_logical_expr(expr, ir, ok);
            }
            IROperand left = icg_expr(expr->left, ir, ok);
            if (!*ok) return ir_const(0, false);
            const bool right_has_control_flow = expr_has_control_flow(expr->right);
            if (right_has_control_flow) {
                const IROperand left_scratch = icg_new_scratch(ir, ok);
                if (!*ok) return ir_const(0, false);
                if (!emit_copy(ir, left_scratch, left, expr->left->line)) {
                    *ok = false;
                    return ir_const(0, false);
                }
                left = left_scratch;
            } else if (is_compound_expr(expr->right) && left.kind != IR_OPERAND_TEMP) {
                /* Materialize a leaf left operand into a temporary when the right
                   operand is compound, preserving left-to-right evaluation order. */
                const IROperand temp = ir_new_temp(ir);
                if (!emit_copy(ir, temp, left, expr->left->line)) {
                    *ok = false;
                    return ir_const(0, false);
                }
                left = temp;
            }
            IROperand right = icg_expr(expr->right, ir, ok);
            if (!*ok) return ir_const(0, false);
            if (right_has_control_flow) {
                const IROperand right_scratch = icg_new_scratch(ir, ok);
                if (!*ok) return ir_const(0, false);
                if (!emit_copy(ir, right_scratch, right, expr->right->line)) {
                    *ok = false;
                    return ir_const(0, false);
                }
                right = right_scratch;
            }
            const IROperand dst = ir_new_temp(ir);
            if (!emit_binary(ir, dst, map_binary_op(expr), left, right, expr->line)) {
                *ok = false;
            }
            return dst;
        }
        case EXPR_CALL:
            return icg_call_expr(expr, ir, ok, true);
        case EXPR_INDEX: {
            IROperand index = icg_expr(expr->index, ir, ok);
            if (!*ok) return ir_const(0, false);
            index = materialize_temp(ir, index, expr->index->line, ok);
            if (!*ok) return ir_const(0, false);
            const IROperand dst = ir_new_temp(ir);
            if (!emit_array_get(ir, dst, ir_var(expr->slot, expr->name),
                                index, expr->line)) {
                *ok = false;
                return ir_const(0, false);
            }
            return dst;
        }
    }

    *ok = false;
    return ir_const(0, false);
}

typedef struct IcgLoopContext {
    int break_label;
    int continue_label;
    const struct IcgLoopContext *parent;
} IcgLoopContext;

static bool icg_stmt(const Stmt *stmt, IRProgram *ir,
                     const IcgLoopContext *loops);

static bool icg_array_declaration(const Stmt *stmt, IRProgram *ir)
{
    const size_t count = stmt->array_initializer_count;
    bool any_control = false;
    for (size_t i = 0; i < count; ++i) {
        if (expr_has_control_flow(stmt->array_initializers[i])) {
            any_control = true;
            break;
        }
    }
    IROperand *args = calloc(count, sizeof *args);
    if (args == NULL) return false;
    bool ok = true;
    if (any_control) {
        IROperand *saved = calloc(count, sizeof *saved);
        if (saved == NULL) {
            free(args);
            return false;
        }
        for (size_t i = 0; ok && i < count; ++i) {
            const Expr *init = stmt->array_initializers[i];
            IROperand value = icg_expr(init, ir, &ok);
            if (!ok) break;
            const IROperand scratch = icg_new_scratch(ir, &ok);
            if (!ok) break;
            if (!emit_copy(ir, scratch, value, init->line)) {
                ok = false;
                break;
            }
            saved[i] = scratch;
        }
        for (size_t i = 0; ok && i < count; ++i) {
            const IROperand temp = ir_new_temp(ir);
            if (!emit_copy(ir, temp, saved[i],
                           stmt->array_initializers[i]->line)) {
                ok = false;
                break;
            }
            args[i] = temp;
        }
        free(saved);
    } else {
        for (size_t i = 0; ok && i < count; ++i) {
            const Expr *init = stmt->array_initializers[i];
            IROperand value = icg_expr(init, ir, &ok);
            if (!ok) break;
            value = materialize_temp(ir, value, init->line, &ok);
            if (!ok) break;
            args[i] = value;
        }
    }
    if (!ok) {
        free(args);
        return false;
    }
    if (!emit_array_new(ir, ir_var(stmt->slot, stmt->name),
                         stmt->array_element_type,
                         stmt->resolved_array_length, args, count,
                         stmt->line)) {
        free(args);
        return false;
    }
    return true;
}

static bool icg_index_assignment(const Stmt *stmt, IRProgram *ir)
{
    bool ok = true;
    IROperand index = icg_expr(stmt->index, ir, &ok);
    if (!ok) return false;
    index = materialize_temp(ir, index, stmt->index->line, &ok);
    if (!ok) return false;
    const IROperand array = ir_var(stmt->slot, stmt->name);
    if (expr_has_control_flow(stmt->expr)) {
        const IROperand saved_index = icg_new_scratch(ir, &ok);
        if (!ok || !emit_copy(ir, saved_index, index, stmt->index->line)) {
            return false;
        }
        IROperand value = icg_expr(stmt->expr, ir, &ok);
        if (!ok) return false;
        value = materialize_temp(ir, value, stmt->expr->line, &ok);
        if (!ok) return false;
        const IROperand saved_value = icg_new_scratch(ir, &ok);
        if (!ok || !emit_copy(ir, saved_value, value, stmt->expr->line)) {
            return false;
        }
        const IROperand index_temp = ir_new_temp(ir);
        if (!emit_copy(ir, index_temp, saved_index, stmt->index->line)) {
            return false;
        }
        const IROperand value_temp = ir_new_temp(ir);
        if (!emit_copy(ir, value_temp, saved_value, stmt->expr->line)) {
            return false;
        }
        return emit_array_set(ir, array, index_temp, value_temp, stmt->line);
    }
    IROperand value = icg_expr(stmt->expr, ir, &ok);
    if (!ok) return false;
    value = materialize_temp(ir, value, stmt->expr->line, &ok);
    if (!ok) return false;
    return emit_array_set(ir, array, index, value, stmt->line);
}

static bool icg_stmt_list(const Stmt *stmt, IRProgram *ir,
                          const IcgLoopContext *loops)
{
    for (; stmt != NULL; stmt = stmt->next) {
        if (!icg_stmt(stmt, ir, loops)) return false;
    }
    return true;
}

static bool icg_stmt(const Stmt *stmt, IRProgram *ir,
                     const IcgLoopContext *loops)
{
    if (stmt == NULL) return false;
    bool ok = true;

    switch (stmt->kind) {
        case STMT_IMPORT:
            return true;
        case STMT_LET: {
            if (stmt->is_array_decl) return icg_array_declaration(stmt, ir);
            const IROperand value = icg_expr(stmt->expr, ir, &ok);
            if (!ok) return false;
            return emit_copy(ir, ir_var(stmt->slot, stmt->name), value, stmt->line);
        }
        case STMT_ASSIGN: {
            const IROperand value = icg_expr(stmt->expr, ir, &ok);
            if (!ok) return false;
            return emit_copy(ir, ir_var(stmt->slot, stmt->name), value, stmt->line);
        }
        case STMT_PRINT: {
            const IROperand value = icg_expr(stmt->expr, ir, &ok);
            if (!ok) return false;
            return emit_print(ir, value, stmt->line);
        }
        case STMT_IF: {
            const IROperand cond = icg_expr(stmt->expr, ir, &ok);
            if (!ok) return false;
            const int false_label = ir_new_label(ir);
            if (!emit_jump_if_false(ir, cond, false_label, stmt->line)) return false;
            if (!icg_stmt(stmt->then_branch, ir, loops)) return false;
            if (stmt->else_branch != NULL) {
                const int end_label = ir_new_label(ir);
                if (!emit_jump(ir, end_label, stmt->line)) return false;
                if (!emit_label(ir, false_label, stmt->line)) return false;
                if (!icg_stmt(stmt->else_branch, ir, loops)) return false;
                return emit_label(ir, end_label, stmt->line);
            }
            return emit_label(ir, false_label, stmt->line);
        }
        case STMT_WHILE: {
            const int start_label = ir_new_label(ir);
            const int exit_label = ir_new_label(ir);
            if (!emit_label(ir, start_label, stmt->line)) return false;
            const IROperand cond = icg_expr(stmt->expr, ir, &ok);
            if (!ok) return false;
            if (!emit_jump_if_false(ir, cond, exit_label, stmt->line)) return false;
            const IcgLoopContext loop = {
                .break_label = exit_label,
                .continue_label = start_label,
                .parent = loops
            };
            if (!icg_stmt(stmt->body, ir, &loop)) return false;
            if (!emit_jump(ir, start_label, stmt->line)) return false;
            return emit_label(ir, exit_label, stmt->line);
        }
        case STMT_FOR: {
            if (stmt->init != NULL && !icg_stmt(stmt->init, ir, loops)) return false;
            const int start_label = ir_new_label(ir);
            const int update_label = ir_new_label(ir);
            const int exit_label = ir_new_label(ir);
            if (!emit_label(ir, start_label, stmt->line)) return false;
            if (stmt->expr != NULL) {
                const IROperand cond = icg_expr(stmt->expr, ir, &ok);
                if (!ok) return false;
                if (!emit_jump_if_false(ir, cond, exit_label, stmt->line)) return false;
            }
            const IcgLoopContext loop = {
                .break_label = exit_label,
                .continue_label = update_label,
                .parent = loops
            };
            if (!icg_stmt(stmt->body, ir, &loop)) return false;
            if (!emit_label(ir, update_label, stmt->line)) return false;
            if (stmt->update != NULL && !icg_stmt(stmt->update, ir, loops)) return false;
            if (!emit_jump(ir, start_label, stmt->line)) return false;
            return emit_label(ir, exit_label, stmt->line);
        }
        case STMT_BREAK:
            if (loops == NULL) return false;
            return emit_jump(ir, loops->break_label, stmt->line);
        case STMT_CONTINUE:
            if (loops == NULL) return false;
            return emit_jump(ir, loops->continue_label, stmt->line);
        case STMT_BLOCK:
            return icg_stmt_list(stmt->first, ir, loops);
        case STMT_RETURN: {
            if (stmt->expr == NULL) {
                return emit_return(ir, ir_none(), false, stmt->line);
            }
            const IROperand value = icg_expr(stmt->expr, ir, &ok);
            if (!ok) return false;
            return emit_return(ir, value, true, stmt->line);
        }
        case STMT_CALL:
            (void)icg_call_expr(stmt->expr, ir, &ok, false);
            return ok;
        case STMT_INDEX_ASSIGN:
            return icg_index_assignment(stmt, ir);
        case STMT_FUNCTION:
        case STMT_PROTOTYPE:
            return false;
    }
    return false;
}

typedef struct SymbolCollector {
    IRSymbolInfo *symbols;
    bool *seen;
    size_t symbol_count;
    bool ok;
} SymbolCollector;

static void collect_symbol(SymbolCollector *collector, const char *name,
                           int slot, ValueType type, bool is_array)
{
    if (!collector->ok) return;
    if (slot < 0 || (size_t)slot >= collector->symbol_count
        || collector->seen[slot]) {
        collector->ok = false;
        return;
    }
    collector->seen[slot] = true;
    snprintf(collector->symbols[slot].name,
             sizeof collector->symbols[slot].name, "%s", name);
    collector->symbols[slot].slot = slot;
    collector->symbols[slot].type = type;
    collector->symbols[slot].is_array = is_array;
}

static void collect_symbols_stmt(SymbolCollector *collector, const Stmt *stmt);

static void collect_symbols_list(SymbolCollector *collector, const Stmt *stmt)
{
    for (; collector->ok && stmt != NULL; stmt = stmt->next) {
        collect_symbols_stmt(collector, stmt);
    }
}

static void collect_symbols_stmt(SymbolCollector *collector, const Stmt *stmt)
{
    if (!collector->ok || stmt == NULL) return;
    switch (stmt->kind) {
        case STMT_LET:
            collect_symbol(collector, stmt->name, stmt->slot,
                           stmt->is_array_decl
                               ? stmt->array_element_type
                               : stmt->scalar_type,
                           stmt->is_array_decl);
            break;
        case STMT_FUNCTION:
            for (size_t p = 0; collector->ok && p < stmt->param_count; ++p) {
                collect_symbol(collector, stmt->params[p].name,
                               stmt->params[p].slot, stmt->params[p].type,
                               stmt->params[p].is_array);
            }
            collect_symbols_stmt(collector, stmt->body);
            break;
        case STMT_IF:
            collect_symbols_stmt(collector, stmt->then_branch);
            collect_symbols_stmt(collector, stmt->else_branch);
            break;
        case STMT_WHILE:
            collect_symbols_stmt(collector, stmt->body);
            break;
        case STMT_FOR:
            collect_symbols_stmt(collector, stmt->init);
            collect_symbols_stmt(collector, stmt->update);
            collect_symbols_stmt(collector, stmt->body);
            break;
        case STMT_BLOCK:
            collect_symbols_list(collector, stmt->first);
            break;
        case STMT_IMPORT:
        case STMT_PROTOTYPE:
        case STMT_ASSIGN:
        case STMT_INDEX_ASSIGN:
        case STMT_PRINT:
        case STMT_BREAK:
        case STMT_CONTINUE:
        case STMT_RETURN:
        case STMT_CALL:
            break;
    }
}

static bool collect_source_symbols(const ICGModule *modules,
                                   size_t module_count, size_t symbol_count,
                                   IRProgram *ir)
{
    if (symbol_count == 0) {
        ir->source_symbols = NULL;
        return true;
    }
    IRSymbolInfo *symbols = calloc(symbol_count, sizeof *symbols);
    bool *seen = calloc(symbol_count, sizeof *seen);
    if (symbols == NULL || seen == NULL) {
        free(symbols);
        free(seen);
        return false;
    }
    SymbolCollector collector = {
        .symbols = symbols,
        .seen = seen,
        .symbol_count = symbol_count,
        .ok = true
    };
    for (size_t m = 0; collector.ok && m < module_count; ++m) {
        collect_symbols_list(&collector, modules[m].program);
    }
    for (size_t i = 0; collector.ok && i < symbol_count; ++i) {
        if (!seen[i]) collector.ok = false;
    }
    free(seen);
    if (!collector.ok) {
        free(symbols);
        return false;
    }
    ir->source_symbols = symbols;
    return true;
}

bool icg_generate_modules(const ICGModule *modules, size_t module_count,
                          size_t symbol_count, IRProgram *out_ir)
{
    if (out_ir == NULL) return false;
    if (module_count > 0 && modules == NULL) return false;
    ir_init(out_ir, symbol_count);
    for (size_t m = 0; m < module_count; ++m) {
        const char *source_path = modules[m].source_path != NULL
                                ? modules[m].source_path : "<input>";
        const char *identity = modules[m].identity != NULL
                             ? modules[m].identity : source_path;
        if (ir_add_source(out_ir, source_path, identity,
                          modules[m].is_entry) < 0) {
            ir_free(out_ir);
            return false;
        }
    }
    if (!collect_source_symbols(modules, module_count, symbol_count, out_ir)) {
        ir_free(out_ir);
        return false;
    }

    size_t function_count = 0;
    for (size_t m = 0; m < module_count; ++m) {
        for (const Stmt *stmt = modules[m].program; stmt != NULL;
             stmt = stmt->next) {
            if (stmt->kind == STMT_FUNCTION) ++function_count;
        }
    }
    Stmt **function_stmts = NULL;
    if (function_count > 0) {
        function_stmts = calloc(function_count, sizeof *function_stmts);
        if (function_stmts == NULL) {
            ir_free(out_ir);
            return false;
        }
    }

    bool ok = true;
    size_t function_seen = 0;
    for (size_t m = 0; ok && m < module_count; ++m) {
        for (const Stmt *stmt = modules[m].program; ok && stmt != NULL;
             stmt = stmt->next) {
            if (stmt->kind != STMT_FUNCTION) continue;
            if (function_seen >= function_count
                || stmt->function_index != (int)function_seen) {
                ok = false;
                break;
            }
            IRFunction *function = ir_add_function(out_ir, stmt->name,
                                                   stmt->return_type,
                                                   stmt->end_line);
            if (function == NULL) {
                ok = false;
                break;
            }
            function->source_index = (int)m;
            function->first_slot = stmt->first_slot;
            function->slot_count = stmt->slot_count;
            for (size_t p = 0; ok && p < stmt->param_count; ++p) {
                if (!ir_function_add_param(function, stmt->params[p].name,
                                           stmt->params[p].type,
                                           stmt->params[p].is_array,
                                           stmt->params[p].slot,
                                           stmt->params[p].line)) {
                    ok = false;
                }
            }
            if (!ok) break;
            function_stmts[function_seen++] = (Stmt *)stmt;
        }
    }

    out_ir->active_function = -1;
    out_ir->active_source_index = -1;
    for (size_t m = 0; ok && m < module_count; ++m) {
        out_ir->active_source_index = (int)m;
        for (const Stmt *stmt = modules[m].program; ok && stmt != NULL;
             stmt = stmt->next) {
            if (stmt->kind == STMT_FUNCTION
                || stmt->kind == STMT_PROTOTYPE) {
                continue;
            }
            if (!icg_stmt(stmt, out_ir, NULL)) ok = false;
        }
    }
    out_ir->active_source_index = -1;

    for (size_t i = 0; ok && i < function_count; ++i) {
        out_ir->active_function = (int)i;
        Stmt *function_stmt = function_stmts[i];
        if (function_stmt->body == NULL
            || function_stmt->body->kind != STMT_BLOCK
            || !icg_stmt_list(function_stmt->body->first, out_ir, NULL)) {
            ok = false;
        }
        out_ir->active_function = -1;
    }
    out_ir->active_function = -1;
    out_ir->active_source_index = -1;

    free(function_stmts);
    if (!ok || !ir_validate(out_ir)) {
        ir_free(out_ir);
        return false;
    }
    return true;
}

bool icg_generate(const Stmt *program, size_t symbol_count, IRProgram *out_ir)
{
    const ICGModule modules[1] = {
        {
            .program = program,
            .source_path = "<input>",
            .identity = "<input>",
            .is_entry = true
        }
    };
    return icg_generate_modules(modules, program != NULL ? 1 : 0,
                                symbol_count, out_ir);
}
