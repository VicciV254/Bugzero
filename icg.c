#include "icg.h"

#include <limits.h>
#include <stdio.h>
#include <string.h>

static IRUnaryOp map_unary_op(UnaryOp op)
{
    return op == UNARY_NEGATE ? IR_UNARY_NEGATE : IR_UNARY_NOT;
}

static bool is_string_operand(const Expr *expr)
{
    return expr != NULL && expr->type == EXPR_TYPE_STRING;
}

static IRBinaryOp map_binary_op(const Expr *expr)
{
    switch (expr->binary_op) {
        case BINARY_ADD:
            return (expr->type == EXPR_TYPE_STRING || is_string_operand(expr->left)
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
    return expr != NULL && (expr->kind == EXPR_UNARY || expr->kind == EXPR_BINARY);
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
        case EXPR_INTEGER:
        case EXPR_BOOLEAN:
        case EXPR_STRING:
        case EXPR_IDENTIFIER:
            return false;
    }
    return false;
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

static IROperand icg_new_scratch(IRProgram *ir, bool *ok)
{
    if (ir->symbol_count > (size_t)INT_MAX) {
        *ok = false;
        return ir_const(0, false);
    }
    const size_t slot = ir->symbol_count++;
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
        case STMT_LET:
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
    }
    return false;
}

bool icg_generate(const Stmt *program, size_t symbol_count, IRProgram *out_ir)
{
    if (out_ir == NULL) return false;
    ir_init(out_ir, symbol_count);
    if (!icg_stmt_list(program, out_ir, NULL) || !ir_validate(out_ir)) {
        ir_free(out_ir);
        return false;
    }
    return true;
}
