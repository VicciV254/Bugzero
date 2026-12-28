#include "ast.h"
#include "icg.h"
#include "ir.h"
#include "opt.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failures;

static void expect_invalid(const char *name, IRProgram *ir)
{
    if (ir_validate(ir)) {
        fprintf(stderr, "FAIL %s: malformed IR was accepted\n", name);
        ++failures;
    } else {
        printf("PASS %s\n", name);
    }
    if (ir_optimize(ir)) {
        fprintf(stderr, "FAIL %s: optimizer accepted malformed IR\n", name);
        ++failures;
    }
    ir_free(ir);
}

static IRInstr copy_temp(IROperand dst, IROperand src)
{
    IRInstr instr;
    memset(&instr, 0, sizeof instr);
    instr.kind = IR_COPY;
    instr.dst = dst;
    instr.src1 = src;
    instr.line = 1;
    return instr;
}

static IRInstr label_instr(int label)
{
    IRInstr instr;
    memset(&instr, 0, sizeof instr);
    instr.kind = IR_LABEL;
    instr.label = label;
    instr.line = 1;
    return instr;
}

static IRInstr jump_instr(int label)
{
    IRInstr instr;
    memset(&instr, 0, sizeof instr);
    instr.kind = IR_JUMP;
    instr.label = label;
    instr.line = 1;
    return instr;
}

static IRInstr jump_if_false_instr(int label, IROperand condition)
{
    IRInstr instr;
    memset(&instr, 0, sizeof instr);
    instr.kind = IR_JUMP_IF_FALSE;
    instr.src1 = condition;
    instr.label = label;
    instr.line = 1;
    return instr;
}

static IROperand ir_none(void)
{
    IROperand op;
    memset(&op, 0, sizeof op);
    op.kind = IR_OPERAND_NONE;
    op.slot = -1;
    return op;
}

static IRInstr array_new_instr(IROperand dst, ValueType element_type,
                               int64_t length, IROperand *args, size_t arg_count)
{
    IRInstr instr;
    memset(&instr, 0, sizeof instr);
    instr.kind = IR_ARRAY_NEW;
    instr.dst = dst;
    instr.array_element_type = element_type;
    instr.array_length = length;
    instr.args = args;
    instr.arg_count = arg_count;
    instr.line = 1;
    return instr;
}

static IRInstr array_get_instr(IROperand dst, IROperand array, IROperand index)
{
    IRInstr instr;
    memset(&instr, 0, sizeof instr);
    instr.kind = IR_ARRAY_GET;
    instr.dst = dst;
    instr.src1 = array;
    instr.src2 = index;
    instr.line = 1;
    return instr;
}

static IRInstr array_set_instr(IROperand array, IROperand index, IROperand value)
{
    IRInstr instr;
    memset(&instr, 0, sizeof instr);
    instr.kind = IR_ARRAY_SET;
    instr.dst = array;
    instr.src1 = index;
    instr.src2 = value;
    instr.line = 1;
    return instr;
}

static IRInstr array_length_instr(IROperand dst, IROperand array)
{
    IRInstr instr;
    memset(&instr, 0, sizeof instr);
    instr.kind = IR_ARRAY_LENGTH;
    instr.dst = dst;
    instr.src1 = array;
    instr.line = 1;
    return instr;
}

static IRInstr call_instr(int function_index, IROperand dst,
                          IROperand *args, size_t arg_count)
{
    IRInstr instr;
    memset(&instr, 0, sizeof instr);
    instr.kind = IR_CALL;
    instr.function_index = function_index;
    instr.dst = dst;
    instr.args = args;
    instr.arg_count = arg_count;
    instr.line = 1;
    return instr;
}

static void test_out_of_range_temp(void)
{
    IRProgram ir;
    ir_init(&ir, 0);
    IROperand invalid = ir_new_temp(&ir);
    invalid.temp_id = ir.next_temp;
    ir_emit(&ir, copy_temp(invalid, ir_const(1, false)));
    expect_invalid("out-of-range temporary", &ir);
}

static void test_use_before_definition(void)
{
    IRProgram ir;
    ir_init(&ir, 0);
    IROperand temp = ir_new_temp(&ir);
    ir_emit(&ir, copy_temp(ir_new_temp(&ir), temp));
    expect_invalid("temporary use before definition", &ir);
}

static void test_self_use(void)
{
    IRProgram ir;
    ir_init(&ir, 0);
    IROperand temp = ir_new_temp(&ir);
    ir_emit(&ir, copy_temp(temp, temp));
    expect_invalid("temporary self-use", &ir);
}

static void test_duplicate_definition(void)
{
    IRProgram ir;
    ir_init(&ir, 0);
    IROperand temp = ir_new_temp(&ir);
    ir_emit(&ir, copy_temp(temp, ir_const(1, false)));
    ir_emit(&ir, copy_temp(temp, ir_const(2, false)));
    expect_invalid("duplicate temporary definition", &ir);
}

static void test_loop_jump_to_undefined_label(void)
{
    IRProgram ir;
    ir_init(&ir, 0);
    const int label = ir_new_label(&ir);
    ir_emit(&ir, jump_instr(label));
    expect_invalid("loop jump to undefined label", &ir);
}

static void test_loop_jump_to_out_of_range_label(void)
{
    IRProgram ir;
    ir_init(&ir, 0);
    ir_emit(&ir, jump_instr(1));
    expect_invalid("loop jump to out-of-range label", &ir);
}

static void test_short_circuit_jump_to_undefined_label(void)
{
    IRProgram ir;
    ir_init(&ir, 0);
    const int label = ir_new_label(&ir);
    ir_emit(&ir, jump_if_false_instr(label, ir_const(0, false)));
    expect_invalid("short-circuit jump to undefined label", &ir);
}

static void test_duplicate_loop_label(void)
{
    IRProgram ir;
    ir_init(&ir, 0);
    const int label = ir_new_label(&ir);
    ir_emit(&ir, label_instr(label));
    ir_emit(&ir, label_instr(label));
    expect_invalid("duplicate loop label", &ir);
}

static void test_string_operand_out_of_range(void)
{
    IRProgram ir;
    ir_init(&ir, 0);
    size_t id = 0;
    if (!ir_intern_string(&ir, "ok", 2, &id)) {
        fprintf(stderr, "FAIL out-of-range string operand: interning failed\n");
        ++failures;
        ir_free(&ir);
        return;
    }
    ir_emit(&ir, copy_temp(ir_new_temp(&ir), ir_string(id + 1)));
    expect_invalid("out-of-range string operand", &ir);
}

static void test_string_entry_without_bytes(void)
{
    IRProgram ir;
    ir_init(&ir, 0);
    ir.strings = calloc(1, sizeof *ir.strings);
    if (ir.strings == NULL) {
        fprintf(stderr, "FAIL string pool entry without bytes: out of memory\n");
        ++failures;
        ir_free(&ir);
        return;
    }
    ir.string_capacity = 1;
    ir.string_count = 1;
    ir.strings[0].bytes = NULL;
    ir.strings[0].length = 0;
    ir_emit(&ir, copy_temp(ir_new_temp(&ir), ir_string(0)));
    expect_invalid("string pool entry without bytes", &ir);
}

static void test_array_bad_operand(void)
{
    IRProgram ir;
    ir_init(&ir, 1);
    IROperand index = ir_new_temp(&ir);
    ir_emit(&ir, copy_temp(index, ir_const(0, false)));
    IROperand dst = ir_new_temp(&ir);
    ir_emit(&ir, array_get_instr(dst, ir_const(7, false), index));
    expect_invalid("array operand must be a variable", &ir);

    ir_init(&ir, 1);
    IROperand init = ir_new_temp(&ir);
    ir_emit(&ir, copy_temp(init, ir_const(1, false)));
    IROperand *args = calloc(1, sizeof *args);
    if (args == NULL) {
        fprintf(stderr, "FAIL array bad operand: out of memory\n");
        ++failures;
        ir_free(&ir);
        return;
    }
    args[0] = ir_const(1, false);
    ir_emit(&ir, array_new_instr(ir_var(0, "a"), VALUE_TYPE_INT, 1,
                                 args, 1));
    expect_invalid("array initializer must be a temporary", &ir);
}

static void test_array_invalid_element_type(void)
{
    IRProgram ir;
    ir_init(&ir, 1);
    IROperand init = ir_new_temp(&ir);
    ir_emit(&ir, copy_temp(init, ir_const(1, false)));
    IROperand *args = calloc(1, sizeof *args);
    if (args == NULL) {
        fprintf(stderr, "FAIL array element type: out of memory\n");
        ++failures;
        ir_free(&ir);
        return;
    }
    args[0] = init;
    ir_emit(&ir, array_new_instr(ir_var(0, "a"), VALUE_TYPE_VOID, 1,
                                 args, 1));
    expect_invalid("array element type void is rejected", &ir);

    ir_init(&ir, 1);
    init = ir_new_temp(&ir);
    ir_emit(&ir, copy_temp(init, ir_const(1, false)));
    args = calloc(1, sizeof *args);
    if (args == NULL) {
        fprintf(stderr, "FAIL out-of-range element type: out of memory\n");
        ++failures;
        ir_free(&ir);
        return;
    }
    args[0] = init;
    ir_emit(&ir, array_new_instr(ir_var(0, "a"), (ValueType)99, 1,
                                 args, 1));
    expect_invalid("out-of-range array element type", &ir);
}

static void test_array_mixed_call_arguments(void)
{
    IRProgram ir;
    ir_init(&ir, 2);
    IRFunction *function = ir_add_function(&ir, "f", VALUE_TYPE_VOID, 1);
    if (function == NULL
        || !ir_function_add_param(function, "a", VALUE_TYPE_INT, true, 0, 1)
        || !ir_function_add_param(function, "n", VALUE_TYPE_INT, false, 1, 1)) {
        fprintf(stderr, "FAIL mixed call arguments: setup failed\n");
        ++failures;
        ir_free(&ir);
        return;
    }
    function->first_slot = 0;
    function->slot_count = 2;
    IROperand scalar = ir_new_temp(&ir);
    ir_emit(&ir, copy_temp(scalar, ir_const(1, false)));
    IROperand *args = calloc(2, sizeof *args);
    if (args == NULL) {
        fprintf(stderr, "FAIL mixed call arguments: out of memory\n");
        ++failures;
        ir_free(&ir);
        return;
    }
    args[0] = ir_var(0, "a");
    args[1] = scalar;
    ir_emit(&ir, call_instr(0, ir_none(), args, 2));
    expect_invalid("mixed call argument kinds", &ir);

    ir_init(&ir, 2);
    function = ir_add_function(&ir, "g", VALUE_TYPE_VOID, 1);
    if (function == NULL
        || !ir_function_add_param(function, "a", VALUE_TYPE_INT, true, 0, 1)) {
        fprintf(stderr, "FAIL array call argument: setup failed\n");
        ++failures;
        ir_free(&ir);
        return;
    }
    function->first_slot = 0;
    function->slot_count = 1;
    IROperand temp = ir_new_temp(&ir);
    ir_emit(&ir, copy_temp(temp, ir_const(1, false)));
    IROperand *bad_args = calloc(1, sizeof *bad_args);
    if (bad_args == NULL) {
        fprintf(stderr, "FAIL array call argument: out of memory\n");
        ++failures;
        ir_free(&ir);
        return;
    }
    bad_args[0] = temp;
    ir_emit(&ir, call_instr(0, ir_none(), bad_args, 1));
    expect_invalid("array call argument must be a variable", &ir);
}

static void test_array_instruction_validation(void)
{
    IRProgram ir;
    ir_init(&ir, 1);
    IROperand index = ir_new_temp(&ir);
    ir_emit(&ir, copy_temp(index, ir_const(0, false)));
    IROperand value = ir_new_temp(&ir);
    ir_emit(&ir, copy_temp(value, ir_const(5, false)));
    ir_emit(&ir, array_set_instr(ir_var(0, "a"), index, value));
    IROperand read = ir_new_temp(&ir);
    ir_emit(&ir, array_get_instr(read, ir_var(0, "a"), index));
    IROperand length = ir_new_temp(&ir);
    ir_emit(&ir, array_length_instr(length, ir_var(0, "a")));
    if (!ir_validate(&ir)) {
        fprintf(stderr, "FAIL valid array instruction IR: rejected\n");
        ++failures;
    } else {
        printf("PASS valid array instruction IR\n");
    }
    ir_free(&ir);
}

static bool has_ir_binary(const IRProgram *ir, IRBinaryOp op)
{
    for (size_t i = 0; i < ir->count; ++i) {
        if (ir->instructions[i].kind == IR_BINARY
            && ir->instructions[i].binary_op == op) return true;
    }
    return false;
}

static void test_generated_string_ir(void)
{
    Stmt *concat = ast_print(ast_binary(BINARY_ADD,
                                        ast_string("a", 1, 1),
                                        ast_string("b", 1, 1), 1), 1);
    IRProgram ir;
    if (!icg_generate(concat, 0, &ir)) {
        fprintf(stderr, "FAIL generated string IR: ICG rejected valid AST\n");
        ++failures;
    } else {
        ast_free_stmt(concat);
        concat = NULL;
        if (!ir_validate(&ir) || ir.string_count != 2
            || !has_ir_binary(&ir, IR_BINARY_CONCAT)
            || !ir_optimize(&ir) || !ir_validate(&ir)
            || !has_ir_binary(&ir, IR_BINARY_CONCAT)) {
            fprintf(stderr, "FAIL generated string IR: invalid or folded concat\n");
            ++failures;
        } else {
            printf("PASS generated and optimized string IR\n");
        }
        ir_free(&ir);
    }
    ast_free_stmt(concat);

    Stmt *equal = ast_print(ast_binary(BINARY_EQUAL,
                                      ast_string("a", 1, 1),
                                      ast_string("a", 1, 1), 1), 1);
    if (!icg_generate(equal, 0, &ir)) {
        fprintf(stderr, "FAIL string comparison IR: ICG rejected valid AST\n");
        ++failures;
    } else {
        ast_free_stmt(equal);
        equal = NULL;
        if (!ir_validate(&ir)
            || !has_ir_binary(&ir, IR_BINARY_STRING_EQUAL)
            || !ir_optimize(&ir) || !ir_validate(&ir)
            || !has_ir_binary(&ir, IR_BINARY_STRING_EQUAL)) {
            fprintf(stderr, "FAIL string comparison IR: invalid or folded equality\n");
            ++failures;
        } else {
            printf("PASS generated and optimized string comparison IR\n");
        }
        ir_free(&ir);
    }
    ast_free_stmt(equal);
}

static bool has_ir_kind(const IRProgram *ir, IRInstrKind kind)
{
    for (size_t i = 0; i < ir->count; ++i) {
        if (ir->instructions[i].kind == kind) return true;
    }
    return false;
}

static Expr *slot_identifier(const char *name, int slot, int line)
{
    Expr *expr = ast_identifier(name, line);
    expr->slot = slot;
    return expr;
}

static void test_generated_loop_ir(void)
{
    Stmt *init = ast_let("i", 1, false, VALUE_TYPE_INT, ast_integer(0, 1), 1);
    init->slot = 0;
    Expr *condition = ast_binary(BINARY_LESS,
                                 slot_identifier("i", 0, 1),
                                 ast_integer(3, 1), 1);
    Stmt *update = ast_assign("i", ast_binary(BINARY_ADD,
                                               slot_identifier("i", 0, 1),
                                               ast_integer(1, 1), 1), 1);
    update->slot = 0;
    Expr *equal = ast_binary(BINARY_EQUAL,
                             slot_identifier("i", 0, 1),
                             ast_integer(1, 1), 1);
    Stmt *body = ast_block(ast_if(equal, ast_break(1), ast_continue(1), 1), 1);
    Stmt *program = ast_for(init, condition, update, body, 1);
    IRProgram ir;
    if (!icg_generate(program, 1, &ir)) {
        fprintf(stderr, "FAIL generated loop IR: ICG rejected valid AST\n");
        ++failures;
    } else if (!ir_validate(&ir)
               || !has_ir_kind(&ir, IR_LABEL)
               || !has_ir_kind(&ir, IR_JUMP)
               || !has_ir_kind(&ir, IR_JUMP_IF_FALSE)
               || !ir_optimize(&ir) || !ir_validate(&ir)
               || !has_ir_kind(&ir, IR_LABEL)
               || !has_ir_kind(&ir, IR_JUMP)
               || !has_ir_kind(&ir, IR_JUMP_IF_FALSE)) {
        fprintf(stderr, "FAIL generated loop IR: invalid or lost loop control flow\n");
        ++failures;
        ir_free(&ir);
    } else {
        printf("PASS generated and optimized loop IR\n");
        ir_free(&ir);
    }
    ast_free_stmt(program);
}

static void test_generated_short_circuit_ir(void)
{
    Stmt *program = ast_print(ast_binary(BINARY_LOGICAL_AND,
                                        ast_integer(1, 1),
                                        ast_binary(BINARY_LOGICAL_OR,
                                                   ast_integer(0, 1),
                                                   ast_integer(1, 1), 1), 1), 1);
    IRProgram ir;
    if (!icg_generate(program, 0, &ir)) {
        fprintf(stderr, "FAIL generated short-circuit IR: ICG rejected valid AST\n");
        ++failures;
    } else if (!ir_validate(&ir)
               || !has_ir_kind(&ir, IR_LABEL)
               || !has_ir_kind(&ir, IR_JUMP)
               || !has_ir_kind(&ir, IR_JUMP_IF_FALSE)
               || !ir_optimize(&ir) || !ir_validate(&ir)
               || !has_ir_kind(&ir, IR_LABEL)
               || !has_ir_kind(&ir, IR_JUMP)
               || !has_ir_kind(&ir, IR_JUMP_IF_FALSE)) {
        fprintf(stderr, "FAIL generated short-circuit IR: invalid or folded control flow\n");
        ++failures;
        ir_free(&ir);
    } else {
        printf("PASS generated and optimized short-circuit IR\n");
        ir_free(&ir);
    }
    ast_free_stmt(program);
}

static void test_generated_and_optimized_ir(void)
{
    Stmt *program = ast_print(ast_binary(BINARY_ADD,
                                        ast_integer(4, 1), ast_integer(2, 1), 1), 1);
    IRProgram ir;
    if (!icg_generate(program, 0, &ir)) {
        fprintf(stderr, "FAIL generated IR: ICG rejected valid AST\n");
        ++failures;
    } else if (!ir_validate(&ir)) {
        fprintf(stderr, "FAIL generated IR: validator rejected ICG output\n");
        ++failures;
        ir_free(&ir);
    } else if (!ir_optimize(&ir) || !ir_validate(&ir)) {
        fprintf(stderr, "FAIL optimized IR: optimizer output was invalid\n");
        ++failures;
        ir_free(&ir);
    } else {
        printf("PASS generated and optimized IR\n");
        ir_free(&ir);
    }
    ast_free_stmt(program);
}

static void test_generated_array_ir(void)
{
    Expr **inits = calloc(2, sizeof *inits);
    if (inits == NULL) {
        fprintf(stderr, "FAIL generated array IR: out of memory\n");
        ++failures;
        return;
    }
    inits[0] = ast_integer(1, 1);
    inits[1] = ast_integer(2, 1);
    Stmt *decl = ast_array_let("a", 1, false, VALUE_TYPE_INT, true, 4,
                               inits, 2, 1);
    decl->slot = 0;
    decl->array_element_type = VALUE_TYPE_INT;
    decl->resolved_array_length = 4;
    Stmt *write = ast_index_assign("a", ast_integer(0, 1),
                                   ast_integer(5, 1), 1);
    write->slot = 0;
    write->array_element_type = VALUE_TYPE_INT;
    Expr *read = ast_index("a", ast_integer(0, 1), 1);
    read->slot = 0;
    read->array_element_type = VALUE_TYPE_INT;
    read->type = VALUE_TYPE_INT;
    Stmt *print_read = ast_print(read, 1);
    Expr **len_args = calloc(1, sizeof *len_args);
    if (len_args == NULL) {
        fprintf(stderr, "FAIL generated array IR: out of memory\n");
        ++failures;
        ast_free_stmt(decl);
        ast_free_stmt(write);
        ast_free_stmt(print_read);
        return;
    }
    len_args[0] = ast_identifier("a", 1);
    len_args[0]->slot = 0;
    len_args[0]->is_array = true;
    Expr *length = ast_call("length", len_args, 1, 1);
    length->is_length_call = true;
    length->type = VALUE_TYPE_INT;
    Stmt *print_length = ast_print(length, 1);
    decl->next = write;
    write->next = print_read;
    print_read->next = print_length;
    IRProgram ir;
    if (!icg_generate(decl, 1, &ir)) {
        fprintf(stderr, "FAIL generated array IR: ICG rejected valid AST\n");
        ++failures;
    } else if (!ir_validate(&ir)
               || !has_ir_kind(&ir, IR_ARRAY_NEW)
               || !has_ir_kind(&ir, IR_ARRAY_GET)
               || !has_ir_kind(&ir, IR_ARRAY_SET)
               || !has_ir_kind(&ir, IR_ARRAY_LENGTH)
               || !ir_optimize(&ir) || !ir_validate(&ir)
               || !has_ir_kind(&ir, IR_ARRAY_NEW)
               || !has_ir_kind(&ir, IR_ARRAY_GET)
               || !has_ir_kind(&ir, IR_ARRAY_SET)
               || !has_ir_kind(&ir, IR_ARRAY_LENGTH)) {
        fprintf(stderr, "FAIL generated array IR: invalid or optimizer dropped array operation\n");
        ++failures;
        ir_free(&ir);
    } else {
        printf("PASS generated and optimized array IR\n");
        ir_free(&ir);
    }
    ast_free_stmt(decl);
}

int main(void)
{
    test_out_of_range_temp();
    test_use_before_definition();
    test_self_use();
    test_duplicate_definition();
    test_loop_jump_to_undefined_label();
    test_loop_jump_to_out_of_range_label();
    test_short_circuit_jump_to_undefined_label();
    test_duplicate_loop_label();
    test_string_operand_out_of_range();
    test_string_entry_without_bytes();
    test_generated_loop_ir();
    test_generated_short_circuit_ir();
    test_generated_and_optimized_ir();
    test_generated_string_ir();
    test_array_bad_operand();
    test_array_invalid_element_type();
    test_array_mixed_call_arguments();
    test_array_instruction_validation();
    test_generated_array_ir();
    return failures == 0 ? 0 : 1;
}
