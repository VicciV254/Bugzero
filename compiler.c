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
static ExprType symbol_types[BUGZERO_VARIABLE_MAX];
static size_t symbol_scope[BUGZERO_VARIABLE_MAX];
static size_t *symbol_scope_stack;
static size_t scope_capacity;
static size_t scope_depth = 0;
static size_t next_scope_id = 1;
static size_t symbol_count = 0;
static Value vm_stack[BUGZERO_STACK_MAX];
static VMConstantPool vm_constants;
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
        case TOK_FOR: return "FOR";
        case TOK_BREAK: return "BREAK";
        case TOK_CONTINUE: return "CONTINUE";
        case TOK_TRUE: return "TRUE";
        case TOK_FALSE: return "FALSE";
        case TOK_IDENTIFIER: return "IDENTIFIER";
        case TOK_INTEGER: return "INTEGER";
        case TOK_STRING: return "STRING";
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
        case TOK_AND_AND: return "AND_AND";
        case TOK_OR_OR: return "OR_OR";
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
    for (size_t i = symbol_count; i > 0; --i) {
        for (size_t depth = scope_depth + 1; depth > 0; --depth) {
            if (symbol_scope[i - 1] == symbol_scope_stack[depth - 1]
                && strcmp(symbols[i - 1].name, name) == 0) return (int)(i - 1);
        }
    }
    return -1;
}

static int add_symbol(const char *name, int line, ExprType type)
{
    if (symbol_count >= BUGZERO_VARIABLE_MAX) {
        semantic_error(line, "program declares more than 256 variables");
        return -1;
    }
    const int slot = (int)symbol_count;
    strcpy(symbols[symbol_count].name, name);
    symbols[symbol_count].slot = slot;
    symbol_types[symbol_count] = type;
    symbol_scope[symbol_count] = symbol_scope_stack[scope_depth];
    ++symbol_count;
    return slot;
}

static bool push_scope(int line)
{
    if (scope_depth == SIZE_MAX || next_scope_id == SIZE_MAX) {
        semantic_error(line, "scope nesting limit exceeded");
        return false;
    }
    const size_t needed = scope_depth + 2;
    if (needed > scope_capacity) {
        size_t capacity = scope_capacity == 0 ? 16 : scope_capacity;
        while (capacity < needed) {
            if (capacity > SIZE_MAX / 2) {
                capacity = needed;
                break;
            }
            capacity *= 2;
        }
        if (capacity > SIZE_MAX / sizeof *symbol_scope_stack) {
            semantic_error(line, "unable to allocate scope stack");
            return false;
        }
        size_t *grown = realloc(symbol_scope_stack, capacity * sizeof *grown);
        if (grown == NULL) {
            semantic_error(line, "unable to allocate scope stack");
            return false;
        }
        symbol_scope_stack = grown;
        scope_capacity = capacity;
    }
    symbol_scope_stack[++scope_depth] = next_scope_id++;
    return true;
}

static void pop_scope(void)
{
    if (scope_depth > 0) --scope_depth;
}

static bool declared_here(const char *name)
{
    for (size_t i = symbol_count; i > 0; --i) {
        if (symbol_scope[i - 1] == symbol_scope_stack[scope_depth]
            && strcmp(symbols[i - 1].name, name) == 0) return true;
    }
    return false;
}

static int precedence(TokenKind kind)
{
    switch (kind) {
        case TOK_OR_OR: return 1;
        case TOK_AND_AND: return 2;
        case TOK_EQUAL_EQUAL:
        case TOK_BANG_EQUAL: return 3;
        case TOK_LESS:
        case TOK_LESS_EQUAL:
        case TOK_GREATER:
        case TOK_GREATER_EQUAL: return 4;
        case TOK_PLUS:
        case TOK_MINUS: return 5;
        case TOK_STAR:
        case TOK_SLASH:
        case TOK_PERCENT: return 6;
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
        case TOK_AND_AND: return BINARY_LOGICAL_AND;
        case TOK_OR_OR: return BINARY_LOGICAL_OR;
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
        case TOK_STRING: {
            Expr *expr = ast_string(lexer_token.string, lexer_token.string_length, line);
            advance_token();
            return expr;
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

static Stmt *parse_declaration_with_semicolon(bool require_semicolon)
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
    if (require_semicolon && !expect_token(TOK_SEMICOLON, "';'")) {
        ast_free_expr(initializer);
        return NULL;
    }
    return ast_let(name, name_line, initializer, line);
}

static Stmt *parse_declaration(void)
{
    return parse_declaration_with_semicolon(true);
}

static Stmt *parse_assignment_with_semicolon(bool require_semicolon)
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
    if (require_semicolon && !expect_token(TOK_SEMICOLON, "';'")) {
        ast_free_expr(value);
        return NULL;
    }
    return ast_assign(name, value, line);
}

static Stmt *parse_assignment(void)
{
    return parse_assignment_with_semicolon(true);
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

static Stmt *parse_control_body(void)
{
    if (!compile_failed && lexer_token.kind == TOK_LET) {
        syntax_error("a declaration cannot be the body of if, else, or while; use braces");
        return NULL;
    }
    return parse_statement();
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
    Stmt *then_branch = parse_control_body();
    if (compile_failed || then_branch == NULL) {
        ast_free_expr(condition);
        ast_free_stmt(then_branch);
        return NULL;
    }
    Stmt *else_branch = NULL;
    if (lexer_token.kind == TOK_ELSE) {
        advance_token();
        else_branch = parse_control_body();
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
    Stmt *body = parse_control_body();
    if (compile_failed || body == NULL) {
        ast_free_expr(condition);
        ast_free_stmt(body);
        return NULL;
    }
    return ast_while(condition, body, line);
}

static Stmt *parse_for(void)
{
    const int line = lexer_token.line;
    advance_token(); /* for */
    if (!expect_token(TOK_LPAREN, "'('")) return NULL;

    Stmt *init = NULL;
    if (!compile_failed) {
        if (lexer_token.kind == TOK_LET) {
            init = parse_declaration_with_semicolon(false);
        } else if (lexer_token.kind == TOK_IDENTIFIER) {
            init = parse_assignment_with_semicolon(false);
        } else if (lexer_token.kind != TOK_SEMICOLON) {
            syntax_error("expected a declaration, variable update, or ';' in for initializer");
            return NULL;
        }
    }
    if (compile_failed) {
        ast_free_stmt(init);
        return NULL;
    }
    if (!expect_token(TOK_SEMICOLON, "';'")) {
        ast_free_stmt(init);
        return NULL;
    }

    Expr *condition = NULL;
    if (lexer_token.kind != TOK_SEMICOLON) {
        condition = parse_expression(1);
        if (compile_failed) {
            ast_free_expr(condition);
            ast_free_stmt(init);
            return NULL;
        }
    }
    if (!expect_token(TOK_SEMICOLON, "';'")) {
        ast_free_expr(condition);
        ast_free_stmt(init);
        return NULL;
    }

    Stmt *update = NULL;
    if (lexer_token.kind == TOK_IDENTIFIER) {
        update = parse_assignment_with_semicolon(false);
        if (compile_failed || update == NULL) {
            ast_free_expr(condition);
            ast_free_stmt(init);
            ast_free_stmt(update);
            return NULL;
        }
    } else if (lexer_token.kind != TOK_RPAREN) {
        syntax_error("expected a variable update or ')' in for header");
        ast_free_expr(condition);
        ast_free_stmt(init);
        return NULL;
    }
    if (!expect_token(TOK_RPAREN, "')'")) {
        ast_free_expr(condition);
        ast_free_stmt(init);
        ast_free_stmt(update);
        return NULL;
    }

    Stmt *body = parse_statement();
    if (compile_failed || body == NULL) {
        ast_free_expr(condition);
        ast_free_stmt(init);
        ast_free_stmt(update);
        ast_free_stmt(body);
        return NULL;
    }
    return ast_for(init, condition, update, body, line);
}

static Stmt *parse_break(void)
{
    const int line = lexer_token.line;
    advance_token(); /* break */
    if (!expect_token(TOK_SEMICOLON, "';'")) return NULL;
    return ast_break(line);
}

static Stmt *parse_continue(void)
{
    const int line = lexer_token.line;
    advance_token(); /* continue */
    if (!expect_token(TOK_SEMICOLON, "';'")) return NULL;
    return ast_continue(line);
}

static Stmt *parse_statement(void)
{
    if (compile_failed) return NULL;
    switch (lexer_token.kind) {
        case TOK_LET: return parse_declaration();
        case TOK_PRINT: return parse_print();
        case TOK_IF: return parse_if();
        case TOK_WHILE: return parse_while();
        case TOK_FOR: return parse_for();
        case TOK_BREAK: return parse_break();
        case TOK_CONTINUE: return parse_continue();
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

static const char *binary_op_text(BinaryOp op)
{
    switch (op) {
        case BINARY_ADD: return "+";
        case BINARY_SUBTRACT: return "-";
        case BINARY_MULTIPLY: return "*";
        case BINARY_DIVIDE: return "/";
        case BINARY_REMAINDER: return "%";
        case BINARY_EQUAL: return "==";
        case BINARY_NOT_EQUAL: return "!=";
        case BINARY_LESS: return "<";
        case BINARY_LESS_EQUAL: return "<=";
        case BINARY_GREATER: return ">";
        case BINARY_GREATER_EQUAL: return ">=";
        case BINARY_LOGICAL_AND: return "&&";
        case BINARY_LOGICAL_OR: return "||";
    }
    return "?";
}

static bool analyze_expr(Expr *expr, ExprType *out_type)
{
    if (out_type != NULL) *out_type = EXPR_TYPE_SCALAR;
    if (expr == NULL || compile_failed) return false;
    switch (expr->kind) {
        case EXPR_INTEGER:
        case EXPR_BOOLEAN:
            expr->type = EXPR_TYPE_SCALAR;
            if (out_type != NULL) *out_type = expr->type;
            return true;
        case EXPR_STRING:
            expr->type = EXPR_TYPE_STRING;
            if (out_type != NULL) *out_type = expr->type;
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
            expr->type = symbol_types[slot];
            if (out_type != NULL) *out_type = expr->type;
            return true;
        }
        case EXPR_UNARY: {
            ExprType operand_type = EXPR_TYPE_SCALAR;
            if (!analyze_expr(expr->left, &operand_type)) return false;
            if (operand_type == EXPR_TYPE_STRING) {
                char message[128];
                snprintf(message, sizeof message,
                         "unary '%s' is not supported for strings",
                         expr->unary_op == UNARY_NEGATE ? "-" : "!");
                semantic_error(expr->line, message);
                return false;
            }
            expr->type = EXPR_TYPE_SCALAR;
            if (out_type != NULL) *out_type = expr->type;
            return true;
        }
        case EXPR_BINARY: {
            ExprType left_type = EXPR_TYPE_SCALAR;
            ExprType right_type = EXPR_TYPE_SCALAR;
            if (!analyze_expr(expr->left, &left_type)) return false;
            if (!analyze_expr(expr->right, &right_type)) return false;
            const bool left_string = left_type == EXPR_TYPE_STRING;
            const bool right_string = right_type == EXPR_TYPE_STRING;
            switch (expr->binary_op) {
                case BINARY_ADD:
                    if (left_string && right_string) {
                        expr->type = EXPR_TYPE_STRING;
                    } else if (left_string || right_string) {
                        semantic_error(expr->line,
                                       "operator '+' cannot mix strings with integers or booleans");
                        return false;
                    } else {
                        expr->type = EXPR_TYPE_SCALAR;
                    }
                    break;
                case BINARY_SUBTRACT:
                case BINARY_MULTIPLY:
                case BINARY_DIVIDE:
                case BINARY_REMAINDER:
                    if (left_string || right_string) {
                        char message[128];
                        snprintf(message, sizeof message,
                                 "operator '%s' cannot be used with strings",
                                 binary_op_text(expr->binary_op));
                        semantic_error(expr->line, message);
                        return false;
                    }
                    expr->type = EXPR_TYPE_SCALAR;
                    break;
                case BINARY_EQUAL:
                case BINARY_NOT_EQUAL:
                    if (left_string != right_string) {
                        char message[160];
                        snprintf(message, sizeof message,
                                 "operator '%s' cannot compare strings with integers or booleans",
                                 binary_op_text(expr->binary_op));
                        semantic_error(expr->line, message);
                        return false;
                    }
                    expr->type = EXPR_TYPE_SCALAR;
                    break;
                case BINARY_LESS:
                case BINARY_LESS_EQUAL:
                case BINARY_GREATER:
                case BINARY_GREATER_EQUAL:
                    if (left_string || right_string) {
                        char message[128];
                        snprintf(message, sizeof message,
                                 "operator '%s' is not supported for strings",
                                 binary_op_text(expr->binary_op));
                        semantic_error(expr->line, message);
                        return false;
                    }
                    expr->type = EXPR_TYPE_SCALAR;
                    break;
                case BINARY_LOGICAL_AND:
                case BINARY_LOGICAL_OR:
                    if (left_string || right_string) {
                        char message[128];
                        snprintf(message, sizeof message,
                                 "operator '%s' is not supported for strings",
                                 binary_op_text(expr->binary_op));
                        semantic_error(expr->line, message);
                        return false;
                    }
                    expr->type = EXPR_TYPE_SCALAR;
                    break;
            }
            if (out_type != NULL) *out_type = expr->type;
            return true;
        }
    }
    return false;
}

static bool analyze_stmt(Stmt *stmt, size_t loop_depth);

static bool analyze_stmt_list(Stmt *stmt, size_t loop_depth)
{
    for (; stmt != NULL; stmt = stmt->next) {
        if (!analyze_stmt(stmt, loop_depth)) return false;
    }
    return true;
}

static bool analyze_stmt(Stmt *stmt, size_t loop_depth)
{
    if (stmt == NULL || compile_failed) return false;
    switch (stmt->kind) {
        case STMT_LET: {
            if (declared_here(stmt->name)) {
                char message[128];
                snprintf(message, sizeof message,
                         "variable '%s' is already declared", stmt->name);
                semantic_error(stmt->name_line, message);
                return false;
            }
            ExprType initializer_type = EXPR_TYPE_SCALAR;
            if (!analyze_expr(stmt->expr, &initializer_type)) return false;
            const int slot = add_symbol(stmt->name, stmt->line, initializer_type);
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
            ExprType value_type = EXPR_TYPE_SCALAR;
            if (!analyze_expr(stmt->expr, &value_type)) return false;
            if (value_type != symbol_types[slot]) {
                char message[192];
                if (value_type == EXPR_TYPE_STRING) {
                    snprintf(message, sizeof message,
                             "cannot assign a string to integer or boolean variable '%s'",
                             stmt->name);
                } else {
                    snprintf(message, sizeof message,
                             "cannot assign an integer or boolean to string variable '%s'",
                             stmt->name);
                }
                semantic_error(stmt->line, message);
                return false;
            }
            stmt->slot = slot;
            return true;
        }
        case STMT_PRINT:
            return analyze_expr(stmt->expr, NULL);
        case STMT_IF: {
            ExprType condition_type = EXPR_TYPE_SCALAR;
            if (!analyze_expr(stmt->expr, &condition_type)) return false;
            if (condition_type == EXPR_TYPE_STRING) {
                semantic_error(stmt->expr->line,
                               "if condition must be an integer or boolean, not a string");
                return false;
            }
            if (!analyze_stmt(stmt->then_branch, loop_depth)) return false;
            return stmt->else_branch == NULL
                   ? true
                   : analyze_stmt(stmt->else_branch, loop_depth);
        }
        case STMT_WHILE: {
            ExprType condition_type = EXPR_TYPE_SCALAR;
            if (!analyze_expr(stmt->expr, &condition_type)) return false;
            if (condition_type == EXPR_TYPE_STRING) {
                semantic_error(stmt->expr->line,
                               "while condition must be an integer or boolean, not a string");
                return false;
            }
            return analyze_stmt(stmt->body, loop_depth + 1);
        }
        case STMT_FOR: {
            if (!push_scope(stmt->line)) return false;
            bool ok = stmt->init == NULL || analyze_stmt(stmt->init, loop_depth);
            if (stmt->expr != NULL) {
                ExprType condition_type = EXPR_TYPE_SCALAR;
                if (ok && !analyze_expr(stmt->expr, &condition_type)) ok = false;
                if (ok && condition_type == EXPR_TYPE_STRING) {
                    semantic_error(stmt->expr->line,
                                   "for condition must be an integer or boolean, not a string");
                    ok = false;
                }
            }
            if (ok && stmt->update != NULL) ok = analyze_stmt(stmt->update, loop_depth);
            if (ok) ok = analyze_stmt(stmt->body, loop_depth + 1);
            pop_scope();
            return ok;
        }
        case STMT_BREAK:
            if (loop_depth == 0) {
                semantic_error(stmt->line, "break outside loop");
                return false;
            }
            return true;
        case STMT_CONTINUE:
            if (loop_depth == 0) {
                semantic_error(stmt->line, "continue outside loop");
                return false;
            }
            return true;
        case STMT_BLOCK:
            if (!push_scope(stmt->line)) return false;
            {
                const bool ok = analyze_stmt_list(stmt->first, loop_depth);
                pop_scope();
                return ok;
            }
    }
    return false;
}

static bool analyze_program(Stmt *program)
{
    symbol_count = 0;
    scope_depth = 0;
    next_scope_id = 1;
    if (scope_capacity == 0) {
        symbol_scope_stack = malloc(16 * sizeof *symbol_scope_stack);
        if (symbol_scope_stack == NULL) {
            semantic_error(1, "unable to allocate scope stack");
            return false;
        }
        scope_capacity = 16;
    }
    symbol_scope_stack[0] = 0;
    memset(symbol_types, 0, sizeof symbol_types);
    return analyze_stmt_list(program, 0);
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
        case OP_PUSH_STRING: return "PUSH_STRING";
        case OP_CONCAT: return "CONCAT";
        case OP_STRING_EQUAL: return "STRING_EQUAL";
        case OP_STRING_NOT_EQUAL: return "STRING_NOT_EQUAL";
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
        } else if (instruction->op == OP_PUSH_STRING) {
            const size_t pool_index = (size_t)instruction->operand;
            if (instruction->operand >= 0 && vm_constants.strings != NULL
                && pool_index < vm_constants.count
                && vm_constants.strings[pool_index] != NULL) {
                const HeapString *text = vm_constants.strings[pool_index];
                value_print_quoted_string(text->data, text->length);
            } else {
                printf("<invalid string>");
            }
        } else if (instruction->op == OP_LOAD || instruction->op == OP_STORE) {
            const size_t slot = (size_t)instruction->operand;
            if (slot < symbol_count) printf("%s (slot %zu)", symbols[slot].name, slot);
            else printf("$tmp%zu (slot %zu)", slot, slot);
        } else if (instruction->op == OP_JUMP || instruction->op == OP_JUMP_IF_FALSE) {
            printf("%04" PRId64, instruction->operand);
        }
        putchar('\n');
    }
}

static void release_vm_values(Value stack[], size_t stack_size, Value variables[],
                              size_t variable_count)
{
    for (size_t i = 0; i < stack_size; ++i) value_release(&stack[i]);
    for (size_t i = 0; i < variable_count; ++i) value_release(&variables[i]);
}

static int execute(size_t slot_count)
{
    Value *stack = vm_stack;
    const size_t variable_capacity = slot_count > 0 ? slot_count : 1;
    Value *variables = malloc(variable_capacity * sizeof *variables);
    if (variables == NULL) {
        fprintf(stderr, "out of memory\n");
        return EXIT_FAILURE;
    }
    for (size_t i = 0; i < slot_count; ++i) variables[i] = value_uninit();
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
            case OP_PUSH_STRING: {
                const size_t index = (size_t)instruction->operand;
                if (instruction->operand < 0 || vm_constants.strings == NULL
                    || index >= vm_constants.count
                    || vm_constants.strings[index] == NULL) {
                    runtime_error(instruction, "compiler produced an invalid string constant reference");
                    goto cleanup;
                }
                HeapString *constant = vm_constants.strings[index];
                heap_string_retain(constant);
                if (!vm_push(stack, &stack_size, value_string_take(constant), instruction)) goto cleanup;
                ++pc;
                break;
            }
            case OP_LOAD: {
                const size_t slot = (size_t)instruction->operand;
                if (instruction->operand < 0 || slot >= slot_count
                    || variables[slot].tag == VALUE_UNINIT) {
                    char name[BUGZERO_IDENTIFIER_MAX + 16];
                    if (instruction->operand < 0 || slot >= slot_count) {
                        snprintf(name, sizeof name, "<invalid>");
                    } else if (slot < symbol_count) {
                        snprintf(name, sizeof name, "%s", symbols[slot].name);
                    } else {
                        snprintf(name, sizeof name, "$tmp%zu", slot);
                    }
                    char message[192];
                    snprintf(message, sizeof message, "variable '%s' is read before its declaration runs",
                             name);
                    runtime_error(instruction, message);
                    goto cleanup;
                }
                if (!vm_push(stack, &stack_size, value_copy(&variables[slot]), instruction)) goto cleanup;
                ++pc;
                break;
            }
            case OP_STORE: {
                const size_t slot = (size_t)instruction->operand;
                if (instruction->operand < 0 || slot >= slot_count) {
                    runtime_error(instruction, "compiler produced an invalid variable reference");
                    goto cleanup;
                }
                if (!vm_pop(stack, &stack_size, &right, instruction)) goto cleanup;
                value_release(&variables[slot]);
                variables[slot] = right;
                right = value_uninit();
                ++pc;
                break;
            }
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
                if (right.tag == VALUE_STRING) {
                    const HeapString *text = value_string_ptr(&right);
                    if (text != NULL && text->length > 0) {
                        (void)fwrite(text->data, 1, text->length, stdout);
                    }
                    putchar('\n');
                } else {
                    printf("%" PRId64 "\n", value_integer(&right));
                }
                value_release(&right);
                ++pc;
                break;
            case OP_CONCAT: {
                if (!vm_pop(stack, &stack_size, &right, instruction)) goto cleanup;
                if (!vm_pop(stack, &stack_size, &left, instruction)) {
                    value_release(&right);
                    goto cleanup;
                }
                const HeapString *left_string = value_string_ptr(&left);
                const HeapString *right_string = value_string_ptr(&right);
                if (left_string == NULL || right_string == NULL) {
                    value_release(&left);
                    value_release(&right);
                    runtime_error(instruction, "compiler produced an invalid string operation");
                    goto cleanup;
                }
                if (left_string->length > BUGZERO_STRING_RUNTIME_MAX
                    || right_string->length > BUGZERO_STRING_RUNTIME_MAX
                    || left_string->length > BUGZERO_STRING_RUNTIME_MAX - right_string->length) {
                    value_release(&left);
                    value_release(&right);
                    runtime_error(instruction, "string concatenation exceeds the 65,536-byte limit");
                    goto cleanup;
                }
                HeapString *combined = heap_string_concat(left_string, right_string);
                value_release(&left);
                value_release(&right);
                if (combined == NULL) {
                    runtime_error(instruction, "out of memory while concatenating strings");
                    goto cleanup;
                }
                if (!vm_push(stack, &stack_size, value_string_take(combined), instruction)) goto cleanup;
                ++pc;
                break;
            }
            case OP_STRING_EQUAL:
            case OP_STRING_NOT_EQUAL: {
                if (!vm_pop(stack, &stack_size, &right, instruction)) goto cleanup;
                if (!vm_pop(stack, &stack_size, &left, instruction)) {
                    value_release(&right);
                    goto cleanup;
                }
                const HeapString *left_string = value_string_ptr(&left);
                const HeapString *right_string = value_string_ptr(&right);
                if (left_string == NULL || right_string == NULL) {
                    value_release(&left);
                    value_release(&right);
                    runtime_error(instruction, "compiler produced an invalid string operation");
                    goto cleanup;
                }
                const bool equal = heap_string_equal(left_string, right_string);
                const bool result_true = instruction->op == OP_STRING_EQUAL ? equal : !equal;
                value_release(&left);
                value_release(&right);
                if (!vm_push(stack, &stack_size, value_int(result_true ? 1 : 0), instruction)) goto cleanup;
                ++pc;
                break;
            }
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
    release_vm_values(stack, stack_size, variables, slot_count);
    free(variables);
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
        else if (lexer_token.kind == TOK_STRING) {
            value_print_quoted_string(lexer_token.string, lexer_token.string_length);
        }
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
    vm_constant_pool_init(&vm_constants);
    if (!codegen_generate(&compiled_ir, code, BUGZERO_CODE_MAX,
                          &code_count, &vm_constants, yylineno, source_path)) {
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
        status = execute(compiled_ir.symbol_count);
    }

    fclose(yyin);
    vm_constant_pool_free(&vm_constants);
    if (has_compiled_ir) {
        ir_free(&compiled_ir);
        has_compiled_ir = false;
    }
    ast_free_stmt(compiled_program);
    compiled_program = NULL;
    return status;
}
