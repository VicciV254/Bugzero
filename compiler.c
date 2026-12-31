#define _POSIX_C_SOURCE 200809L

#include "ast.h"
#include "codegen.h"
#include "eval.h"
#include "icg.h"
#include "ir.h"
#include "opt.h"
#include "value.h"
#include "vm.h"

#include <ctype.h>
#include <errno.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

const char *source_path = "<input>";
extern FILE *yyin;
extern int yylineno;
int yylex(void);
void yyrestart(FILE *input_file);

static Instruction code[BUGZERO_CODE_MAX];
static size_t code_count = 0;
static Symbol symbols[BUGZERO_VARIABLE_MAX];
static ValueType symbol_types[BUGZERO_VARIABLE_MAX];
static bool symbol_is_array[BUGZERO_VARIABLE_MAX];
static ValueType symbol_array_types[BUGZERO_VARIABLE_MAX];
static size_t symbol_scope[BUGZERO_VARIABLE_MAX];
static size_t *symbol_scope_stack;
static size_t scope_capacity;
static size_t scope_depth = 0;
static size_t next_scope_id = 1;
static size_t symbol_count = 0;
static Value vm_stack[BUGZERO_STACK_MAX];
static VMConstantPool vm_constants;
static bool compile_failed = false;

typedef struct SemanticFunction {
    char name[BUGZERO_IDENTIFIER_MAX + 1];
    Stmt *decl;
    Stmt *definition;
    int definition_index;
    int first_prototype_line;
} SemanticFunction;

static SemanticFunction *semantic_functions = NULL;
static size_t semantic_function_count = 0;
static size_t semantic_function_capacity = 0;
static Stmt *semantic_program = NULL;
static Stmt *current_function = NULL;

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
        case TOK_LBRACKET: return "LEFT_BRACKET";
        case TOK_RBRACKET: return "RIGHT_BRACKET";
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
        case TOK_FN: return "FN";
        case TOK_RETURN: return "RETURN";
        case TOK_INT_TYPE: return "INT";
        case TOK_BOOL_TYPE: return "BOOL";
        case TOK_STRING_TYPE: return "STRING";
        case TOK_VOID_TYPE: return "VOID";
        case TOK_IMPORT: return "IMPORT";
        case TOK_AS: return "AS";
        case TOK_DOT: return "DOT";
        case TOK_ARROW: return "ARROW";
        case TOK_COMMA: return "COMMA";
        default: return "UNKNOWN";
    }
}

static const char *value_type_name(ValueType type)
{
    switch (type) {
        case VALUE_TYPE_INT: return "int";
        case VALUE_TYPE_BOOL: return "bool";
        case VALUE_TYPE_STRING: return "string";
        case VALUE_TYPE_VOID: return "void";
    }
    return "?";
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

static int add_symbol(const char *name, int line, ValueType type,
                      bool is_array, ValueType array_type)
{
    if (symbol_count >= BUGZERO_VARIABLE_MAX) {
        semantic_error(line, "program declares more than 256 variables");
        return -1;
    }
    const int slot = (int)symbol_count;
    strcpy(symbols[symbol_count].name, name);
    symbols[symbol_count].slot = slot;
    symbol_types[symbol_count] = type;
    symbol_is_array[symbol_count] = is_array;
    symbol_array_types[symbol_count] = array_type;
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

static void free_argument_list(Expr **arguments, size_t count)
{
    for (size_t i = 0; i < count; ++i) ast_free_expr(arguments[i]);
    free(arguments);
}

static Expr *parse_call_arguments(const char *qualifier, const char *name,
                                  int line)
{
    if (!expect_token(TOK_LPAREN, "'('")) return NULL;
    Expr **arguments = NULL;
    size_t argument_count = 0;
    size_t capacity = 0;
    if (lexer_token.kind != TOK_RPAREN) {
        for (;;) {
            Expr *argument = parse_expression(1);
            if (compile_failed || argument == NULL) {
                ast_free_expr(argument);
                free_argument_list(arguments, argument_count);
                return NULL;
            }
            if (argument_count == capacity) {
                size_t new_capacity = capacity == 0 ? 4 : capacity * 2;
                if (new_capacity <= capacity
                    || new_capacity > SIZE_MAX / sizeof *arguments) {
                    fprintf(stderr, "out of memory\n");
                    exit(EXIT_FAILURE);
                }
                Expr **grown = realloc(arguments, new_capacity * sizeof *grown);
                if (grown == NULL) {
                    fprintf(stderr, "out of memory\n");
                    exit(EXIT_FAILURE);
                }
                arguments = grown;
                capacity = new_capacity;
            }
            arguments[argument_count++] = argument;
            if (lexer_token.kind != TOK_COMMA) break;
            advance_token();
            if (compile_failed) {
                free_argument_list(arguments, argument_count);
                return NULL;
            }
        }
    }
    if (!expect_token(TOK_RPAREN, "')'")) {
        free_argument_list(arguments, argument_count);
        return NULL;
    }
    if (qualifier != NULL) {
        return ast_qualified_call(qualifier, name, arguments, argument_count,
                                  line);
    }
    return ast_call(name, arguments, argument_count, line);
}

static Expr *parse_call_after_name(const char *name, int line)
{
    return parse_call_arguments(NULL, name, line);
}

static Expr *parse_qualified_call(const char *alias, int line)
{
    advance_token(); /* . */
    if (compile_failed) return NULL;
    if (lexer_token.kind != TOK_IDENTIFIER) {
        syntax_error("expected a function identifier after '.'");
        return NULL;
    }
    char name[BUGZERO_IDENTIFIER_MAX + 1];
    strcpy(name, lexer_token.text);
    advance_token();
    if (compile_failed) return NULL;
    if (lexer_token.kind != TOK_LPAREN) {
        syntax_error("expected '(' after qualified function name");
        return NULL;
    }
    return parse_call_arguments(alias, name, line);
}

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
            if (lexer_token.kind == TOK_LPAREN) {
                return parse_call_after_name(name, line);
            }
            if (lexer_token.kind == TOK_DOT) {
                return parse_qualified_call(name, line);
            }
            if (lexer_token.kind == TOK_LBRACKET) {
                advance_token();
                Expr *index = parse_expression(1);
                if (compile_failed) {
                    ast_free_expr(index);
                    return NULL;
                }
                if (!expect_token(TOK_RBRACKET, "']'")) {
                    ast_free_expr(index);
                    return NULL;
                }
                return ast_index(name, index, line);
            }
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
    bool has_type_annotation = false;
    ValueType annotation_type = VALUE_TYPE_INT;
    if (lexer_token.kind == TOK_INT_TYPE
        || lexer_token.kind == TOK_BOOL_TYPE
        || lexer_token.kind == TOK_STRING_TYPE) {
        has_type_annotation = true;
        if (lexer_token.kind == TOK_INT_TYPE) annotation_type = VALUE_TYPE_INT;
        else if (lexer_token.kind == TOK_BOOL_TYPE) annotation_type = VALUE_TYPE_BOOL;
        else annotation_type = VALUE_TYPE_STRING;
        advance_token();
        if (compile_failed) return NULL;
    }
    if (lexer_token.kind != TOK_IDENTIFIER) {
        syntax_error(has_type_annotation
                     ? "expected an identifier after array element type"
                     : "expected an identifier after 'let'");
        return NULL;
    }
    char name[BUGZERO_IDENTIFIER_MAX + 1];
    strcpy(name, lexer_token.text);
    const int name_line = lexer_token.line;
    advance_token();
    if (compile_failed) return NULL;
    if (lexer_token.kind == TOK_LBRACKET) {
        advance_token();
        bool has_length = false;
        int64_t declared_length = 0;
        if (lexer_token.kind == TOK_INTEGER) {
            has_length = true;
            declared_length = lexer_token.integer;
            advance_token();
        }
        if (compile_failed) return NULL;
        if (!expect_token(TOK_RBRACKET, "']'")) return NULL;
        if (!expect_token(TOK_ASSIGN, "'='")) return NULL;
        if (!expect_token(TOK_LBRACE, "'{'")) return NULL;
        if (lexer_token.kind == TOK_RBRACE) {
            syntax_error("array initializer must contain at least one expression");
            return NULL;
        }
        Expr **initializers = NULL;
        size_t initializer_count = 0;
        size_t capacity = 0;
        for (;;) {
            Expr *element = parse_expression(1);
            if (compile_failed || element == NULL) {
                ast_free_expr(element);
                free_argument_list(initializers, initializer_count);
                return NULL;
            }
            if (initializer_count == capacity) {
                size_t new_capacity = capacity == 0 ? 4 : capacity * 2;
                if (new_capacity <= capacity
                    || new_capacity > SIZE_MAX / sizeof *initializers) {
                    fprintf(stderr, "out of memory\n");
                    exit(EXIT_FAILURE);
                }
                Expr **grown = realloc(initializers,
                                       new_capacity * sizeof *grown);
                if (grown == NULL) {
                    fprintf(stderr, "out of memory\n");
                    exit(EXIT_FAILURE);
                }
                initializers = grown;
                capacity = new_capacity;
            }
            initializers[initializer_count++] = element;
            if (lexer_token.kind != TOK_COMMA) break;
            advance_token();
            if (compile_failed) {
                free_argument_list(initializers, initializer_count);
                return NULL;
            }
        }
        if (!expect_token(TOK_RBRACE, "'}'")) {
            free_argument_list(initializers, initializer_count);
            return NULL;
        }
        if (require_semicolon && !expect_token(TOK_SEMICOLON, "';'")) {
            free_argument_list(initializers, initializer_count);
            return NULL;
        }
        return ast_array_let(name, name_line, has_type_annotation,
                             annotation_type, has_length, declared_length,
                             initializers, initializer_count, line);
    }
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
    return ast_let(name, name_line, has_type_annotation, annotation_type,
                   initializer, line);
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
    const int closing_line = lexer_token.line;
    if (!expect_token(TOK_RBRACE, "'}'")) {
        ast_free_stmt(first);
        return NULL;
    }
    Stmt *block = ast_block(first, line);
    block->end_line = closing_line;
    return block;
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

static Stmt *parse_return(void)
{
    const int line = lexer_token.line;
    advance_token(); /* return */
    if (compile_failed) return NULL;
    if (lexer_token.kind == TOK_SEMICOLON) {
        advance_token();
        if (compile_failed) return NULL;
        return ast_return(NULL, line);
    }
    Expr *value = parse_expression(1);
    if (compile_failed) {
        ast_free_expr(value);
        return NULL;
    }
    if (!expect_token(TOK_SEMICOLON, "';'")) {
        ast_free_expr(value);
        return NULL;
    }
    return ast_return(value, line);
}

static Stmt *parse_identifier_statement(void)
{
    const int line = lexer_token.line;
    char name[BUGZERO_IDENTIFIER_MAX + 1];
    strcpy(name, lexer_token.text);
    advance_token();
    if (compile_failed) return NULL;
    if (lexer_token.kind == TOK_LPAREN || lexer_token.kind == TOK_DOT) {
        Expr *call = lexer_token.kind == TOK_LPAREN
                   ? parse_call_after_name(name, line)
                   : parse_qualified_call(name, line);
        if (compile_failed || call == NULL) {
            ast_free_expr(call);
            return NULL;
        }
        if (!expect_token(TOK_SEMICOLON, "';'")) {
            ast_free_expr(call);
            return NULL;
        }
        return ast_call_stmt(call, line);
    }
    if (lexer_token.kind == TOK_LBRACKET) {
        advance_token();
        Expr *index = parse_expression(1);
        if (compile_failed) {
            ast_free_expr(index);
            return NULL;
        }
        if (!expect_token(TOK_RBRACKET, "']'")) {
            ast_free_expr(index);
            return NULL;
        }
        if (!expect_token(TOK_ASSIGN, "'='")) {
            ast_free_expr(index);
            return NULL;
        }
        Expr *value = parse_expression(1);
        if (compile_failed) {
            ast_free_expr(index);
            ast_free_expr(value);
            return NULL;
        }
        if (!expect_token(TOK_SEMICOLON, "';'")) {
            ast_free_expr(index);
            ast_free_expr(value);
            return NULL;
        }
        return ast_index_assign(name, index, value, line);
    }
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

static bool parse_parameter_type(ValueType *type)
{
    switch (lexer_token.kind) {
        case TOK_INT_TYPE: *type = VALUE_TYPE_INT; break;
        case TOK_BOOL_TYPE: *type = VALUE_TYPE_BOOL; break;
        case TOK_STRING_TYPE: *type = VALUE_TYPE_STRING; break;
        default:
            syntax_error("expected a parameter type (int, bool, or string)");
            return false;
    }
    advance_token();
    return !compile_failed;
}

static bool parse_return_type(ValueType *type)
{
    switch (lexer_token.kind) {
        case TOK_INT_TYPE: *type = VALUE_TYPE_INT; break;
        case TOK_BOOL_TYPE: *type = VALUE_TYPE_BOOL; break;
        case TOK_STRING_TYPE: *type = VALUE_TYPE_STRING; break;
        case TOK_VOID_TYPE: *type = VALUE_TYPE_VOID; break;
        default:
            syntax_error("expected a return type (int, bool, string, or void)");
            return false;
    }
    advance_token();
    return !compile_failed;
}

static Stmt *parse_function(void)
{
    const int line = lexer_token.line;
    advance_token(); /* fn */
    if (compile_failed) return NULL;
    if (lexer_token.kind != TOK_IDENTIFIER) {
        syntax_error("expected an identifier after 'fn'");
        return NULL;
    }
    char name[BUGZERO_IDENTIFIER_MAX + 1];
    strcpy(name, lexer_token.text);
    const int name_line = lexer_token.line;
    advance_token();
    if (!expect_token(TOK_LPAREN, "'('")) return NULL;

    Param *params = NULL;
    size_t param_count = 0;
    size_t capacity = 0;
    if (lexer_token.kind != TOK_RPAREN) {
        for (;;) {
            ValueType param_type = VALUE_TYPE_INT;
            if (!parse_parameter_type(&param_type)) {
                free(params);
                return NULL;
            }
            if (lexer_token.kind != TOK_IDENTIFIER) {
                syntax_error("expected an identifier after parameter type");
                free(params);
                return NULL;
            }
            const int param_line = lexer_token.line;
            if (param_count == capacity) {
                size_t new_capacity = capacity == 0 ? 4 : capacity * 2;
                if (new_capacity <= capacity
                    || new_capacity > SIZE_MAX / sizeof *params) {
                    fprintf(stderr, "out of memory\n");
                    exit(EXIT_FAILURE);
                }
                Param *grown = realloc(params, new_capacity * sizeof *grown);
                if (grown == NULL) {
                    fprintf(stderr, "out of memory\n");
                    exit(EXIT_FAILURE);
                }
                params = grown;
                capacity = new_capacity;
            }
            Param *param = &params[param_count++];
            memset(param, 0, sizeof *param);
            strcpy(param->name, lexer_token.text);
            param->type = param_type;
            param->line = param_line;
            param->slot = -1;
            advance_token();
            if (compile_failed) {
                free(params);
                return NULL;
            }
            if (lexer_token.kind == TOK_LBRACKET) {
                param->is_array = true;
                advance_token();
                if (!expect_token(TOK_RBRACKET, "']'")) {
                    free(params);
                    return NULL;
                }
            }
            if (lexer_token.kind != TOK_COMMA) break;
            advance_token();
            if (compile_failed) {
                free(params);
                return NULL;
            }
        }
    }
    if (!expect_token(TOK_RPAREN, "')'")) {
        free(params);
        return NULL;
    }
    if (!expect_token(TOK_ARROW, "'->'")) {
        free(params);
        return NULL;
    }
    ValueType return_type = VALUE_TYPE_INT;
    if (!parse_return_type(&return_type)) {
        free(params);
        return NULL;
    }
    if (lexer_token.kind == TOK_SEMICOLON) {
        advance_token();
        if (compile_failed) {
            free(params);
            return NULL;
        }
        return ast_prototype(name, name_line, params, param_count,
                             return_type, line);
    }
    Stmt *body = parse_block();
    if (compile_failed || body == NULL) {
        free(params);
        ast_free_stmt(body);
        return NULL;
    }
    return ast_function(name, name_line, params, param_count, return_type,
                        body, line);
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
        case TOK_RETURN: return parse_return();
        case TOK_FN:
            syntax_error("function definitions are only allowed at top level");
            return NULL;
        case TOK_IMPORT:
            syntax_error("import declarations are only allowed at top level");
            return NULL;
        case TOK_LBRACE: return parse_block();
        case TOK_IDENTIFIER: return parse_identifier_statement();
        default:
            syntax_error("expected a declaration, assignment, print, if, while, or block statement");
            return NULL;
    }
}

static Stmt *parse_import(void)
{
    const int line = lexer_token.line;
    advance_token(); /* import */
    if (compile_failed) return NULL;
    if (lexer_token.kind != TOK_STRING) {
        syntax_error("expected a string module path after 'import'");
        return NULL;
    }
    char *path = malloc(lexer_token.string_length + 1);
    if (path == NULL) {
        fprintf(stderr, "out of memory\n");
        exit(EXIT_FAILURE);
    }
    memcpy(path, lexer_token.string, lexer_token.string_length + 1);
    const size_t path_length = lexer_token.string_length;
    advance_token();
    if (compile_failed) {
        free(path);
        return NULL;
    }
    if (!expect_token(TOK_AS, "'as'")) {
        free(path);
        return NULL;
    }
    if (compile_failed) {
        free(path);
        return NULL;
    }
    if (lexer_token.kind != TOK_IDENTIFIER) {
        syntax_error("expected an import alias identifier after 'as'");
        free(path);
        return NULL;
    }
    char alias[BUGZERO_IDENTIFIER_MAX + 1];
    strcpy(alias, lexer_token.text);
    advance_token();
    if (compile_failed) {
        free(path);
        return NULL;
    }
    if (!expect_token(TOK_SEMICOLON, "';'")) {
        free(path);
        return NULL;
    }
    Stmt *stmt = ast_import(path, path_length, alias, line);
    free(path);
    return stmt;
}

static Stmt *parse_program(void)
{
    Stmt *first = NULL;
    Stmt **tail = &first;
    bool seen_non_import = false;
    advance_token();
    while (!compile_failed && lexer_token.kind != TOK_EOF) {
        Stmt *stmt;
        if (lexer_token.kind == TOK_IMPORT) {
            if (seen_non_import) {
                syntax_error("import declarations must appear before other top-level items");
                break;
            }
            stmt = parse_import();
        } else {
            seen_non_import = true;
            stmt = lexer_token.kind == TOK_FN
                 ? parse_function()
                 : parse_statement();
        }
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

typedef struct Module Module;

typedef struct ImportBinding {
    char alias[BUGZERO_IDENTIFIER_MAX + 1];
    int line;
    Stmt *stmt;
    Module *target;
} ImportBinding;

struct Module {
    char *source_path;
    char *resolved_path;
    char *resolved_dir;
    char *identity;
    Stmt *program;
    int end_line;
    ImportBinding *imports;
    size_t import_count;
    size_t import_capacity;
    Module *next;
};

static Module *semantic_module = NULL;
static Module *loaded_modules = NULL;
static Module *loaded_modules_tail = NULL;
static Module *entry_module = NULL;
static char *entry_directory = NULL;
static Module **compile_order_modules = NULL;
static size_t compile_order_module_count = 0;
static size_t compile_order_module_capacity = 0;
static Module **active_modules = NULL;
static size_t active_module_count = 0;
static size_t active_module_capacity = 0;

static void *module_alloc(size_t size)
{
    void *memory = malloc(size == 0 ? 1 : size);
    if (memory == NULL) {
        fprintf(stderr, "out of memory\n");
        exit(EXIT_FAILURE);
    }
    return memory;
}

static char *copy_string(const char *text)
{
    const size_t length = strlen(text);
    char *copy = module_alloc(length + 1);
    memcpy(copy, text, length + 1);
    return copy;
}

static char *copy_string_length(const char *text, size_t length)
{
    char *copy = module_alloc(length + 1);
    if (length > 0) memcpy(copy, text, length);
    copy[length] = '\0';
    return copy;
}

static char *normalize_path_join(const char *base_dir, const char *relative)
{
    const size_t base_length = base_dir != NULL ? strlen(base_dir) : 0;
    const size_t relative_length = strlen(relative);
    char *joined = module_alloc(base_length + relative_length + 2);
    if (base_length > 0) {
        memcpy(joined, base_dir, base_length);
        joined[base_length] = '/';
        memcpy(joined + base_length + 1, relative, relative_length + 1);
    } else {
        memcpy(joined, relative, relative_length + 1);
    }
    const bool absolute = joined[0] == '/';
    const size_t max_parts = base_length + relative_length + 2;
    char **parts = module_alloc(max_parts * sizeof *parts);
    size_t part_count = 0;
    char *scan = joined;
    while (*scan != '\0') {
        while (*scan == '/') ++scan;
        if (*scan == '\0') break;
        char *start = scan;
        while (*scan != '\0' && *scan != '/') ++scan;
        if (*scan == '/') {
            *scan = '\0';
            ++scan;
        }
        if (strcmp(start, ".") == 0) continue;
        if (strcmp(start, "..") == 0) {
            if (part_count > 0 && strcmp(parts[part_count - 1], "..") != 0) {
                --part_count;
            } else if (!absolute) {
                parts[part_count++] = start;
            }
            continue;
        }
        parts[part_count++] = start;
    }
    char *result;
    if (absolute && part_count == 0) {
        result = copy_string("/");
    } else if (!absolute && part_count == 0) {
        result = copy_string(".");
    } else {
        size_t length = absolute ? 1 : 0;
        for (size_t i = 0; i < part_count; ++i) {
            length += strlen(parts[i]);
            if (i > 0) ++length;
        }
        result = module_alloc(length + 1);
        char *out = result;
        if (absolute) *out++ = '/';
        for (size_t i = 0; i < part_count; ++i) {
            if (i > 0) *out++ = '/';
            const size_t length = strlen(parts[i]);
            memcpy(out, parts[i], length);
            out += length;
        }
        *out = '\0';
    }
    free(parts);
    free(joined);
    return result;
}

static char *path_dirname(const char *path)
{
    size_t length = strlen(path);
    while (length > 1 && path[length - 1] == '/') --length;
    const char *slash = NULL;
    for (size_t i = 0; i < length; ++i) {
        if (path[i] == '/') slash = path + i;
    }
    if (slash == NULL) return copy_string(".");
    if (slash == path) return copy_string("/");
    return copy_string_length(path, (size_t)(slash - path));
}

static char *current_working_directory(void)
{
    size_t size = 256;
    for (;;) {
        char *buffer = module_alloc(size);
        if (getcwd(buffer, size) != NULL) return buffer;
        free(buffer);
        if (errno != ERANGE) return copy_string(".");
        if (size > SIZE_MAX / 2) {
            fprintf(stderr, "out of memory\n");
            exit(EXIT_FAILURE);
        }
        size *= 2;
    }
}

static char *make_absolute_lexical(const char *path)
{
    if (path[0] == '/') return normalize_path_join("", path);
    char *cwd = current_working_directory();
    char *absolute = normalize_path_join(cwd, path);
    free(cwd);
    return absolute;
}

static char *canonicalize_existing(const char *path)
{
#ifndef _WIN32
    char *resolved = realpath(path, NULL);
    if (resolved == NULL) return NULL;
    char *copy = copy_string(resolved);
    free(resolved);
    return copy;
#else
    char *resolved = _fullpath(NULL, path, 0);
    if (resolved == NULL) return NULL;
    char *copy = copy_string(resolved);
    free(resolved);
    return copy;
#endif
}

typedef struct SplitPath {
    char *buffer;
    char **parts;
    size_t count;
} SplitPath;

static void split_path_components(const char *path, SplitPath *out)
{
    out->buffer = copy_string(path);
    out->parts = module_alloc((strlen(path) + 2) * sizeof *out->parts);
    out->count = 0;
    char *scan = out->buffer;
    while (*scan != '\0') {
        while (*scan == '/') ++scan;
        if (*scan == '\0') break;
        char *start = scan;
        while (*scan != '\0' && *scan != '/') ++scan;
        if (*scan == '/') {
            *scan = '\0';
            ++scan;
        }
        out->parts[out->count++] = start;
    }
}

static void free_split_path(SplitPath *path)
{
    free(path->parts);
    free(path->buffer);
}

static char *make_entry_relative_identity(const char *entry_dir,
                                          const char *resolved_path)
{
    SplitPath base;
    SplitPath target;
    split_path_components(entry_dir, &base);
    split_path_components(resolved_path, &target);
    size_t common = 0;
    while (common < base.count && common < target.count
           && strcmp(base.parts[common], target.parts[common]) == 0) {
        ++common;
    }
    const size_t base_remaining = base.count - common;
    const size_t target_remaining = target.count - common;
    const size_t segment_count = base_remaining + target_remaining;
    char *identity;
    if (segment_count == 0) {
        identity = copy_string(".");
    } else {
        size_t length = segment_count - 1;
        for (size_t i = 0; i < base_remaining; ++i) length += 2;
        for (size_t i = 0; i < target_remaining; ++i) {
            length += strlen(target.parts[common + i]);
        }
        identity = module_alloc(length + 1);
        char *out = identity;
        bool first = true;
        for (size_t i = 0; i < base_remaining; ++i) {
            if (!first) *out++ = '/';
            *out++ = '.';
            *out++ = '.';
            first = false;
        }
        for (size_t i = 0; i < target_remaining; ++i) {
            if (!first) *out++ = '/';
            const char *part = target.parts[common + i];
            const size_t part_length = strlen(part);
            memcpy(out, part, part_length);
            out += part_length;
            first = false;
        }
        *out = '\0';
    }
    free_split_path(&base);
    free_split_path(&target);
    return identity;
}

static bool is_absolute_module_path(const char *path, size_t length)
{
    if (length == 0) return false;
    if (path[0] == '/' || path[0] == '\\') return true;
    if (length >= 2 && isalpha((unsigned char)path[0]) && path[1] == ':') {
        return true;
    }
    return false;
}

static char *format_quoted_message(const char *prefix, const char *text,
                                   size_t length, const char *suffix)
{
    const size_t prefix_length = strlen(prefix);
    const size_t suffix_length = strlen(suffix);
    char *message = module_alloc(prefix_length + length + suffix_length + 1);
    memcpy(message, prefix, prefix_length);
    if (length > 0) memcpy(message + prefix_length, text, length);
    memcpy(message + prefix_length + length, suffix, suffix_length + 1);
    return message;
}

static void append_compile_order(Module *module)
{
    if (compile_order_module_count == compile_order_module_capacity) {
        size_t capacity = compile_order_module_capacity == 0
                        ? 8 : compile_order_module_capacity * 2;
        if (capacity <= compile_order_module_capacity
            || capacity > SIZE_MAX / sizeof *compile_order_modules) {
            fprintf(stderr, "out of memory\n");
            exit(EXIT_FAILURE);
        }
        Module **grown = realloc(compile_order_modules,
                                 capacity * sizeof *grown);
        if (grown == NULL) {
            fprintf(stderr, "out of memory\n");
            exit(EXIT_FAILURE);
        }
        compile_order_modules = grown;
        compile_order_module_capacity = capacity;
    }
    compile_order_modules[compile_order_module_count++] = module;
}

static void active_push(Module *module)
{
    if (active_module_count == active_module_capacity) {
        size_t capacity = active_module_capacity == 0
                        ? 8 : active_module_capacity * 2;
        if (capacity <= active_module_capacity
            || capacity > SIZE_MAX / sizeof *active_modules) {
            fprintf(stderr, "out of memory\n");
            exit(EXIT_FAILURE);
        }
        Module **grown = realloc(active_modules, capacity * sizeof *grown);
        if (grown == NULL) {
            fprintf(stderr, "out of memory\n");
            exit(EXIT_FAILURE);
        }
        active_modules = grown;
        active_module_capacity = capacity;
    }
    active_modules[active_module_count++] = module;
}

static void active_pop(void)
{
    if (active_module_count > 0) --active_module_count;
}

static size_t find_active_module(const char *resolved_path)
{
    for (size_t i = 0; i < active_module_count; ++i) {
        if (strcmp(active_modules[i]->resolved_path, resolved_path) == 0) {
            return i;
        }
    }
    return SIZE_MAX;
}

static Module *find_loaded_module(const char *resolved_path)
{
    for (Module *module = loaded_modules; module != NULL;
         module = module->next) {
        if (strcmp(module->resolved_path, resolved_path) == 0) {
            return module;
        }
    }
    return NULL;
}

static Module *add_module(const char *source_path, const char *resolved_path)
{
    Module *module = calloc(1, sizeof *module);
    if (module == NULL) {
        fprintf(stderr, "out of memory\n");
        exit(EXIT_FAILURE);
    }
    module->source_path = copy_string(source_path);
    module->resolved_path = copy_string(resolved_path);
    module->resolved_dir = path_dirname(resolved_path);
    module->identity = make_entry_relative_identity(entry_directory,
                                                    resolved_path);
    if (loaded_modules_tail != NULL) {
        loaded_modules_tail->next = module;
    } else {
        loaded_modules = module;
    }
    loaded_modules_tail = module;
    return module;
}

static void add_import_binding(Module *importer, Stmt *stmt, Module *target)
{
    if (importer->import_count == importer->import_capacity) {
        size_t capacity = importer->import_capacity == 0
                        ? 4 : importer->import_capacity * 2;
        if (capacity <= importer->import_capacity
            || capacity > SIZE_MAX / sizeof *importer->imports) {
            fprintf(stderr, "out of memory\n");
            exit(EXIT_FAILURE);
        }
        ImportBinding *grown = realloc(importer->imports,
                                       capacity * sizeof *grown);
        if (grown == NULL) {
            fprintf(stderr, "out of memory\n");
            exit(EXIT_FAILURE);
        }
        importer->imports = grown;
        importer->import_capacity = capacity;
    }
    ImportBinding *binding = &importer->imports[importer->import_count++];
    memset(binding, 0, sizeof *binding);
    strcpy(binding->alias, stmt->name);
    binding->line = stmt->line;
    binding->stmt = stmt;
    binding->target = target;
}

static bool report_module_error(Module *module, int line, char *message)
{
    const char *previous = source_path;
    source_path = module->source_path;
    semantic_error(line, message);
    source_path = previous;
    free(message);
    return false;
}

static char *build_cycle_message(size_t start_index)
{
    const size_t cyclic_count = active_module_count - start_index;
    size_t length = strlen("import cycle: ");
    for (size_t i = 0; i < cyclic_count; ++i) {
        length += strlen(active_modules[start_index + i]->identity);
    }
    length += strlen(active_modules[start_index]->identity);
    length += cyclic_count * 4;
    char *message = module_alloc(length + 1);
    char *out = message;
    const char *prefix = "import cycle: ";
    const size_t prefix_length = strlen(prefix);
    memcpy(out, prefix, prefix_length);
    out += prefix_length;
    for (size_t i = 0; i <= cyclic_count; ++i) {
        if (i > 0) {
            memcpy(out, " -> ", 4);
            out += 4;
        }
        const char *identity = i < cyclic_count
                             ? active_modules[start_index + i]->identity
                             : active_modules[start_index]->identity;
        const size_t identity_length = strlen(identity);
        memcpy(out, identity, identity_length);
        out += identity_length;
    }
    *out = '\0';
    return message;
}

static bool parse_module_file(Module *module, FILE *file)
{
    const char *previous = source_path;
    source_path = module->source_path;
    yyin = file;
    yylineno = 1;
    lexer_failed = false;
    yyrestart(file);
    module->program = parse_program();
    module->end_line = yylineno;
    source_path = previous;
    return !compile_failed;
}

static bool load_module_imports(Module *module);

static bool process_import(Module *importer, Stmt *stmt)
{
    const char *literal = stmt->import_path;
    const size_t literal_length = stmt->import_path_length;
    if (literal_length == 0
        || memchr(literal, '\0', literal_length) != NULL
        || is_absolute_module_path(literal, literal_length)) {
        char *message = format_quoted_message("invalid module path '",
                                               literal, literal_length, "'");
        return report_module_error(importer, stmt->line, message);
    }

    char *resolved_abs = normalize_path_join(importer->resolved_dir, literal);
    char *display_dir = path_dirname(importer->source_path);
    char *display_target = normalize_path_join(display_dir, literal);
    free(display_dir);
    char *canonical_target = canonicalize_existing(resolved_abs);
    const char *resolved_key = canonical_target != NULL
                             ? canonical_target : resolved_abs;

    if (canonical_target != NULL) {
        const size_t cycle_start = find_active_module(canonical_target);
        if (cycle_start != SIZE_MAX) {
            char *message = build_cycle_message(cycle_start);
            free(resolved_abs);
            free(display_target);
            free(canonical_target);
            return report_module_error(importer, stmt->line, message);
        }
    }

    for (size_t i = 0; i < importer->import_count; ++i) {
        if (strcmp(importer->imports[i].target->resolved_path,
                   resolved_key) == 0) {
            char *message = format_quoted_message(
                "module '", literal, literal_length,
                "' is imported more than once");
            free(resolved_abs);
            free(display_target);
            free(canonical_target);
            return report_module_error(importer, stmt->line, message);
        }
    }

    for (size_t i = 0; i < importer->import_count; ++i) {
        if (strcmp(importer->imports[i].alias, stmt->name) == 0) {
            char *message = format_quoted_message(
                "module alias '", stmt->name, strlen(stmt->name),
                "' is already used in this file");
            free(resolved_abs);
            free(display_target);
            free(canonical_target);
            return report_module_error(importer, stmt->line, message);
        }
    }

    struct stat file_status;
    if (stat(resolved_abs, &file_status) != 0
        || !S_ISREG(file_status.st_mode)) {
        char *message = format_quoted_message("cannot read module '",
                                               literal, literal_length, "'");
        free(resolved_abs);
        free(display_target);
        free(canonical_target);
        return report_module_error(importer, stmt->line, message);
    }
    FILE *file = fopen(resolved_abs, "r");
    if (file == NULL) {
        char *message = format_quoted_message("cannot read module '",
                                               literal, literal_length, "'");
        free(resolved_abs);
        free(display_target);
        free(canonical_target);
        return report_module_error(importer, stmt->line, message);
    }
    if (canonical_target == NULL) {
        canonical_target = canonicalize_existing(resolved_abs);
    }
    const char *target_resolved = canonical_target != NULL
                                 ? canonical_target : resolved_abs;
    Module *target = find_loaded_module(target_resolved);
    if (target != NULL) {
        fclose(file);
        yyin = NULL;
        add_import_binding(importer, stmt, target);
        free(resolved_abs);
        free(display_target);
        if (canonical_target != NULL) free(canonical_target);
        return true;
    }

    target = add_module(display_target, target_resolved);
    if (!parse_module_file(target, file)) {
        fclose(file);
        yyin = NULL;
        free(resolved_abs);
        free(display_target);
        if (canonical_target != NULL) free(canonical_target);
        return false;
    }
    fclose(file);
    yyin = NULL;
    add_import_binding(importer, stmt, target);
    active_push(target);
    const bool ok = load_module_imports(target);
    active_pop();
    if (ok) append_compile_order(target);
    free(resolved_abs);
    free(display_target);
    if (canonical_target != NULL) free(canonical_target);
    return ok;
}

static bool load_module_imports(Module *module)
{
    for (Stmt *stmt = module->program; stmt != NULL;
         stmt = stmt->next) {
        if (stmt->kind != STMT_IMPORT) break;
        if (!process_import(module, stmt)) return false;
    }
    return true;
}

static bool load_program(const char *input_path, FILE *entry_file)
{
    char *entry_resolved = canonicalize_existing(input_path);
    if (entry_resolved == NULL) entry_resolved = make_absolute_lexical(input_path);
    entry_directory = path_dirname(entry_resolved);
    Module *entry = add_module(input_path, entry_resolved);
    free(entry_resolved);
    entry_module = entry;
    if (!parse_module_file(entry, entry_file)) {
        fclose(entry_file);
        yyin = NULL;
        return false;
    }
    fclose(entry_file);
    yyin = NULL;
    active_push(entry);
    const bool ok = load_module_imports(entry);
    active_pop();
    if (!ok) return false;
    append_compile_order(entry);
    source_path = entry->source_path;
    return true;
}

static void free_modules(void)
{
    Module *module = loaded_modules;
    while (module != NULL) {
        Module *next = module->next;
        ast_free_stmt(module->program);
        free(module->imports);
        free(module->source_path);
        free(module->resolved_path);
        free(module->resolved_dir);
        free(module->identity);
        free(module);
        module = next;
    }
    loaded_modules = NULL;
    loaded_modules_tail = NULL;
    entry_module = NULL;
    free(entry_directory);
    entry_directory = NULL;
    free(compile_order_modules);
    compile_order_modules = NULL;
    compile_order_module_count = 0;
    compile_order_module_capacity = 0;
    free(active_modules);
    active_modules = NULL;
    active_module_count = 0;
    active_module_capacity = 0;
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

static int find_semantic_function(const char *name)
{
    for (size_t i = semantic_function_count; i > 0; --i) {
        if (strcmp(semantic_functions[i - 1].name, name) == 0) {
            return (int)(i - 1);
        }
    }
    return -1;
}

static int find_definition_index(const char *name)
{
    for (const Stmt *stmt = semantic_program; stmt != NULL; stmt = stmt->next) {
        if (stmt->kind == STMT_FUNCTION && strcmp(stmt->name, name) == 0) {
            return stmt->function_index;
        }
    }
    return -1;
}

static int add_semantic_function(const char *name, Stmt *decl, int line)
{
    if (semantic_function_count == semantic_function_capacity) {
        size_t new_capacity = semantic_function_capacity == 0
                            ? 8 : semantic_function_capacity * 2;
        if (new_capacity <= semantic_function_capacity
            || new_capacity > SIZE_MAX / sizeof *semantic_functions) {
            semantic_error(line, "unable to allocate function table");
            return -1;
        }
        SemanticFunction *grown = realloc(semantic_functions,
                                          new_capacity * sizeof *grown);
        if (grown == NULL) {
            semantic_error(line, "unable to allocate function table");
            return -1;
        }
        semantic_functions = grown;
        semantic_function_capacity = new_capacity;
    }
    const int index = (int)semantic_function_count;
    SemanticFunction *entry = &semantic_functions[semantic_function_count++];
    strcpy(entry->name, name);
    entry->decl = decl;
    entry->definition = NULL;
    entry->definition_index = decl->kind == STMT_FUNCTION
                            ? decl->function_index
                            : find_definition_index(name);
    entry->first_prototype_line = decl->kind == STMT_PROTOTYPE
                                ? decl->line : 0;
    return index;
}

static void format_function_type(ValueType type, bool is_array,
                                 char *buffer, size_t size)
{
    snprintf(buffer, size, "%s%s", value_type_name(type),
             is_array ? "[]" : "");
}

static bool function_signatures_match(const Stmt *declaration,
                                      const Stmt *candidate,
                                      char *detail, size_t detail_size)
{
    if (declaration->param_count != candidate->param_count) {
        snprintf(detail, detail_size, "expected %zu parameter(s), got %zu",
                 declaration->param_count, candidate->param_count);
        return false;
    }
    for (size_t i = 0; i < declaration->param_count; ++i) {
        const Param *expected = &declaration->params[i];
        const Param *actual = &candidate->params[i];
        if (expected->type != actual->type
            || expected->is_array != actual->is_array) {
            char expected_type[32];
            char actual_type[32];
            format_function_type(expected->type, expected->is_array,
                                 expected_type, sizeof expected_type);
            format_function_type(actual->type, actual->is_array,
                                 actual_type, sizeof actual_type);
            snprintf(detail, detail_size, "parameter %zu must be %s, got %s",
                     i + 1, expected_type, actual_type);
            return false;
        }
    }
    if (declaration->return_type != candidate->return_type) {
        snprintf(detail, detail_size, "must return %s, got %s",
                 value_type_name(declaration->return_type),
                 value_type_name(candidate->return_type));
        return false;
    }
    return true;
}

static bool validate_parameter_names(const Stmt *function)
{
    for (size_t i = 0; i < function->param_count; ++i) {
        for (size_t j = 0; j < i; ++j) {
            if (strcmp(function->params[i].name,
                       function->params[j].name) == 0) {
                char message[128];
                snprintf(message, sizeof message,
                         "variable '%s' is already declared",
                         function->params[i].name);
                semantic_error(function->params[i].line, message);
                return false;
            }
        }
    }
    return true;
}

static void assign_function_indices(void)
{
    int next_index = 0;
    for (size_t m = 0; m < compile_order_module_count; ++m) {
        const Module *module = compile_order_modules[m];
        Stmt *program = module != NULL ? module->program : NULL;
        for (Stmt *stmt = program; stmt != NULL; stmt = stmt->next) {
            if (stmt->kind == STMT_FUNCTION) {
                stmt->function_index = next_index++;
            }
        }
    }
}

static bool analyze_expr(Expr *expr, ValueType *out_type);

static bool scalar_types_convert(ValueType actual, ValueType expected)
{
    if (expected == VALUE_TYPE_STRING) return actual == VALUE_TYPE_STRING;
    if (expected == VALUE_TYPE_INT || expected == VALUE_TYPE_BOOL) {
        return actual == VALUE_TYPE_INT || actual == VALUE_TYPE_BOOL;
    }
    return false;
}

static const char *call_display_name(const Expr *expr, char *buffer,
                                     size_t size)
{
    if (expr != NULL && expr->kind == EXPR_CALL && expr->is_qualified) {
        snprintf(buffer, size, "%s.%s", expr->qualifier, expr->name);
        return buffer;
    }
    return expr != NULL ? expr->name : "";
}

static bool analyze_value_expr(Expr *expr, ValueType *out_type)
{
    ValueType type = VALUE_TYPE_INT;
    if (!analyze_expr(expr, &type)) return false;
    if (type == VALUE_TYPE_VOID) {
        char target[2 * (BUGZERO_IDENTIFIER_MAX + 1) + 2];
        const char *name = call_display_name(expr, target, sizeof target);
        char message[192];
        snprintf(message, sizeof message,
                 "void function '%s' does not return a value", name);
        semantic_error(expr->line, message);
        return false;
    }
    if (out_type != NULL) *out_type = type;
    return true;
}

static Module *find_imported_module(const Module *importer,
                                    const char *alias)
{
    if (importer == NULL) return NULL;
    for (size_t i = 0; i < importer->import_count; ++i) {
        if (strcmp(importer->imports[i].alias, alias) == 0) {
            return importer->imports[i].target;
        }
    }
    return NULL;
}

static Stmt *find_exported_function(const Module *module, const char *name)
{
    if (module == NULL) return NULL;
    for (Stmt *stmt = module->program; stmt != NULL; stmt = stmt->next) {
        if (stmt->kind == STMT_FUNCTION
            && strcmp(stmt->name, name) == 0) {
            return stmt;
        }
    }
    return NULL;
}

static bool analyze_resolved_call(Expr *expr, Stmt *function,
                                  int function_index,
                                  const char *target_name)
{
    if (expr->argument_count != function->param_count) {
        char types[4096];
        size_t offset = 0;
        types[0] = '\0';
        for (size_t p = 0; p < function->param_count; ++p) {
            int written = snprintf(types + offset, sizeof types - offset,
                                   "%s%s%s", p == 0 ? "" : ", ",
                                   value_type_name(function->params[p].type),
                                   function->params[p].is_array ? "[]" : "");
            if (written < 0 || (size_t)written >= sizeof types - offset) {
                semantic_error(expr->line, "function signature is too long");
                return false;
            }
            offset += (size_t)written;
        }
        char message[4608];
        snprintf(message, sizeof message,
                 "function '%s' expects %zu argument(s) with types (%s), got %zu",
                 target_name, function->param_count, types,
                 expr->argument_count);
        semantic_error(expr->line, message);
        return false;
    }
    for (size_t i = 0; i < expr->argument_count; ++i) {
        Expr *argument = expr->arguments[i];
        const Param *param = &function->params[i];
        if (param->is_array) {
            if (argument->kind != EXPR_IDENTIFIER) {
                char message[256];
                snprintf(message, sizeof message,
                         "argument %zu of function '%s' must be %s[]",
                         i + 1, target_name,
                         value_type_name(param->type));
                semantic_error(argument->line, message);
                return false;
            }
            const int slot = find_symbol(argument->name);
            if (slot < 0) {
                char message[128];
                snprintf(message, sizeof message,
                         "variable '%s' is not declared", argument->name);
                semantic_error(argument->line, message);
                return false;
            }
            if (!symbol_is_array[slot]) {
                char message[256];
                snprintf(message, sizeof message,
                         "argument %zu of function '%s' must be %s[], got non-array variable '%s'",
                         i + 1, target_name,
                         value_type_name(param->type), argument->name);
                semantic_error(argument->line, message);
                return false;
            }
            if (symbol_array_types[slot] != param->type) {
                char message[256];
                snprintf(message, sizeof message,
                         "argument %zu of function '%s' must be %s[], got %s[]",
                         i + 1, target_name,
                         value_type_name(param->type),
                         value_type_name(symbol_array_types[slot]));
                semantic_error(argument->line, message);
                return false;
            }
            argument->slot = slot;
            argument->is_array = true;
            argument->array_element_type = symbol_array_types[slot];
            argument->type = VALUE_TYPE_VOID;
            continue;
        }
        ValueType argument_type = VALUE_TYPE_INT;
        if (!analyze_value_expr(argument, &argument_type)) {
            return false;
        }
        const ValueType expected = param->type;
        if (!scalar_types_convert(argument_type, expected)) {
            char message[256];
            snprintf(message, sizeof message,
                     "argument %zu of function '%s' must be %s, got %s",
                     i + 1, target_name, value_type_name(expected),
                     value_type_name(argument_type));
            semantic_error(expr->line, message);
            return false;
        }
    }
    expr->function_index = function_index;
    expr->call_return_type = function->return_type;
    expr->type = function->return_type;
    return true;
}

static bool analyze_expr(Expr *expr, ValueType *out_type)
{
    if (out_type != NULL) *out_type = VALUE_TYPE_INT;
    if (expr == NULL || compile_failed) return false;
    switch (expr->kind) {
        case EXPR_INTEGER:
            expr->type = VALUE_TYPE_INT;
            if (out_type != NULL) *out_type = expr->type;
            return true;
        case EXPR_BOOLEAN:
            expr->type = VALUE_TYPE_BOOL;
            if (out_type != NULL) *out_type = expr->type;
            return true;
        case EXPR_STRING:
            expr->type = VALUE_TYPE_STRING;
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
            if (symbol_is_array[slot]) {
                char message[160];
                snprintf(message, sizeof message,
                         "array '%s' cannot be used as a value", expr->name);
                semantic_error(expr->line, message);
                return false;
            }
            expr->slot = slot;
            expr->type = symbol_types[slot];
            if (out_type != NULL) *out_type = expr->type;
            return true;
        }
        case EXPR_INDEX: {
            const int slot = find_symbol(expr->name);
            if (slot < 0) {
                char message[128];
                snprintf(message, sizeof message,
                         "variable '%s' is not declared", expr->name);
                semantic_error(expr->line, message);
                return false;
            }
            if (!symbol_is_array[slot]) {
                char message[160];
                snprintf(message, sizeof message,
                         "cannot index non-array variable '%s'", expr->name);
                semantic_error(expr->line, message);
                return false;
            }
            ValueType index_type = VALUE_TYPE_INT;
            if (!analyze_value_expr(expr->index, &index_type)) return false;
            if (index_type == VALUE_TYPE_STRING) {
                semantic_error(expr->index->line,
                               "array index must be int or bool, not string");
                return false;
            }
            expr->slot = slot;
            expr->array_element_type = symbol_array_types[slot];
            expr->type = expr->array_element_type;
            if (out_type != NULL) *out_type = expr->type;
            return true;
        }
        case EXPR_CALL: {
            if (expr->is_qualified) {
                char target[2 * (BUGZERO_IDENTIFIER_MAX + 1) + 2];
                snprintf(target, sizeof target, "%s.%s",
                         expr->qualifier, expr->name);
                Module *target_module = find_imported_module(
                    semantic_module, expr->qualifier);
                if (target_module == NULL) {
                    char message[192];
                    snprintf(message, sizeof message,
                             "module '%s' is not imported",
                             expr->qualifier);
                    semantic_error(expr->line, message);
                    return false;
                }
                Stmt *function = find_exported_function(target_module,
                                                        expr->name);
                if (function == NULL) {
                    char message[256];
                    snprintf(message, sizeof message,
                             "module '%s' does not export function '%s'",
                             expr->qualifier, expr->name);
                    semantic_error(expr->line, message);
                    return false;
                }
                if (!analyze_resolved_call(expr, function,
                                           function->function_index, target)) {
                    return false;
                }
                if (out_type != NULL) *out_type = expr->type;
                return true;
            }
            BuiltinKind builtin = expr->builtin != BUILTIN_NONE
                                ? expr->builtin
                                : ast_builtin_kind(expr->name);
            if (builtin != BUILTIN_NONE) {
                const size_t expected_count =
                    builtin == BUILTIN_INPUT || builtin == BUILTIN_EOF ? 0 : 1;
                if (expr->argument_count != expected_count) {
                    char message[192];
                    snprintf(message, sizeof message,
                             "built-in '%s' expects %zu argument(s), got %zu",
                             ast_builtin_name(builtin), expected_count,
                             expr->argument_count);
                    semantic_error(expr->line, message);
                    return false;
                }
                expr->builtin = builtin;
                expr->function_index = -1;
                if (builtin == BUILTIN_INPUT) {
                    expr->type = VALUE_TYPE_STRING;
                } else if (builtin == BUILTIN_EOF) {
                    expr->type = VALUE_TYPE_BOOL;
                } else if (builtin == BUILTIN_TO_INT) {
                    ValueType argument_type = VALUE_TYPE_INT;
                    if (!analyze_value_expr(expr->arguments[0], &argument_type)) {
                        return false;
                    }
                    if (argument_type != VALUE_TYPE_STRING) {
                        char message[192];
                        snprintf(message, sizeof message,
                                 "argument 1 of built-in 'to_int' must be string, got %s",
                                 value_type_name(argument_type));
                        semantic_error(expr->line, message);
                        return false;
                    }
                    expr->type = VALUE_TYPE_INT;
                } else if (builtin == BUILTIN_TO_STRING) {
                    ValueType argument_type = VALUE_TYPE_INT;
                    if (!analyze_value_expr(expr->arguments[0], &argument_type)) {
                        return false;
                    }
                    if (argument_type != VALUE_TYPE_INT
                        && argument_type != VALUE_TYPE_BOOL) {
                        char message[192];
                        snprintf(message, sizeof message,
                                 "argument 1 of built-in 'to_string' must be int or bool, got %s",
                                 value_type_name(argument_type));
                        semantic_error(expr->line, message);
                        return false;
                    }
                    expr->type = VALUE_TYPE_STRING;
                } else { /* BUILTIN_LENGTH */
                    Expr *argument = expr->arguments[0];
                    if (argument->kind == EXPR_IDENTIFIER) {
                        const int slot = find_symbol(argument->name);
                        if (slot < 0) {
                            char message[128];
                            snprintf(message, sizeof message,
                                     "variable '%s' is not declared",
                                     argument->name);
                            semantic_error(argument->line, message);
                            return false;
                        }
                        if (symbol_is_array[slot]) {
                            argument->slot = slot;
                            argument->is_array = true;
                            argument->array_element_type =
                                symbol_array_types[slot];
                            argument->type = VALUE_TYPE_VOID;
                            expr->is_length_call = true;
                        } else if (symbol_types[slot] == VALUE_TYPE_STRING) {
                            argument->slot = slot;
                            argument->type = VALUE_TYPE_STRING;
                        } else {
                            char message[192];
                            snprintf(message, sizeof message,
                                     "length expects an array or string, but '%s' is not an array or string",
                                     argument->name);
                            semantic_error(argument->line, message);
                            return false;
                        }
                    } else {
                        ValueType argument_type = VALUE_TYPE_INT;
                        if (!analyze_value_expr(argument, &argument_type)) {
                            return false;
                        }
                        if (argument_type != VALUE_TYPE_STRING) {
                            semantic_error(argument->line,
                                           "length expects an array variable, array parameter, or string value");
                            return false;
                        }
                        expr->is_length_call = false;
                    }
                    expr->type = VALUE_TYPE_INT;
                }
                expr->call_return_type = expr->type;
                if (out_type != NULL) *out_type = expr->type;
                return true;
            }
            const int function_index = find_semantic_function(expr->name);
            if (function_index < 0) {
                char message[128];
                snprintf(message, sizeof message,
                         "function '%s' is not declared", expr->name);
                semantic_error(expr->line, message);
                return false;
            }
            if (!analyze_resolved_call(
                    expr, semantic_functions[function_index].decl,
                    semantic_functions[function_index].definition_index,
                    expr->name)) {
                return false;
            }
            if (out_type != NULL) *out_type = expr->type;
            return true;
        }
        case EXPR_UNARY: {
            ValueType operand_type = VALUE_TYPE_INT;
            if (!analyze_value_expr(expr->left, &operand_type)) return false;
            if (operand_type == VALUE_TYPE_STRING) {
                char message[128];
                snprintf(message, sizeof message,
                         "unary '%s' is not supported for strings",
                         expr->unary_op == UNARY_NEGATE ? "-" : "!");
                semantic_error(expr->line, message);
                return false;
            }
            expr->type = expr->unary_op == UNARY_NEGATE
                       ? VALUE_TYPE_INT : VALUE_TYPE_BOOL;
            if (out_type != NULL) *out_type = expr->type;
            return true;
        }
        case EXPR_BINARY: {
            ValueType left_type = VALUE_TYPE_INT;
            ValueType right_type = VALUE_TYPE_INT;
            if (!analyze_value_expr(expr->left, &left_type)) return false;
            if (!analyze_value_expr(expr->right, &right_type)) return false;
            const bool left_string = left_type == VALUE_TYPE_STRING;
            const bool right_string = right_type == VALUE_TYPE_STRING;
            switch (expr->binary_op) {
                case BINARY_ADD:
                    if (left_string && right_string) {
                        expr->type = VALUE_TYPE_STRING;
                    } else if (left_string || right_string) {
                        semantic_error(expr->line,
                                       "operator '+' cannot mix strings with int or bool");
                        return false;
                    } else {
                        expr->type = VALUE_TYPE_INT;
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
                    expr->type = VALUE_TYPE_INT;
                    break;
                case BINARY_EQUAL:
                case BINARY_NOT_EQUAL:
                    if (left_string != right_string) {
                        char message[160];
                        snprintf(message, sizeof message,
                                 "operator '%s' cannot compare strings with int or bool",
                                 binary_op_text(expr->binary_op));
                        semantic_error(expr->line, message);
                        return false;
                    }
                    expr->type = VALUE_TYPE_BOOL;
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
                    expr->type = VALUE_TYPE_BOOL;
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
                    expr->type = VALUE_TYPE_BOOL;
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

static bool analyze_array_declaration(Stmt *stmt)
{
    if (declared_here(stmt->name)) {
        char message[128];
        snprintf(message, sizeof message,
                 "variable '%s' is already declared", stmt->name);
        semantic_error(stmt->name_line, message);
        return false;
    }
    if (stmt->has_declared_length) {
        if (stmt->declared_length <= 0) {
            semantic_error(stmt->line, "array length must be positive");
            return false;
        }
        if (stmt->declared_length > BUGZERO_ARRAY_LENGTH_MAX) {
            semantic_error(stmt->line,
                           "array length exceeds maximum of 65536");
            return false;
        }
    }
    const size_t count = stmt->array_initializer_count;
    if (stmt->has_declared_length
        && count > (size_t)stmt->declared_length) {
        char message[192];
        snprintf(message, sizeof message,
                 "array '%s' has %zu initializer elements but declared length is %lld",
                 stmt->name, count, (long long)stmt->declared_length);
        semantic_error(stmt->line, message);
        return false;
    }
    if (count > BUGZERO_ARRAY_LENGTH_MAX) {
        semantic_error(stmt->line,
                       "array length exceeds maximum of 65536");
        return false;
    }

    bool saw_int = false;
    bool saw_bool = false;
    bool saw_string = false;
    for (size_t i = 0; i < count; ++i) {
        Expr *initializer = stmt->array_initializers[i];
        ValueType initializer_type = VALUE_TYPE_INT;
        if (!analyze_value_expr(initializer, &initializer_type)) {
            return false;
        }
        if (stmt->has_type_annotation) {
            if (!scalar_types_convert(initializer_type,
                                      stmt->annotation_type)) {
                char message[256];
                snprintf(message, sizeof message,
                         "array '%s' is declared %s[] but element %zu has type %s",
                         stmt->name,
                         value_type_name(stmt->annotation_type),
                         i + 1, value_type_name(initializer_type));
                semantic_error(initializer->line, message);
                return false;
            }
            continue;
        }
        if (initializer_type == VALUE_TYPE_STRING) {
            if (saw_int || saw_bool) {
                char message[256];
                snprintf(message, sizeof message,
                         "array '%s' initializer cannot mix strings with int or bool",
                         stmt->name);
                semantic_error(initializer->line, message);
                return false;
            }
            saw_string = true;
        } else {
            if (saw_string) {
                char message[256];
                snprintf(message, sizeof message,
                         "array '%s' initializer cannot mix strings with int or bool",
                         stmt->name);
                semantic_error(initializer->line, message);
                return false;
            }
            if (initializer_type == VALUE_TYPE_BOOL) saw_bool = true;
            else saw_int = true;
        }
    }

    const ValueType element_type = stmt->has_type_annotation
                                 ? stmt->annotation_type
                                 : (saw_string ? VALUE_TYPE_STRING
                                    : (saw_bool && !saw_int
                                       ? VALUE_TYPE_BOOL : VALUE_TYPE_INT));
    const int64_t resolved_length = stmt->has_declared_length
                                  ? stmt->declared_length : (int64_t)count;
    const int slot = add_symbol(stmt->name, stmt->line, element_type, true,
                                element_type);
    if (slot < 0) return false;
    stmt->slot = slot;
    stmt->array_element_type = element_type;
    stmt->resolved_array_length = resolved_length;
    return true;
}

static bool analyze_stmt(Stmt *stmt, size_t loop_depth)
{
    if (stmt == NULL || compile_failed) return false;
    switch (stmt->kind) {
        case STMT_IMPORT:
            return true;
        case STMT_LET: {
            if (stmt->is_array_decl) return analyze_array_declaration(stmt);
            if (declared_here(stmt->name)) {
                char message[128];
                snprintf(message, sizeof message,
                         "variable '%s' is already declared", stmt->name);
                semantic_error(stmt->name_line, message);
                return false;
            }
            ValueType initializer_type = VALUE_TYPE_INT;
            if (!analyze_value_expr(stmt->expr, &initializer_type)) return false;
            ValueType variable_type = initializer_type;
            if (stmt->has_type_annotation) {
                if (!scalar_types_convert(initializer_type,
                                          stmt->annotation_type)) {
                    char message[256];
                    snprintf(message, sizeof message,
                             "cannot initialize %s variable '%s' with %s",
                             value_type_name(stmt->annotation_type),
                             stmt->name,
                             value_type_name(initializer_type));
                    semantic_error(stmt->line, message);
                    return false;
                }
                variable_type = stmt->annotation_type;
            }
            const int slot = add_symbol(stmt->name, stmt->line, variable_type,
                                        false, VALUE_TYPE_VOID);
            if (slot < 0) return false;
            stmt->slot = slot;
            stmt->scalar_type = variable_type;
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
            if (symbol_is_array[slot]) {
                char message[160];
                snprintf(message, sizeof message,
                         "cannot assign to array '%s'", stmt->name);
                semantic_error(stmt->line, message);
                return false;
            }
            ValueType value_type = VALUE_TYPE_INT;
            if (!analyze_value_expr(stmt->expr, &value_type)) return false;
            const ValueType variable_type = symbol_types[slot];
            if (!scalar_types_convert(value_type, variable_type)) {
                char message[192];
                const char *actual = value_type == VALUE_TYPE_STRING
                                   ? "a string"
                                   : (value_type == VALUE_TYPE_BOOL
                                      ? "a bool" : "an int");
                snprintf(message, sizeof message,
                         "cannot assign %s to %s variable '%s'",
                         actual, value_type_name(variable_type), stmt->name);
                semantic_error(stmt->line, message);
                return false;
            }
            stmt->slot = slot;
            return true;
        }
        case STMT_INDEX_ASSIGN: {
            const int slot = find_symbol(stmt->name);
            if (slot < 0) {
                char message[128];
                snprintf(message, sizeof message,
                         "variable '%s' is not declared", stmt->name);
                semantic_error(stmt->line, message);
                return false;
            }
            if (!symbol_is_array[slot]) {
                char message[160];
                snprintf(message, sizeof message,
                         "cannot index non-array variable '%s'", stmt->name);
                semantic_error(stmt->line, message);
                return false;
            }
            ValueType index_type = VALUE_TYPE_INT;
            if (!analyze_value_expr(stmt->index, &index_type)) return false;
            if (index_type == VALUE_TYPE_STRING) {
                semantic_error(stmt->index->line,
                               "array index must be int or bool, not string");
                return false;
            }
            ValueType value_type = VALUE_TYPE_INT;
            if (!analyze_value_expr(stmt->expr, &value_type)) return false;
            const ValueType element_type = symbol_array_types[slot];
            if (!scalar_types_convert(value_type, element_type)) {
                char message[256];
                snprintf(message, sizeof message,
                         "array '%s' expects %s elements, got %s",
                         stmt->name, value_type_name(element_type),
                         value_type_name(value_type));
                semantic_error(stmt->line, message);
                return false;
            }
            stmt->slot = slot;
            stmt->array_element_type = element_type;
            return true;
        }
        case STMT_PRINT:
            return analyze_value_expr(stmt->expr, NULL);
        case STMT_IF: {
            ValueType condition_type = VALUE_TYPE_INT;
            if (!analyze_value_expr(stmt->expr, &condition_type)) return false;
            if (condition_type == VALUE_TYPE_STRING) {
                semantic_error(stmt->expr->line,
                               "if condition must be int or bool, not string");
                return false;
            }
            if (!analyze_stmt(stmt->then_branch, loop_depth)) return false;
            return stmt->else_branch == NULL
                   ? true
                   : analyze_stmt(stmt->else_branch, loop_depth);
        }
        case STMT_WHILE: {
            ValueType condition_type = VALUE_TYPE_INT;
            if (!analyze_value_expr(stmt->expr, &condition_type)) return false;
            if (condition_type == VALUE_TYPE_STRING) {
                semantic_error(stmt->expr->line,
                               "while condition must be int or bool, not string");
                return false;
            }
            return analyze_stmt(stmt->body, loop_depth + 1);
        }
        case STMT_FOR: {
            if (!push_scope(stmt->line)) return false;
            bool ok = stmt->init == NULL || analyze_stmt(stmt->init, loop_depth);
            if (stmt->expr != NULL) {
                ValueType condition_type = VALUE_TYPE_INT;
                if (ok && !analyze_value_expr(stmt->expr, &condition_type)) ok = false;
                if (ok && condition_type == VALUE_TYPE_STRING) {
                    semantic_error(stmt->expr->line,
                                   "for condition must be int or bool, not string");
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
        case STMT_FUNCTION: {
            if (ast_builtin_kind(stmt->name) != BUILTIN_NONE) {
                char message[192];
                snprintf(message, sizeof message,
                         "function '%s' is reserved as a built-in function name",
                         stmt->name);
                semantic_error(stmt->name_line, message);
                return false;
            }
            const int existing_index = find_semantic_function(stmt->name);
            if (existing_index >= 0
                && semantic_functions[existing_index].definition != NULL) {
                char message[128];
                snprintf(message, sizeof message,
                         "function '%s' is already declared", stmt->name);
                semantic_error(stmt->name_line, message);
                return false;
            }
            if (existing_index >= 0) {
                SemanticFunction *entry = &semantic_functions[existing_index];
                char detail[256];
                if (!function_signatures_match(entry->decl, stmt,
                                               detail, sizeof detail)) {
                    char message[512];
                    snprintf(message, sizeof message,
                             "function '%s' definition does not match prototype: %s",
                             stmt->name, detail);
                    semantic_error(stmt->line, message);
                    return false;
                }
                entry->definition = stmt;
                entry->definition_index = stmt->function_index;
            } else {
                const int function_index =
                    add_semantic_function(stmt->name, stmt, stmt->name_line);
                if (function_index < 0) return false;
                semantic_functions[function_index].definition = stmt;
                semantic_functions[function_index].definition_index =
                    stmt->function_index;
            }
            const int first_slot = (int)symbol_count;
            stmt->first_slot = first_slot;
            if (!push_scope(stmt->name_line)) return false;
            Stmt *previous_function = current_function;
            current_function = stmt;
            bool ok = true;
            for (size_t p = 0; ok && p < stmt->param_count; ++p) {
                Param *param = &stmt->params[p];
                if (declared_here(param->name)) {
                    char message[128];
                    snprintf(message, sizeof message,
                             "variable '%s' is already declared", param->name);
                    semantic_error(param->line, message);
                    ok = false;
                    break;
                }
                const int slot = add_symbol(param->name, param->line,
                                            param->type,
                                            param->is_array, param->type);
                if (slot < 0) {
                    ok = false;
                    break;
                }
                param->slot = slot;
            }
            if (ok) {
                if (stmt->body == NULL || stmt->body->kind != STMT_BLOCK) {
                    ok = false;
                } else {
                    ok = analyze_stmt_list(stmt->body->first, 0);
                }
            }
            stmt->slot_count = (int)(symbol_count - (size_t)first_slot);
            current_function = previous_function;
            pop_scope();
            return ok;
        }
        case STMT_RETURN: {
            if (current_function == NULL) {
                semantic_error(stmt->line, "return outside function");
                return false;
            }
            if (stmt->expr == NULL) {
                if (current_function->return_type != VALUE_TYPE_VOID) {
                    char message[192];
                    snprintf(message, sizeof message,
                             "non-void function '%s' must return a value",
                             current_function->name);
                    semantic_error(stmt->line, message);
                    return false;
                }
                return true;
            }
            if (current_function->return_type == VALUE_TYPE_VOID) {
                char message[192];
                snprintf(message, sizeof message,
                         "void function '%s' cannot return a value",
                         current_function->name);
                semantic_error(stmt->line, message);
                return false;
            }
            ValueType value_type = VALUE_TYPE_INT;
            if (!analyze_value_expr(stmt->expr, &value_type)) return false;
            const ValueType expected = current_function->return_type;
            if (!scalar_types_convert(value_type, expected)) {
                char message[192];
                snprintf(message, sizeof message,
                         "function '%s' must return %s, got %s",
                         current_function->name,
                         value_type_name(expected),
                         value_type_name(value_type));
                semantic_error(stmt->line, message);
                return false;
            }
            return true;
        }
        case STMT_PROTOTYPE: {
            if (ast_builtin_kind(stmt->name) != BUILTIN_NONE) {
                char message[192];
                snprintf(message, sizeof message,
                         "function '%s' is reserved as a built-in function name",
                         stmt->name);
                semantic_error(stmt->name_line, message);
                return false;
            }
            if (!validate_parameter_names(stmt)) return false;
            const int existing_index = find_semantic_function(stmt->name);
            if (existing_index < 0) {
                const int function_index =
                    add_semantic_function(stmt->name, stmt, stmt->name_line);
                if (function_index < 0) return false;
                return true;
            }
            SemanticFunction *entry = &semantic_functions[existing_index];
            char detail[256];
            if (!function_signatures_match(entry->decl, stmt,
                                           detail, sizeof detail)) {
                char message[512];
                snprintf(message, sizeof message,
                         "prototype for function '%s' does not match earlier declaration: %s",
                         stmt->name, detail);
                semantic_error(stmt->line, message);
                return false;
            }
            return true;
        }
        case STMT_CALL:
            return analyze_expr(stmt->expr, NULL);
    }
    return false;
}

static bool analyze_modules(void)
{
    symbol_count = 0;
    scope_depth = 0;
    next_scope_id = 1;
    semantic_function_count = 0;
    semantic_program = NULL;
    semantic_module = NULL;
    current_function = NULL;
    assign_function_indices();
    if (scope_capacity == 0) {
        symbol_scope_stack = malloc(16 * sizeof *symbol_scope_stack);
        if (symbol_scope_stack == NULL) {
            semantic_error(1, "unable to allocate scope stack");
            return false;
        }
        scope_capacity = 16;
    }
    memset(symbol_types, 0, sizeof symbol_types);
    memset(symbol_is_array, 0, sizeof symbol_is_array);
    memset(symbol_array_types, 0, sizeof symbol_array_types);
    const char *entry_source_path = source_path;
    for (size_t m = 0; m < compile_order_module_count; ++m) {
        Module *module = compile_order_modules[m];
        if (module == NULL) continue;
        semantic_module = module;
        semantic_program = module->program;
        semantic_function_count = 0;
        current_function = NULL;
        source_path = module->source_path;
        if (next_scope_id == SIZE_MAX) {
            semantic_error(1, "scope nesting limit exceeded");
            source_path = entry_source_path;
            return false;
        }
        symbol_scope_stack[0] = next_scope_id++;
        scope_depth = 0;
        bool ok = analyze_stmt_list(module->program, 0);
        if (ok) {
            for (size_t i = 0; i < semantic_function_count; ++i) {
                SemanticFunction *entry = &semantic_functions[i];
                if (entry->definition != NULL) continue;
                char message[192];
                snprintf(message, sizeof message,
                         "function '%s' is declared but not defined",
                         entry->name);
                semantic_error(entry->first_prototype_line, message);
                ok = false;
                break;
            }
        }
        if (!ok) {
            source_path = entry_source_path;
            return false;
        }
    }
    source_path = entry_source_path;
    semantic_module = NULL;
    semantic_program = NULL;
    return true;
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

static const IRProgram *runtime_program = NULL;

static const char *runtime_source_path(int source_index)
{
    const IRSource *source = ir_source_at(runtime_program, source_index);
    if (source != NULL && source->path != NULL) return source->path;
    return source_path;
}

static void runtime_error_at(int source_index, int line, const char *message)
{
    fprintf(stderr, "%s:%d: runtime error: %s\n",
            runtime_source_path(source_index), line, message);
}

static void runtime_error(const Instruction *instruction, const char *message)
{
    runtime_error_at(instruction->source_index, instruction->line, message);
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
        case OP_LOAD_LOCAL: return "LOAD";
        case OP_STORE_LOCAL: return "STORE";
        case OP_CALL: return "CALL";
        case OP_RETURN: return "RETURN";
        case OP_RETURN_VALUE: return "RETURN_VALUE";
        case OP_RETURN_MISSING: return "RETURN_MISSING";
        case OP_NORMALIZE_BOOL: return "NORMALIZE_BOOL";
        case OP_ARRAY_NEW: return "ARRAY_NEW";
        case OP_ARRAY_GET: return "ARRAY_GET";
        case OP_ARRAY_SET: return "ARRAY_SET";
        case OP_ARRAY_LEN: return "ARRAY_LEN";
        case OP_BUILTIN_INPUT: return "BUILTIN_INPUT";
        case OP_BUILTIN_EOF: return "BUILTIN_EOF";
        case OP_BUILTIN_TO_INT: return "BUILTIN_TO_INT";
        case OP_BUILTIN_TO_STRING: return "BUILTIN_TO_STRING";
        case OP_BUILTIN_LENGTH: return "BUILTIN_LENGTH";
        default: return "UNKNOWN";
    }
}

static void print_vm_function_name(const IRProgram *ir,
                                   const VMFunction *function)
{
    const IRSource *source = ir_source_at(ir, function->source_index);
    if (source == NULL || source->is_entry) {
        printf("%s", function->name);
    } else {
        printf("%s.%s", source->identity, function->name);
    }
}

static void disassemble(const IRProgram *ir, const VMFunction *functions,
                        size_t function_count)
{
    size_t next_function = 0;
    for (size_t i = 0; i < code_count; ++i) {
        if (next_function < function_count
            && i == functions[next_function].entry_pc) {
            printf("function ");
            print_vm_function_name(ir, &functions[next_function]);
            putchar('\n');
            ++next_function;
        }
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
        } else if (instruction->op == OP_LOAD_LOCAL
                   || instruction->op == OP_STORE_LOCAL) {
            const int slot = instruction->slot;
            if (slot >= 0 && (size_t)slot < symbol_count) {
                printf("%s (slot %d)", symbols[slot].name, slot);
            } else if (slot >= 0) {
                printf("$tmp%d (slot %d)", slot, slot);
            } else {
                printf("<invalid>");
            }
        } else if (instruction->op == OP_JUMP
                   || instruction->op == OP_JUMP_IF_FALSE) {
            printf("%04" PRId64, instruction->operand);
        } else if (instruction->op == OP_CALL) {
            const size_t index = (size_t)instruction->operand;
            if (instruction->operand >= 0 && functions != NULL
                && index < function_count) {
                print_vm_function_name(ir, &functions[index]);
            } else {
                printf("<invalid>");
            }
        } else if (instruction->op == OP_ARRAY_NEW) {
            printf("%s[%" PRId64 "] %d",
                   value_type_name(instruction->element_type),
                   instruction->array_length,
                   instruction->array_initializer_count);
        } else if (instruction->op == OP_ARRAY_GET
                   || instruction->op == OP_ARRAY_SET
                   || instruction->op == OP_ARRAY_LEN) {
            const int slot = instruction->slot;
            if (slot >= 0 && (size_t)slot < symbol_count) {
                printf("%s (slot %d)", symbols[slot].name, slot);
            } else {
                printf("<invalid>");
            }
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

typedef struct VMFrame {
    Value *slots;
    size_t slot_count;
    size_t frame_slot_count;
    int function_index;
    size_t return_pc;
    bool discard_result;
} VMFrame;

static void variable_name_for_error(size_t slot, char *buffer, size_t size)
{
    if (slot < symbol_count) {
        snprintf(buffer, size, "%s", symbols[slot].name);
    } else {
        snprintf(buffer, size, "$tmp%zu", slot);
    }
}

static bool normalize_bool_value(Value *value)
{
    if (value->tag != VALUE_INT) return false;
    value->as.integer = value->as.integer != 0 ? 1 : 0;
    return true;
}

static bool prepare_array_element(const HeapArray *array, Value *value)
{
    switch (array->element_type) {
        case VALUE_TYPE_INT:
            return value->tag == VALUE_INT;
        case VALUE_TYPE_BOOL:
            if (value->tag != VALUE_INT) return false;
            value->as.integer = value->as.integer != 0 ? 1 : 0;
            return true;
        case VALUE_TYPE_STRING:
            return value->tag == VALUE_STRING;
        case VALUE_TYPE_VOID:
            return false;
    }
    return false;
}

static const char *array_name_for_error(const Instruction *instruction)
{
    if (instruction->slot >= 0 && (size_t)instruction->slot < symbol_count) {
        return symbols[instruction->slot].name;
    }
    return "<invalid>";
}

static Value *vm_array_slot_value(Value *variables, size_t global_slot_count,
                                  VMFrame *frames, size_t frame_depth,
                                  const Instruction *instruction)
{
    if (instruction->is_local) {
        if (frame_depth == 0) {
            runtime_error(instruction,
                          "compiler produced an invalid variable reference");
            return NULL;
        }
        VMFrame *frame = &frames[frame_depth - 1];
        if (instruction->operand < 0
            || (size_t)instruction->operand >= frame->frame_slot_count) {
            runtime_error(instruction,
                          "compiler produced an invalid variable reference");
            return NULL;
        }
        return &frame->slots[instruction->operand];
    }
    if (instruction->operand < 0
        || (size_t)instruction->operand >= global_slot_count) {
        runtime_error(instruction,
                      "compiler produced an invalid variable reference");
        return NULL;
    }
    return &variables[instruction->operand];
}

static HeapArray *vm_array_for_instruction(Value *variables,
                                           size_t global_slot_count,
                                           VMFrame *frames, size_t frame_depth,
                                           const Instruction *instruction)
{
    Value *slot = vm_array_slot_value(variables, global_slot_count, frames,
                                      frame_depth, instruction);
    if (slot == NULL) return NULL;
    if (slot->tag == VALUE_UNINIT) {
        char message[192];
        snprintf(message, sizeof message,
                 "variable '%s' is read before its declaration runs",
                 array_name_for_error(instruction));
        runtime_error(instruction, message);
        return NULL;
    }
    if (slot->tag != VALUE_ARRAY) {
        runtime_error(instruction,
                      "compiler produced an invalid array operation");
        return NULL;
    }
    return slot->as.array;
}

static void runtime_array_bounds_error(const Instruction *instruction,
                                       int64_t index, const char *name,
                                       size_t length)
{
    char message[256];
    snprintf(message, sizeof message,
             "index %" PRId64 " is out of bounds for array '%s' of length %zu",
             index, name, length);
    runtime_error(instruction, message);
}

static void destroy_frame(VMFrame *frame)
{
    if (frame->slots != NULL) {
        for (size_t i = 0; i < frame->frame_slot_count; ++i) {
            value_release(&frame->slots[i]);
        }
        free(frame->slots);
    }
    frame->slots = NULL;
    frame->slot_count = 0;
    frame->frame_slot_count = 0;
}

#define VM_STDIN_PEEK_NONE (-2)

static int vm_stdin_peek = VM_STDIN_PEEK_NONE;
static char vm_input_line[BUGZERO_STRING_RUNTIME_MAX + 1];

static int vm_stdin_get(void)
{
    if (vm_stdin_peek != VM_STDIN_PEEK_NONE) {
        const int c = vm_stdin_peek;
        vm_stdin_peek = VM_STDIN_PEEK_NONE;
        return c;
    }
    return fgetc(stdin);
}

static bool vm_stdin_has_data(void)
{
    if (vm_stdin_peek == VM_STDIN_PEEK_NONE) {
        vm_stdin_peek = fgetc(stdin);
    }
    return vm_stdin_peek != EOF;
}

typedef enum InputLineStatus {
    INPUT_LINE_OK,
    INPUT_LINE_END,
    INPUT_LINE_TOO_LONG,
    INPUT_LINE_NUL
} InputLineStatus;

static InputLineStatus read_input_line(size_t *out_length)
{
    size_t length = 0;
    for (;;) {
        const int c = vm_stdin_get();
        if (c == EOF) {
            if (length == 0) return INPUT_LINE_END;
            if (length > BUGZERO_STRING_RUNTIME_MAX) {
                return INPUT_LINE_TOO_LONG;
            }
            *out_length = length;
            return INPUT_LINE_OK;
        }
        if (c == 0) return INPUT_LINE_NUL;
        if (c == '\n') {
            if (length > 0 && vm_input_line[length - 1] == '\r') {
                --length;
            }
            if (length > BUGZERO_STRING_RUNTIME_MAX) {
                return INPUT_LINE_TOO_LONG;
            }
            *out_length = length;
            return INPUT_LINE_OK;
        }
        if (length == BUGZERO_STRING_RUNTIME_MAX) {
            if (c != '\r') return INPUT_LINE_TOO_LONG;
        } else if (length > BUGZERO_STRING_RUNTIME_MAX) {
            return INPUT_LINE_TOO_LONG;
        }
        vm_input_line[length++] = (char)c;
    }
}

static void runtime_to_int_error(const Instruction *instruction,
                                 const HeapString *text)
{
    fprintf(stderr, "%s:%d: runtime error: cannot convert '",
            runtime_source_path(instruction->source_index),
            instruction->line);
    if (text->length > 0) {
        (void)fwrite(text->data, 1, text->length, stderr);
    }
    fputs("' to int\n", stderr);
}

static int execute(const IRProgram *program, size_t global_slot_count,
                   const VMFunction *functions, size_t function_count)
{
    runtime_program = program;
    Value *stack = vm_stack;
    const size_t variable_capacity = global_slot_count > 0 ? global_slot_count : 1;
    Value *variables = malloc(variable_capacity * sizeof *variables);
    if (variables == NULL) {
        fprintf(stderr, "out of memory\n");
        return EXIT_FAILURE;
    }
    for (size_t i = 0; i < global_slot_count; ++i) variables[i] = value_uninit();
    vm_stdin_peek = VM_STDIN_PEEK_NONE;
    size_t stack_size = 0;
    size_t pc = 0;
    int status = EXIT_FAILURE;
    VMFrame frames[BUGZERO_FRAME_MAX];
    size_t frame_depth = 0;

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
                if (instruction->operand < 0 || slot >= global_slot_count
                    || variables[slot].tag == VALUE_UNINIT) {
                    char name[BUGZERO_IDENTIFIER_MAX + 16];
                    if (instruction->operand < 0 || slot >= global_slot_count) {
                        snprintf(name, sizeof name, "<invalid>");
                    } else {
                        variable_name_for_error(slot, name, sizeof name);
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
                if (instruction->operand < 0 || slot >= global_slot_count) {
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
            case OP_LOAD_LOCAL: {
                if (frame_depth == 0) {
                    runtime_error(instruction, "compiler produced an invalid variable reference");
                    goto cleanup;
                }
                VMFrame *frame = &frames[frame_depth - 1];
                const int local = (int)instruction->operand;
                if (local < 0 || (size_t)local >= frame->frame_slot_count) {
                    runtime_error(instruction, "compiler produced an invalid variable reference");
                    goto cleanup;
                }
                const Value *value = &frame->slots[local];
                if (value->tag == VALUE_UNINIT) {
                    char name[BUGZERO_IDENTIFIER_MAX + 16];
                    if (instruction->slot >= 0) {
                        variable_name_for_error((size_t)instruction->slot,
                                                name, sizeof name);
                    } else {
                        snprintf(name, sizeof name, "<invalid>");
                    }
                    char message[192];
                    snprintf(message, sizeof message,
                             "variable '%s' is read before its declaration runs",
                             name);
                    runtime_error(instruction, message);
                    goto cleanup;
                }
                if (!vm_push(stack, &stack_size, value_copy(value), instruction)) goto cleanup;
                ++pc;
                break;
            }
            case OP_STORE_LOCAL: {
                if (frame_depth == 0) {
                    runtime_error(instruction, "compiler produced an invalid variable reference");
                    goto cleanup;
                }
                VMFrame *frame = &frames[frame_depth - 1];
                const int local = (int)instruction->operand;
                if (local < 0 || (size_t)local >= frame->frame_slot_count) {
                    runtime_error(instruction, "compiler produced an invalid variable reference");
                    goto cleanup;
                }
                if (!vm_pop(stack, &stack_size, &right, instruction)) goto cleanup;
                value_release(&frame->slots[local]);
                frame->slots[local] = right;
                right = value_uninit();
                ++pc;
                break;
            }
            case OP_NORMALIZE_BOOL:
                if (stack_size == 0) {
                    runtime_error(instruction, "compiler produced an invalid stack operation");
                    goto cleanup;
                }
                if (!normalize_bool_value(&stack[stack_size - 1])) {
                    runtime_error(instruction, "compiler produced an invalid boolean value");
                    goto cleanup;
                }
                ++pc;
                break;
            case OP_ARRAY_NEW: {
                if (instruction->array_initializer_count < 0
                    || instruction->array_length < 1
                    || instruction->array_length > BUGZERO_ARRAY_LENGTH_MAX
                    || (int64_t)instruction->array_initializer_count
                       > instruction->array_length
                    || (size_t)instruction->array_initializer_count
                       > stack_size) {
                    runtime_error(instruction,
                                  "compiler produced an invalid array creation");
                    goto cleanup;
                }
                HeapArray *array = heap_array_new(
                    instruction->element_type,
                    (size_t)instruction->array_length);
                if (array == NULL) {
                    runtime_error(instruction,
                                  "out of memory while allocating array");
                    goto cleanup;
                }
                bool init_ok = true;
                for (size_t i = (size_t)instruction->array_initializer_count;
                     i > 0; --i) {
                    Value initializer = value_uninit();
                    if (!vm_pop(stack, &stack_size, &initializer, instruction)) {
                        init_ok = false;
                        break;
                    }
                    if (!prepare_array_element(array, &initializer)) {
                        value_release(&initializer);
                        runtime_error(instruction,
                                      "compiler produced an invalid array initializer");
                        init_ok = false;
                        break;
                    }
                    value_release(&array->elements[i - 1]);
                    array->elements[i - 1] = initializer;
                }
                if (!init_ok) {
                    heap_array_release(array);
                    goto cleanup;
                }
                if (!vm_push(stack, &stack_size, value_array_take(array),
                             instruction)) {
                    goto cleanup;
                }
                ++pc;
                break;
            }
            case OP_ARRAY_GET: {
                HeapArray *array = vm_array_for_instruction(
                    variables, global_slot_count, frames, frame_depth,
                    instruction);
                if (array == NULL) goto cleanup;
                Value index_value = value_uninit();
                if (!vm_pop(stack, &stack_size, &index_value, instruction)) {
                    goto cleanup;
                }
                if (index_value.tag != VALUE_INT) {
                    value_release(&index_value);
                    runtime_error(instruction,
                                  "compiler produced an invalid array index");
                    goto cleanup;
                }
                const int64_t index = index_value.as.integer;
                value_release(&index_value);
                if (index < 0 || (uint64_t)index >= (uint64_t)array->length) {
                    runtime_array_bounds_error(instruction, index,
                                               array_name_for_error(instruction),
                                               array->length);
                    goto cleanup;
                }
                if (!vm_push(stack, &stack_size,
                             value_copy(&array->elements[(size_t)index]),
                             instruction)) {
                    goto cleanup;
                }
                ++pc;
                break;
            }
            case OP_ARRAY_SET: {
                HeapArray *array = vm_array_for_instruction(
                    variables, global_slot_count, frames, frame_depth,
                    instruction);
                if (array == NULL) goto cleanup;
                Value value = value_uninit();
                Value index_value = value_uninit();
                if (!vm_pop(stack, &stack_size, &value, instruction)) {
                    goto cleanup;
                }
                if (!vm_pop(stack, &stack_size, &index_value, instruction)) {
                    value_release(&value);
                    goto cleanup;
                }
                if (index_value.tag != VALUE_INT) {
                    value_release(&value);
                    value_release(&index_value);
                    runtime_error(instruction,
                                  "compiler produced an invalid array index");
                    goto cleanup;
                }
                const int64_t index = index_value.as.integer;
                value_release(&index_value);
                if (index < 0 || (uint64_t)index >= (uint64_t)array->length) {
                    value_release(&value);
                    runtime_array_bounds_error(instruction, index,
                                               array_name_for_error(instruction),
                                               array->length);
                    goto cleanup;
                }
                if (!prepare_array_element(array, &value)) {
                    value_release(&value);
                    runtime_error(instruction,
                                  "compiler produced an invalid array element assignment");
                    goto cleanup;
                }
                value_release(&array->elements[(size_t)index]);
                array->elements[(size_t)index] = value;
                value = value_uninit();
                ++pc;
                break;
            }
            case OP_ARRAY_LEN: {
                HeapArray *array = vm_array_for_instruction(
                    variables, global_slot_count, frames, frame_depth,
                    instruction);
                if (array == NULL) goto cleanup;
                if (!vm_push(stack, &stack_size,
                             value_int((int64_t)array->length),
                             instruction)) {
                    goto cleanup;
                }
                ++pc;
                break;
            }
            case OP_BUILTIN_INPUT: {
                size_t length = 0;
                const InputLineStatus status = read_input_line(&length);
                if (status == INPUT_LINE_END) {
                    runtime_error(instruction, "input called at end of input");
                    goto cleanup;
                }
                if (status == INPUT_LINE_TOO_LONG) {
                    runtime_error(instruction, "input line exceeds 65536 bytes");
                    goto cleanup;
                }
                if (status == INPUT_LINE_NUL) {
                    runtime_error(instruction, "input line contains a NUL byte");
                    goto cleanup;
                }
                HeapString *text = heap_string_new(vm_input_line, length);
                if (text == NULL) {
                    runtime_error(instruction, "out of memory while reading input");
                    goto cleanup;
                }
                if (!vm_push(stack, &stack_size, value_string_take(text),
                             instruction)) {
                    goto cleanup;
                }
                ++pc;
                break;
            }
            case OP_BUILTIN_EOF:
                if (!vm_push(stack, &stack_size,
                             value_int(vm_stdin_has_data() ? 0 : 1),
                             instruction)) {
                    goto cleanup;
                }
                ++pc;
                break;
            case OP_BUILTIN_TO_INT: {
                if (!vm_pop(stack, &stack_size, &right, instruction)) {
                    goto cleanup;
                }
                HeapString *text = value_string_ptr(&right);
                if (text == NULL) {
                    value_release(&right);
                    runtime_error(instruction,
                                  "compiler produced an invalid string operation");
                    goto cleanup;
                }
                const char *bytes = text->data;
                const size_t length = text->length;
                size_t start = 0;
                bool negative = false;
                if (start < length && bytes[start] == '-') {
                    negative = true;
                    ++start;
                }
                bool valid_format = start < length;
                for (size_t i = start; valid_format && i < length; ++i) {
                    if (bytes[i] < '0' || bytes[i] > '9') valid_format = false;
                }
                if (!valid_format) {
                    runtime_to_int_error(instruction, text);
                    value_release(&right);
                    goto cleanup;
                }
                const uint64_t limit = negative
                    ? (uint64_t)INT64_MAX + UINT64_C(1)
                    : (uint64_t)INT64_MAX;
                uint64_t magnitude = 0;
                bool out_of_range = false;
                for (size_t i = start; i < length; ++i) {
                    const uint64_t digit = (uint64_t)(bytes[i] - '0');
                    if (magnitude > (limit - digit) / UINT64_C(10)) {
                        out_of_range = true;
                        break;
                    }
                    magnitude = magnitude * UINT64_C(10) + digit;
                }
                if (out_of_range) {
                    value_release(&right);
                    runtime_error(instruction, "integer out of range in to_int");
                    goto cleanup;
                }
                int64_t result = 0;
                if (negative) {
                    if (magnitude == (uint64_t)INT64_MAX + UINT64_C(1)) {
                        result = INT64_MIN;
                    } else {
                        result = -(int64_t)magnitude;
                    }
                } else {
                    result = (int64_t)magnitude;
                }
                value_release(&right);
                if (!vm_push(stack, &stack_size, value_int(result), instruction)) {
                    goto cleanup;
                }
                ++pc;
                break;
            }
            case OP_BUILTIN_TO_STRING: {
                if (!vm_pop(stack, &stack_size, &right, instruction)) {
                    goto cleanup;
                }
                if (right.tag != VALUE_INT) {
                    value_release(&right);
                    runtime_error(instruction,
                                  "compiler produced an invalid string conversion");
                    goto cleanup;
                }
                char buffer[32];
                const int written = snprintf(buffer, sizeof buffer, "%" PRId64,
                                             right.as.integer);
                value_release(&right);
                if (written < 0 || (size_t)written >= sizeof buffer) {
                    runtime_error(instruction,
                                  "compiler produced an invalid string conversion");
                    goto cleanup;
                }
                HeapString *text = heap_string_new(buffer, (size_t)written);
                if (text == NULL) {
                    runtime_error(instruction,
                                  "out of memory while converting int to string");
                    goto cleanup;
                }
                if (!vm_push(stack, &stack_size, value_string_take(text),
                             instruction)) {
                    goto cleanup;
                }
                ++pc;
                break;
            }
            case OP_BUILTIN_LENGTH: {
                if (!vm_pop(stack, &stack_size, &right, instruction)) {
                    goto cleanup;
                }
                HeapString *text = value_string_ptr(&right);
                if (text == NULL) {
                    value_release(&right);
                    runtime_error(instruction,
                                  "compiler produced an invalid string operation");
                    goto cleanup;
                }
                const int64_t length = (int64_t)text->length;
                value_release(&right);
                if (!vm_push(stack, &stack_size, value_int(length), instruction)) {
                    goto cleanup;
                }
                ++pc;
                break;
            }
            case OP_CALL: {
                if (instruction->function_index < 0
                    || (size_t)instruction->function_index >= function_count
                    || functions == NULL) {
                    runtime_error(instruction, "compiler produced an invalid function reference");
                    goto cleanup;
                }
                if (frame_depth >= BUGZERO_FRAME_MAX) {
                    runtime_error(instruction, "call depth limit (256 frames) exceeded");
                    goto cleanup;
                }
                const VMFunction *function = &functions[instruction->function_index];
                if ((function->param_count > 0 && function->params == NULL)
                    || function->entry_pc >= code_count
                    || function->frame_slot_count < function->slot_count
                    || function->frame_slot_count < 0
                    || function->slot_count < 0) {
                    runtime_error(instruction, "compiler produced an invalid function reference");
                    goto cleanup;
                }
                if (stack_size < function->param_count) {
                    runtime_error(instruction, "compiler produced an invalid stack operation");
                    goto cleanup;
                }
                VMFrame frame;
                memset(&frame, 0, sizeof frame);
                frame.function_index = instruction->function_index;
                frame.slot_count = (size_t)function->slot_count;
                frame.frame_slot_count = (size_t)function->frame_slot_count;
                if (frame.frame_slot_count > 0) {
                    frame.slots = malloc(frame.frame_slot_count * sizeof *frame.slots);
                    if (frame.slots == NULL) {
                        runtime_error(instruction, "out of memory");
                        goto cleanup;
                    }
                    for (size_t i = 0; i < frame.frame_slot_count; ++i) {
                        frame.slots[i] = value_uninit();
                    }
                }
                bool args_ok = true;
                for (size_t p = function->param_count; p > 0; --p) {
                    Value argument = value_uninit();
                    if (!vm_pop(stack, &stack_size, &argument, instruction)) {
                        args_ok = false;
                        break;
                    }
                    const VMParam *param = &function->params[p - 1];
                    if (param->local_slot < 0
                        || (size_t)param->local_slot >= frame.frame_slot_count) {
                        value_release(&argument);
                        runtime_error(instruction, "compiler produced an invalid parameter reference");
                        args_ok = false;
                        break;
                    }
                    if (param->is_array) {
                        HeapArray *array = value_array_ptr(&argument);
                        if (array == NULL
                            || array->element_type != param->type) {
                            value_release(&argument);
                            runtime_error(instruction,
                                          "compiler produced an invalid array argument");
                            args_ok = false;
                            break;
                        }
                    } else {
                        if (argument.tag == VALUE_ARRAY) {
                            value_release(&argument);
                            runtime_error(instruction,
                                          "compiler produced an invalid argument");
                            args_ok = false;
                            break;
                        }
                        if (param->type == VALUE_TYPE_BOOL
                            && !normalize_bool_value(&argument)) {
                            value_release(&argument);
                            runtime_error(instruction, "compiler produced an invalid boolean argument");
                            args_ok = false;
                            break;
                        }
                    }
                    value_release(&frame.slots[param->local_slot]);
                    frame.slots[param->local_slot] = argument;
                }
                if (!args_ok) {
                    destroy_frame(&frame);
                    goto cleanup;
                }
                frame.return_pc = pc + 1;
                frame.discard_result = instruction->discard_result;
                frames[frame_depth++] = frame;
                pc = function->entry_pc;
                break;
            }
            case OP_RETURN: {
                if (frame_depth == 0) {
                    runtime_error(instruction, "compiler produced an invalid return");
                    goto cleanup;
                }
                VMFrame *frame = &frames[frame_depth - 1];
                const size_t return_pc = frame->return_pc;
                --frame_depth;
                destroy_frame(frame);
                pc = return_pc;
                break;
            }
            case OP_RETURN_VALUE: {
                if (frame_depth == 0) {
                    runtime_error(instruction, "compiler produced an invalid return");
                    goto cleanup;
                }
                VMFrame *frame = &frames[frame_depth - 1];
                if (function_count == 0
                    || functions[frame->function_index].return_type == VALUE_TYPE_VOID) {
                    runtime_error(instruction, "compiler produced an invalid return");
                    goto cleanup;
                }
                if (frame->discard_result) {
                    Value discarded = value_uninit();
                    if (!vm_pop(stack, &stack_size, &discarded, instruction)) {
                        goto cleanup;
                    }
                    value_release(&discarded);
                } else if (stack_size == 0) {
                    runtime_error(instruction, "compiler produced an invalid stack operation");
                    goto cleanup;
                }
                const size_t return_pc = frame->return_pc;
                --frame_depth;
                destroy_frame(frame);
                pc = return_pc;
                break;
            }
            case OP_RETURN_MISSING: {
                if (frame_depth == 0) {
                    runtime_error(instruction, "compiler produced an invalid return");
                    goto cleanup;
                }
                const VMFrame *frame = &frames[frame_depth - 1];
                const VMFunction *function = &functions[frame->function_index];
                const IRSource *source =
                    ir_source_at(runtime_program, function->source_index);
                fprintf(stderr, "%s:%d: runtime error: non-void function '",
                        runtime_source_path(function->source_index),
                        function->end_line);
                if (source != NULL && !source->is_entry
                    && source->identity != NULL) {
                    fprintf(stderr, "%s.", source->identity);
                }
                fprintf(stderr,
                        "%s' reached the end without returning a value\n",
                        function->name);
                goto cleanup;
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
    for (size_t i = 0; i < frame_depth; ++i) destroy_frame(&frames[i]);
    release_vm_values(stack, stack_size, variables, global_slot_count);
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
static VMFunction *compiled_functions = NULL;
static size_t compiled_function_count = 0;

static bool compile_source(CliMode mode, const char *input_path)
{
    /* Stages 1 & 2: Lexical and Syntax Analysis -> AST */
    if (!load_program(input_path, yyin)) goto fail;
    compiled_program = entry_module != NULL ? entry_module->program : NULL;
    if (compile_failed) goto fail;

    /* Stage 3: Semantic Analysis -> Validated AST + Symbol Slots */
    if (!analyze_modules()) goto fail;
    if (mode == CLI_DUMP_AST) return true;

    /* Stage 4: Intermediate Code Generation -> Unoptimised TAC IR */
    ICGModule *modules = NULL;
    if (compile_order_module_count > 0) {
        modules = module_alloc(compile_order_module_count * sizeof *modules);
        for (size_t m = 0; m < compile_order_module_count; ++m) {
            Module *module = compile_order_modules[m];
            modules[m].program = module != NULL ? module->program : NULL;
            modules[m].source_path = module != NULL
                                   ? module->source_path : source_path;
            modules[m].identity = module != NULL
                                ? module->identity : source_path;
            modules[m].is_entry = module == entry_module;
        }
    }
    const bool icg_ok = icg_generate_modules(modules,
                                             compile_order_module_count,
                                             symbol_count, &compiled_ir);
    free(modules);
    if (!icg_ok) goto fail;
    has_compiled_ir = true;
    if (mode == CLI_DUMP_IR) return true;

    /* Stage 5: Code Optimisation -> Optimised TAC IR */
    if (mode != CLI_DUMP_UNOPTIMIZED_BYTECODE) {
        if (!ir_optimize(&compiled_ir)) goto fail;
        if (mode == CLI_DUMP_OPTIMIZED_IR) return true;
    }

    /* Stage 6: Target Code Generation -> VM Bytecode */
    vm_constant_pool_init(&vm_constants);
    const int entry_end_line = entry_module != NULL
                             ? entry_module->end_line : yylineno;
    if (!codegen_generate(&compiled_ir, code, BUGZERO_CODE_MAX,
                          &code_count, &vm_constants,
                          &compiled_functions, &compiled_function_count,
                          entry_end_line, source_path)) {
        goto fail;
    }
    return true;

fail:
    if (compiled_functions != NULL) {
        vm_functions_free(compiled_functions, compiled_function_count);
        compiled_functions = NULL;
        compiled_function_count = 0;
    }
    if (has_compiled_ir) {
        ir_free(&compiled_ir);
        has_compiled_ir = false;
    }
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
    } else if (!compile_source(mode, input_path)) {
        status = EXIT_FAILURE;
    } else if (mode == CLI_DUMP_AST) {
        ast_dump_program(compiled_program);
        status = EXIT_SUCCESS;
    } else if (mode == CLI_DUMP_IR || mode == CLI_DUMP_OPTIMIZED_IR) {
        ir_dump(&compiled_ir);
        status = EXIT_SUCCESS;
    } else if (mode == CLI_DUMP_BYTECODE || mode == CLI_DUMP_UNOPTIMIZED_BYTECODE) {
        disassemble(&compiled_ir, compiled_functions, compiled_function_count);
        status = EXIT_SUCCESS;
    } else {
        status = execute(&compiled_ir, compiled_ir.global_slot_count,
                         compiled_functions, compiled_function_count);
    }

    if (yyin != NULL) fclose(yyin);
    vm_constant_pool_free(&vm_constants);
    if (compiled_functions != NULL) {
        vm_functions_free(compiled_functions, compiled_function_count);
        compiled_functions = NULL;
        compiled_function_count = 0;
    }
    if (has_compiled_ir) {
        ir_free(&compiled_ir);
        has_compiled_ir = false;
    }
    free_modules();
    compiled_program = NULL;
    return status;
}
