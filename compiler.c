#include "ast.h"
#include "codegen.h"
#include "eval.h"
#include "icg.h"
#include "ir.h"
#include "opt.h"
#include "value.h"
#include "vm.h"

#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

const char *source_path = "<input>";
extern FILE *yyin;
extern int yylineno;
int yylex(void);

static Instruction code[BUGZERO_CODE_MAX];
static size_t code_count = 0;
static Symbol symbols[BUGZERO_VARIABLE_MAX];
static size_t symbol_count = 0;
static Value vm_stack[BUGZERO_STACK_MAX];
static bool compile_failed = false;

static void report_error(int line, const char *kind, const char *message)
{
    fprintf(stderr, "%s:%d: %s: %s\n", source_path, line, kind, message);
}

static void syntax_error(const char *message)
{
    if (compile_failed) return;
    report_error(lexer_token.line, "syntax error", message);
    compile_failed = true;
}

static void semantic_error(int line, const char *message)
{
    if (compile_failed) return;
    report_error(line, "semantic error", message);
    compile_failed = true;
}

static void advance_token(void)
{
    if (compile_failed) return;
    (void)yylex();
    if (lexer_failed || lexer_token.kind == TOK_ERROR) {
        compile_failed = true;
    }
}

static const char *token_name(TokenKind kind)
{
    switch (kind) {
        case TOK_EOF: return "EOF";
        case TOK_ERROR: return "ERROR";
        case TOK_LET: return "LET";
        case TOK_PRINT: return "PRINT";
        case TOK_IF: return "IF";
        case TOK_ELSE: return "ELSE";
        case TOK_WHILE: return "WHILE";
        case TOK_TRUE: return "TRUE";
        case TOK_FALSE: return "FALSE";
        case TOK_IDENTIFIER: return "IDENTIFIER";
        case TOK_INTEGER: return "INTEGER";
        case TOK_LPAREN: return "LEFT_PAREN";
        case TOK_RPAREN: return "RIGHT_PAREN";
        case TOK_LBRACE: return "LEFT_BRACE";
        case TOK_RBRACE: return "RIGHT_BRACE";
        case TOK_SEMICOLON: return "SEMICOLON";
        case TOK_ASSIGN: return "ASSIGN";
        case TOK_PLUS: return "PLUS";
        case TOK_MINUS: return "MINUS";
        case TOK_STAR: return "STAR";
        case TOK_SLASH: return "SLASH";
        case TOK_PERCENT: return "PERCENT";
        case TOK_BANG: return "BANG";
        case TOK_EQUAL_EQUAL: return "EQUAL_EQUAL";
        case TOK_BANG_EQUAL: return "BANG_EQUAL";
        case TOK_LESS: return "LESS";
        case TOK_LESS_EQUAL: return "LESS_EQUAL";
        case TOK_GREATER: return "GREATER";
        case TOK_GREATER_EQUAL: return "GREATER_EQUAL";
        default: return "UNKNOWN";
    }
}

static bool expect_token(TokenKind kind, const char *description)
{
    if (compile_failed) return false;
    if (lexer_token.kind != kind) {
        char message[160];
        snprintf(message, sizeof message, "expected %s, found %s",
                 description, token_name(lexer_token.kind));
        syntax_error(message);
        return false;
    }
    advance_token();
    return !compile_failed;
}

static int find_symbol(const char *name)
{
    for (size_t i = 0; i < symbol_count; ++i) {
        if (strcmp(symbols[i].name, name) == 0) return (int)i;
    }
    return -1;
}

static int add_symbol(const char *name, int line)
{
    if (symbol_count >= BUGZERO_VARIABLE_MAX) {
        semantic_error(line, "program declares more than 256 variables");
        return -1;
    }
    const int slot = (int)symbol_count;
    strcpy(symbols[symbol_count].name, name);
    symbols[symbol_count].slot = slot;
    ++symbol_count;
    return slot;
}

static int precedence(TokenKind kind)
{
    switch (kind) {
        case TOK_EQUAL_EQUAL:
        case TOK_BANG_EQUAL: return 1;
        case TOK_LESS:
        case TOK_LESS_EQUAL:
        case TOK_GREATER:
        case TOK_GREATER_EQUAL: return 2;
        case TOK_PLUS:
        case TOK_MINUS: return 3;
        case TOK_STAR:
        case TOK_SLASH:
        case TOK_PERCENT: return 4;
        default: return 0;
    }
}

static BinaryOp binary_operator(TokenKind kind)
{
    switch (kind) {
        case TOK_PLUS: return BINARY_ADD;
        case TOK_MINUS: return BINARY_SUBTRACT;
        case TOK_STAR: return BINARY_MULTIPLY;
        case TOK_SLASH: return BINARY_DIVIDE;
        case TOK_PERCENT: return BINARY_REMAINDER;
        case TOK_EQUAL_EQUAL: return BINARY_EQUAL;
        case TOK_BANG_EQUAL: return BINARY_NOT_EQUAL;
        case TOK_LESS: return BINARY_LESS;
        case TOK_LESS_EQUAL: return BINARY_LESS_EQUAL;
        case TOK_GREATER: return BINARY_GREATER;
        case TOK_GREATER_EQUAL: return BINARY_GREATER_EQUAL;
        default: return BINARY_ADD;
    }
}

static Expr *parse_expression(int minimum_precedence);

static Expr *parse_primary(void)
{
    if (compile_failed) return NULL;
    const int line = lexer_token.line;
    switch (lexer_token.kind) {
        case TOK_INTEGER: {
            const int64_t value = lexer_token.integer;
            advance_token();
            return ast_integer(value, line);
        }
        case TOK_TRUE:
            advance_token();
            return ast_boolean(true, line);
        case TOK_FALSE:
            advance_token();
            return ast_boolean(false, line);
        case TOK_IDENTIFIER: {
            char name[BUGZERO_IDENTIFIER_MAX + 1];
            strcpy(name, lexer_token.text);
            advance_token();
            return ast_identifier(name, line);
        }
        case TOK_LPAREN: {
            advance_token();
            Expr *inner = parse_expression(1);
            if (compile_failed) {
                ast_free_expr(inner);
                return NULL;
            }
            if (!expect_token(TOK_RPAREN, "')'")) {
                ast_free_expr(inner);
                return NULL;
            }
            return inner;
        }
        default:
            syntax_error("expected an integer, boolean, variable, or parenthesized expression");
            return NULL;
    }
}

static Expr *parse_unary(void)
{
    if (compile_failed) return NULL;
    if (lexer_token.kind == TOK_MINUS || lexer_token.kind == TOK_BANG) {
        const TokenKind operator_kind = lexer_token.kind;
        const int line = lexer_token.line;
        advance_token();
        Expr *operand = parse_unary();
        if (compile_failed) {
            ast_free_expr(operand);
            return NULL;
        }
        return ast_unary(operator_kind == TOK_MINUS ? UNARY_NEGATE : UNARY_NOT,
                         operand, line);
    }
    return parse_primary();
}

static Expr *parse_expression(int minimum_precedence)
{
    Expr *left = parse_unary();
    while (!compile_failed) {
        const TokenKind operator_kind = lexer_token.kind;
        const int operator_precedence = precedence(operator_kind);
        if (operator_precedence < minimum_precedence) break;
        const int line = lexer_token.line;
        advance_token();
        Expr *right = parse_expression(operator_precedence + 1);
        if (compile_failed) {
            ast_free_expr(left);
            ast_free_expr(right);
            return NULL;
        }
        left = ast_binary(binary_operator(operator_kind), left, right, line);
    }
    if (compile_failed) {
        ast_free_expr(left);
        return NULL;
    }
    return left;
}

static Stmt *parse_statement(void);

static Stmt *parse_declaration(void)
{
    const int line = lexer_token.line;
    advance_token(); /* let */
    if (compile_failed) return NULL;
    if (lexer_token.kind != TOK_IDENTIFIER) {
        syntax_error("expected an identifier after 'let'");
        return NULL;
    }
    char name[BUGZERO_IDENTIFIER_MAX + 1];
    strcpy(name, lexer_token.text);
    const int name_line = lexer_token.line;
    advance_token();
    if (!expect_token(TOK_ASSIGN, "'='")) return NULL;
    Expr *initializer = parse_expression(1);
    if (compile_failed) {
        ast_free_expr(initializer);
        return NULL;
    }
    if (!expect_token(TOK_SEMICOLON, "';'")) {
        ast_free_expr(initializer);
        return NULL;
    }
    return ast_let(name, name_line, initializer, line);
}

static Stmt *parse_assignment(void)
{
    const int line = lexer_token.line;
    char name[BUGZERO_IDENTIFIER_MAX + 1];
    strcpy(name, lexer_token.text);
    advance_token();
    if (!expect_token(TOK_ASSIGN, "'='")) return NULL;
    Expr *value = parse_expression(1);
    if (compile_failed) {
        ast_free_expr(value);
        return NULL;
    }
    if (!expect_token(TOK_SEMICOLON, "';'")) {
        ast_free_expr(value);
        return NULL;
    }
    return ast_assign(name, value, line);
}

static Stmt *parse_print(void)
{
    const int line = lexer_token.line;
    advance_token();
    Expr *value = parse_expression(1);
    if (compile_failed) {
        ast_free_expr(value);
        return NULL;
    }
    if (!expect_token(TOK_SEMICOLON, "';'")) {
        ast_free_expr(value);
        return NULL;
    }
    return ast_print(value, line);
}

static Stmt *parse_block(void)
{
    const int line = lexer_token.line;
    if (!expect_token(TOK_LBRACE, "'{'")) return NULL;
    Stmt *first = NULL;
    Stmt **tail = &first;
    while (!compile_failed && lexer_token.kind != TOK_RBRACE && lexer_token.kind != TOK_EOF) {
        Stmt *stmt = parse_statement();
        if (stmt != NULL) {
            *tail = stmt;
            tail = &stmt->next;
        }
    }
    if (!compile_failed && lexer_token.kind == TOK_EOF) {
        syntax_error("expected '}' before end of file");
        ast_free_stmt(first);
        return NULL;
    }
    if (!expect_token(TOK_RBRACE, "'}'")) {
        ast_free_stmt(first);
        return NULL;
    }
    return ast_block(first, line);
}

static Stmt *parse_if(void)
{
    const int line = lexer_token.line;
    advance_token(); /* if */
    if (!expect_token(TOK_LPAREN, "'('")) return NULL;
    Expr *condition = parse_expression(1);
    if (compile_failed) {
        ast_free_expr(condition);
        return NULL;
    }
    if (!expect_token(TOK_RPAREN, "')'")) {
        ast_free_expr(condition);
        return NULL;
    }
    Stmt *then_branch = parse_statement();
    if (compile_failed || then_branch == NULL) {
        ast_free_expr(condition);
        ast_free_stmt(then_branch);
        return NULL;
    }
    Stmt *else_branch = NULL;
    if (lexer_token.kind == TOK_ELSE) {
        advance_token();
        else_branch = parse_statement();
        if (compile_failed || else_branch == NULL) {
            ast_free_expr(condition);
            ast_free_stmt(then_branch);
            ast_free_stmt(else_branch);
            return NULL;
        }
    }
    return ast_if(condition, then_branch, else_branch, line);
}

static Stmt *parse_while(void)
{
    const int line = lexer_token.line;
    advance_token(); /* while */
    if (!expect_token(TOK_LPAREN, "'('")) return NULL;
    Expr *condition = parse_expression(1);
    if (compile_failed) {
        ast_free_expr(condition);
        return NULL;
    }
    if (!expect_token(TOK_RPAREN, "')'")) {
        ast_free_expr(condition);
        return NULL;
    }
    Stmt *body = parse_statement();
    if (compile_failed || body == NULL) {
        ast_free_expr(condition);
        ast_free_stmt(body);
        return NULL;
    }
    return ast_while(condition, body, line);
}

static Stmt *parse_statement(void)
{
    if (compile_failed) return NULL;
    switch (lexer_token.kind) {
        case TOK_LET: return parse_declaration();
        case TOK_PRINT: return parse_print();
        case TOK_IF: return parse_if();
        case TOK_WHILE: return parse_while();
        case TOK_LBRACE: return parse_block();
        case TOK_IDENTIFIER: return parse_assignment();
        default:
            syntax_error("expected a declaration, assignment, print, if, while, or block statement");
            return NULL;
    }
}

static Stmt *parse_program(void)
{
    Stmt *first = NULL;
    Stmt **tail = &first;
    advance_token();
    while (!compile_failed && lexer_token.kind != TOK_EOF) {
        Stmt *stmt = parse_statement();
        if (stmt != NULL) {
            *tail = stmt;
            tail = &stmt->next;
        }
    }
    if (lexer_failed) compile_failed = true;
    if (compile_failed) {
        ast_free_stmt(first);
        return NULL;
    }
    return first;
}

static bool analyze_expr(Expr *expr)
{
    if (expr == NULL || compile_failed) return false;
    switch (expr->kind) {
        case EXPR_INTEGER:
        case EXPR_BOOLEAN:
            return true;
        case EXPR_IDENTIFIER: {
            const int slot = find_symbol(expr->name);
            if (slot < 0) {
                char message[128];
                snprintf(message, sizeof message,
                         "variable '%s' is not declared", expr->name);
                semantic_error(expr->line, message);
                return false;
            }
            expr->slot = slot;
            return true;
        }
        case EXPR_UNARY:
            return analyze_expr(expr->left);
        case EXPR_BINARY:
            if (!analyze_expr(expr->left)) return false;
            return analyze_expr(expr->right);
    }
    return false;
}

static bool analyze_stmt(Stmt *stmt);

static bool analyze_stmt_list(Stmt *stmt)
{
    for (; stmt != NULL; stmt = stmt->next) {
        if (!analyze_stmt(stmt)) return false;
    }
    return true;
}

static bool analyze_stmt(Stmt *stmt)
{
    if (stmt == NULL || compile_failed) return false;
    switch (stmt->kind) {
        case STMT_LET: {
            if (find_symbol(stmt->name) >= 0) {
                char message[128];
                snprintf(message, sizeof message,
                         "variable '%s' is already declared", stmt->name);
                semantic_error(stmt->name_line, message);
                return false;
            }
            if (!analyze_expr(stmt->expr)) return false;
            const int slot = add_symbol(stmt->name, stmt->line);
            if (slot < 0) return false;
            stmt->slot = slot;
            return true;
        }
        case STMT_ASSIGN: {
            const int slot = find_symbol(stmt->name);
            if (slot < 0) {
                char message[128];
                snprintf(message, sizeof message,
                         "variable '%s' is not declared", stmt->name);
                semantic_error(stmt->line, message);
                return false;
            }
            if (!analyze_expr(stmt->expr)) return false;
            stmt->slot = slot;
            return true;
        }
        case STMT_PRINT:
            return analyze_expr(stmt->expr);
        case STMT_IF:
            if (!analyze_expr(stmt->expr)) return false;
            if (!analyze_stmt(stmt->then_branch)) return false;
            return stmt->else_branch == NULL
                   ? true
                   : analyze_stmt(stmt->else_branch);
        case STMT_WHILE:
            if (!analyze_expr(stmt->expr)) return false;
            return analyze_stmt(stmt->body);
        case STMT_BLOCK:
            return analyze_stmt_list(stmt->first);
    }
    return false;
}

static bool analyze_program(Stmt *program)
{
    symbol_count = 0;
    return analyze_stmt_list(program);
}

static EvalBinaryOp opcode_binary_operator(OpCode op)
{
    switch (op) {
        case OP_ADD: return EVAL_BINARY_ADD;
        case OP_SUBTRACT: return EVAL_BINARY_SUBTRACT;
        case OP_MULTIPLY: return EVAL_BINARY_MULTIPLY;
        case OP_DIVIDE: return EVAL_BINARY_DIVIDE;
        case OP_REMAINDER: return EVAL_BINARY_REMAINDER;
        case OP_EQUAL: return EVAL_BINARY_EQUAL;
        case OP_NOT_EQUAL: return EVAL_BINARY_NOT_EQUAL;
        case OP_LESS: return EVAL_BINARY_LESS;
        case OP_LESS_EQUAL: return EVAL_BINARY_LESS_EQUAL;
        case OP_GREATER: return EVAL_BINARY_GREATER;
        case OP_GREATER_EQUAL: return EVAL_BINARY_GREATER_EQUAL;
        default: return EVAL_BINARY_ADD;
    }
}

static void runtime_error(const Instruction *instruction, const char *message)
{
    report_error(instruction->line, "runtime error", message);
}

static bool vm_push(Value stack[], size_t *stack_size, Value value,
                    const Instruction *instruction)
{
    if (*stack_size >= BUGZERO_STACK_MAX) {
        value_release(&value);
        runtime_error(instruction, "evaluation stack limit (4,096 values) exceeded");
        return false;
    }
    stack[(*stack_size)++] = value;
    return true;
}

static bool vm_pop(Value stack[], size_t *stack_size, Value *value,
                   const Instruction *instruction)
{
    if (*stack_size == 0) {
        runtime_error(instruction, "compiler produced an invalid stack operation");
        return false;
    }
    *value = stack[--(*stack_size)];
    stack[*stack_size] = value_uninit();
    return true;
}

static const char *opcode_name(OpCode op)
{
    switch (op) {
        case OP_PUSH: return "PUSH";
        case OP_LOAD: return "LOAD";
        case OP_STORE: return "STORE";
        case OP_ADD: return "ADD";
        case OP_SUBTRACT: return "SUBTRACT";
        case OP_MULTIPLY: return "MULTIPLY";
        case OP_DIVIDE: return "DIVIDE";
        case OP_REMAINDER: return "REMAINDER";
        case OP_NEGATE: return "NEGATE";
        case OP_NOT: return "NOT";
        case OP_EQUAL: return "EQUAL";
        case OP_NOT_EQUAL: return "NOT_EQUAL";
        case OP_LESS: return "LESS";
        case OP_LESS_EQUAL: return "LESS_EQUAL";
        case OP_GREATER: return "GREATER";
        case OP_GREATER_EQUAL: return "GREATER_EQUAL";
        case OP_JUMP: return "JUMP";
        case OP_JUMP_IF_FALSE: return "JUMP_IF_FALSE";
        case OP_PRINT: return "PRINT";
        case OP_HALT: return "HALT";
        default: return "UNKNOWN";
    }
}

static void disassemble(void)
{
    for (size_t i = 0; i < code_count; ++i) {
        const Instruction *instruction = &code[i];
        printf("%04zu  %-16s", i, opcode_name(instruction->op));
        if (instruction->op == OP_PUSH) {
            printf("%" PRId64, instruction->operand);
        } else if (instruction->op == OP_LOAD || instruction->op == OP_STORE) {
            const size_t slot = (size_t)instruction->operand;
            if (slot < symbol_count) printf("%s (slot %zu)", symbols[slot].name, slot);
            else printf("%" PRId64, instruction->operand);
        } else if (instruction->op == OP_JUMP || instruction->op == OP_JUMP_IF_FALSE) {
            printf("%04" PRId64, instruction->operand);
        }
        putchar('\n');
    }
}

static void release_vm_values(Value stack[], size_t stack_size, Value variables[])
{
    for (size_t i = 0; i < stack_size; ++i) value_release(&stack[i]);
    for (size_t i = 0; i < BUGZERO_VARIABLE_MAX; ++i) value_release(&variables[i]);
}

static int execute(void)
{
    Value *stack = vm_stack;
    Value variables[BUGZERO_VARIABLE_MAX];
    for (size_t i = 0; i < BUGZERO_VARIABLE_MAX; ++i) variables[i] = value_uninit();
    size_t stack_size = 0;
    size_t pc = 0;
    int status = EXIT_FAILURE;

    while (pc < code_count) {
        const Instruction *instruction = &code[pc];
        Value left = value_uninit();
        Value right = value_uninit();
        int64_t result = 0;
        switch (instruction->op) {
            case OP_PUSH:
                if (!vm_push(stack, &stack_size, value_int(instruction->operand), instruction)) goto cleanup;
                ++pc;
                break;
            case OP_LOAD: {
                const size_t slot = (size_t)instruction->operand;
                if (slot >= symbol_count || variables[slot].tag == VALUE_UNINIT) {
                    char message[160];
                    snprintf(message, sizeof message, "variable '%s' is read before its declaration runs",
                             slot < symbol_count ? symbols[slot].name : "<invalid>");
                    runtime_error(instruction, message);
                    goto cleanup;
                }
                if (!vm_push(stack, &stack_size, value_copy(&variables[slot]), instruction)) goto cleanup;
                ++pc;
                break;
            }
            case OP_STORE:
                if (!vm_pop(stack, &stack_size, &right, instruction)) goto cleanup;
                value_release(&variables[(size_t)instruction->operand]);
                variables[(size_t)instruction->operand] = right;
                right = value_uninit();
                ++pc;
                break;
            case OP_NEGATE:
            case OP_NOT: {
                if (!vm_pop(stack, &stack_size, &right, instruction)) goto cleanup;
                const EvalUnaryOp op = instruction->op == OP_NEGATE
                                     ? EVAL_UNARY_NEGATE : EVAL_UNARY_NOT;
                const EvalStatus eval_status = evaluate_unary(op, value_integer(&right), &result);
                value_release(&right);
                if (eval_status != EVAL_OK) {
                    runtime_error(instruction, eval_status_message(eval_status));
                    goto cleanup;
                }
                if (!vm_push(stack, &stack_size, value_int(result), instruction)) goto cleanup;
                ++pc;
                break;
            }
            case OP_JUMP:
                pc = (size_t)instruction->operand;
                break;
            case OP_JUMP_IF_FALSE: {
                if (!vm_pop(stack, &stack_size, &right, instruction)) goto cleanup;
                const int64_t condition = value_integer(&right);
                value_release(&right);
                pc = condition == 0 ? (size_t)instruction->operand : pc + 1;
                break;
            }
            case OP_PRINT:
                if (!vm_pop(stack, &stack_size, &right, instruction)) goto cleanup;
                printf("%" PRId64 "\n", value_integer(&right));
                value_release(&right);
                ++pc;
                break;
            case OP_ADD:
            case OP_SUBTRACT:
            case OP_MULTIPLY:
            case OP_DIVIDE:
            case OP_REMAINDER:
            case OP_EQUAL:
            case OP_NOT_EQUAL:
            case OP_LESS:
            case OP_LESS_EQUAL:
            case OP_GREATER:
            case OP_GREATER_EQUAL:
                if (!vm_pop(stack, &stack_size, &right, instruction)) goto cleanup;
                if (!vm_pop(stack, &stack_size, &left, instruction)) {
                    value_release(&right);
                    goto cleanup;
                }
                {
                    const EvalStatus eval_status = evaluate_binary(
                        opcode_binary_operator(instruction->op),
                        value_integer(&left), value_integer(&right), &result);
                    value_release(&left);
                    value_release(&right);
                    if (eval_status != EVAL_OK) {
                        runtime_error(instruction, eval_status_message(eval_status));
                        goto cleanup;
                    }
                }
                if (!vm_push(stack, &stack_size, value_int(result), instruction)) goto cleanup;
                ++pc;
                break;
            case OP_HALT:
                status = EXIT_SUCCESS;
                goto cleanup;
        }
    }
    status = EXIT_SUCCESS;

cleanup:
    release_vm_values(stack, stack_size, variables);
    return status;
}

static bool dump_tokens(void)
{
    for (;;) {
        (void)yylex();
        if (lexer_failed || lexer_token.kind == TOK_ERROR) return false;
        printf("%4d  %-16s", lexer_token.line, token_name(lexer_token.kind));
        if (lexer_token.kind == TOK_IDENTIFIER) printf("%s", lexer_token.text);
        else if (lexer_token.kind == TOK_INTEGER) printf("%" PRId64, lexer_token.integer);
        putchar('\n');
        if (lexer_token.kind == TOK_EOF) return true;
    }
}

typedef enum CliMode {
    CLI_RUN,
    CLI_TOKENS,
    CLI_DUMP_AST,
    CLI_DUMP_IR,
    CLI_DUMP_OPTIMIZED_IR,
    CLI_DUMP_BYTECODE,
    CLI_DUMP_UNOPTIMIZED_BYTECODE
} CliMode;

static Stmt *compiled_program = NULL;
static IRProgram compiled_ir;
static bool has_compiled_ir = false;

static bool compile_source(CliMode mode)
{
    /* Stages 1 & 2: Lexical and Syntax Analysis -> AST */
    compiled_program = parse_program();
    if (compile_failed) goto fail;

    /* Stage 3: Semantic Analysis -> Validated AST + Symbol Slots */
    if (!analyze_program(compiled_program)) goto fail;
    if (mode == CLI_DUMP_AST) return true;

    /* Stage 4: Intermediate Code Generation -> Unoptimised TAC IR */
    if (!icg_generate(compiled_program, symbol_count, &compiled_ir)) goto fail;
    has_compiled_ir = true;
    if (mode == CLI_DUMP_IR) return true;

    /* Stage 5: Code Optimisation -> Optimised TAC IR */
    if (mode != CLI_DUMP_UNOPTIMIZED_BYTECODE) {
        if (!ir_optimize(&compiled_ir)) goto fail;
        if (mode == CLI_DUMP_OPTIMIZED_IR) return true;
    }

    /* Stage 6: Target Code Generation -> VM Bytecode */
    if (!codegen_generate(&compiled_ir, code, BUGZERO_CODE_MAX,
                          &code_count, yylineno, source_path)) {
        goto fail;
    }
    return true;

fail:
    if (has_compiled_ir) {
        ir_free(&compiled_ir);
        has_compiled_ir = false;
    }
    ast_free_stmt(compiled_program);
    compiled_program = NULL;
    return false;
}

int main(int argc, char **argv)
{
    CliMode mode = CLI_RUN;
    const char *input_path = NULL;

    if (argc == 3 && strcmp(argv[1], "--tokens") == 0) {
        mode = CLI_TOKENS;
        input_path = argv[2];
    } else if (argc == 3 && strcmp(argv[1], "--dump-ast") == 0) {
        mode = CLI_DUMP_AST;
        input_path = argv[2];
    } else if (argc == 3 && strcmp(argv[1], "--dump-ir") == 0) {
        mode = CLI_DUMP_IR;
        input_path = argv[2];
    } else if (argc == 3 && strcmp(argv[1], "--dump-optimized-ir") == 0) {
        mode = CLI_DUMP_OPTIMIZED_IR;
        input_path = argv[2];
    } else if (argc == 3 && strcmp(argv[1], "--dump-bytecode") == 0) {
        mode = CLI_DUMP_BYTECODE;
        input_path = argv[2];
    } else if (argc == 3 && strcmp(argv[1], "--dump-unoptimized-bytecode") == 0) {
        mode = CLI_DUMP_UNOPTIMIZED_BYTECODE;
        input_path = argv[2];
    } else if (argc == 2) {
        mode = CLI_RUN;
        input_path = argv[1];
    } else {
        fprintf(stderr,
                "usage: bugzero [--tokens | --dump-ast | --dump-ir | --dump-optimized-ir | --dump-bytecode | --dump-unoptimized-bytecode] <source.bg>\n");
        return EXIT_FAILURE;
    }

    source_path = input_path;
    yyin = fopen(input_path, "r");
    if (yyin == NULL) {
        perror(input_path);
        return EXIT_FAILURE;
    }

    int status;
    if (mode == CLI_TOKENS) {
        status = dump_tokens() ? EXIT_SUCCESS : EXIT_FAILURE;
    } else if (!compile_source(mode)) {
        status = EXIT_FAILURE;
    } else if (mode == CLI_DUMP_AST) {
        ast_dump_program(compiled_program);
        status = EXIT_SUCCESS;
    } else if (mode == CLI_DUMP_IR || mode == CLI_DUMP_OPTIMIZED_IR) {
        ir_dump(&compiled_ir);
        status = EXIT_SUCCESS;
    } else if (mode == CLI_DUMP_BYTECODE || mode == CLI_DUMP_UNOPTIMIZED_BYTECODE) {
        disassemble();
        status = EXIT_SUCCESS;
    } else {
        status = execute();
    }

    fclose(yyin);
    if (has_compiled_ir) {
        ir_free(&compiled_ir);
        has_compiled_ir = false;
    }
    ast_free_stmt(compiled_program);
    compiled_program = NULL;
    return status;
}
