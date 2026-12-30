#include "ast.h"
#include "value.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void *allocate_node(size_t size)
{
    void *memory = calloc(1, size);
    if (memory == NULL) {
        fprintf(stderr, "out of memory\n");
        exit(EXIT_FAILURE);
    }
    return memory;
}

static Expr *new_expr(ExprKind kind, int line)
{
    Expr *expr = allocate_node(sizeof *expr);
    expr->kind = kind;
    expr->line = line;
    expr->slot = -1;
    expr->function_index = -1;
    return expr;
}

static Stmt *new_stmt(StmtKind kind, int line)
{
    Stmt *stmt = allocate_node(sizeof *stmt);
    stmt->kind = kind;
    stmt->line = line;
    stmt->name_line = line;
    stmt->slot = -1;
    stmt->function_index = -1;
    stmt->first_slot = -1;
    stmt->end_line = line;
    return stmt;
}

static void copy_name(char destination[BUGZERO_IDENTIFIER_MAX + 1],
                      const char *source)
{
    strcpy(destination, source);
}

Expr *ast_integer(int64_t value, int line)
{
    Expr *expr = new_expr(EXPR_INTEGER, line);
    expr->value = value;
    return expr;
}

Expr *ast_boolean(bool value, int line)
{
    Expr *expr = new_expr(EXPR_BOOLEAN, line);
    expr->type = VALUE_TYPE_BOOL;
    expr->value = value ? 1 : 0;
    return expr;
}

Expr *ast_string(const char *bytes, size_t length, int line)
{
    if (bytes == NULL && length != 0) {
        fprintf(stderr, "out of memory\n");
        exit(EXIT_FAILURE);
    }
    if (length == SIZE_MAX) {
        fprintf(stderr, "out of memory\n");
        exit(EXIT_FAILURE);
    }
    char *copy = malloc(length + 1);
    if (copy == NULL) {
        fprintf(stderr, "out of memory\n");
        exit(EXIT_FAILURE);
    }
    if (length > 0) memcpy(copy, bytes, length);
    copy[length] = '\0';
    Expr *expr = new_expr(EXPR_STRING, line);
    expr->type = VALUE_TYPE_STRING;
    expr->string = copy;
    expr->string_length = length;
    return expr;
}

Expr *ast_identifier(const char *name, int line)
{
    Expr *expr = new_expr(EXPR_IDENTIFIER, line);
    copy_name(expr->name, name);
    return expr;
}

Expr *ast_unary(UnaryOp op, Expr *operand, int line)
{
    Expr *expr = new_expr(EXPR_UNARY, line);
    expr->unary_op = op;
    expr->left = operand;
    return expr;
}

Expr *ast_binary(BinaryOp op, Expr *left, Expr *right, int line)
{
    Expr *expr = new_expr(EXPR_BINARY, line);
    expr->binary_op = op;
    expr->left = left;
    expr->right = right;
    return expr;
}

BuiltinKind ast_builtin_kind(const char *name)
{
    if (name == NULL) return BUILTIN_NONE;
    if (strcmp(name, "input") == 0) return BUILTIN_INPUT;
    if (strcmp(name, "eof") == 0) return BUILTIN_EOF;
    if (strcmp(name, "to_int") == 0) return BUILTIN_TO_INT;
    if (strcmp(name, "to_string") == 0) return BUILTIN_TO_STRING;
    if (strcmp(name, "length") == 0) return BUILTIN_LENGTH;
    return BUILTIN_NONE;
}

const char *ast_builtin_name(BuiltinKind builtin)
{
    switch (builtin) {
        case BUILTIN_INPUT: return "input";
        case BUILTIN_EOF: return "eof";
        case BUILTIN_TO_INT: return "to_int";
        case BUILTIN_TO_STRING: return "to_string";
        case BUILTIN_LENGTH: return "length";
        case BUILTIN_NONE: return "";
    }
    return "";
}

Expr *ast_call(const char *name, Expr **arguments, size_t argument_count, int line)
{
    Expr *expr = new_expr(EXPR_CALL, line);
    copy_name(expr->name, name);
    expr->arguments = arguments;
    expr->argument_count = argument_count;
    expr->builtin = ast_builtin_kind(name);
    return expr;
}

Expr *ast_qualified_call(const char *qualifier, const char *name,
                         Expr **arguments, size_t argument_count, int line)
{
    Expr *expr = new_expr(EXPR_CALL, line);
    copy_name(expr->qualifier, qualifier);
    copy_name(expr->name, name);
    expr->is_qualified = true;
    expr->arguments = arguments;
    expr->argument_count = argument_count;
    expr->builtin = BUILTIN_NONE;
    return expr;
}

Expr *ast_index(const char *name, Expr *index, int line)
{
    Expr *expr = new_expr(EXPR_INDEX, line);
    copy_name(expr->name, name);
    expr->index = index;
    return expr;
}

Stmt *ast_import(const char *path, size_t path_length, const char *alias,
                 int line)
{
    if (path == NULL && path_length != 0) {
        fprintf(stderr, "out of memory\n");
        exit(EXIT_FAILURE);
    }
    if (path_length == SIZE_MAX) {
        fprintf(stderr, "out of memory\n");
        exit(EXIT_FAILURE);
    }
    char *copy = malloc(path_length + 1);
    if (copy == NULL) {
        fprintf(stderr, "out of memory\n");
        exit(EXIT_FAILURE);
    }
    if (path_length > 0) memcpy(copy, path, path_length);
    copy[path_length] = '\0';
    Stmt *stmt = new_stmt(STMT_IMPORT, line);
    copy_name(stmt->name, alias);
    stmt->import_path = copy;
    stmt->import_path_length = path_length;
    return stmt;
}

Stmt *ast_let(const char *name, int name_line, bool has_type,
              ValueType annotation_type, Expr *initializer, int line)
{
    Stmt *stmt = new_stmt(STMT_LET, line);
    stmt->name_line = name_line;
    copy_name(stmt->name, name);
    stmt->has_type_annotation = has_type;
    stmt->annotation_type = annotation_type;
    stmt->expr = initializer;
    return stmt;
}

Stmt *ast_array_let(const char *name, int name_line, bool has_type,
                    ValueType annotation_type, bool has_length,
                    int64_t declared_length, Expr **initializers,
                    size_t initializer_count, int line)
{
    Stmt *stmt = new_stmt(STMT_LET, line);
    stmt->name_line = name_line;
    copy_name(stmt->name, name);
    stmt->is_array_decl = true;
    stmt->has_type_annotation = has_type;
    stmt->annotation_type = annotation_type;
    stmt->has_declared_length = has_length;
    stmt->declared_length = declared_length;
    stmt->array_initializers = initializers;
    stmt->array_initializer_count = initializer_count;
    return stmt;
}

Stmt *ast_assign(const char *name, Expr *value, int line)
{
    Stmt *stmt = new_stmt(STMT_ASSIGN, line);
    copy_name(stmt->name, name);
    stmt->expr = value;
    return stmt;
}

Stmt *ast_index_assign(const char *name, Expr *index, Expr *value, int line)
{
    Stmt *stmt = new_stmt(STMT_INDEX_ASSIGN, line);
    copy_name(stmt->name, name);
    stmt->index = index;
    stmt->expr = value;
    return stmt;
}

Stmt *ast_print(Expr *value, int line)
{
    Stmt *stmt = new_stmt(STMT_PRINT, line);
    stmt->expr = value;
    return stmt;
}

Stmt *ast_if(Expr *condition, Stmt *then_branch, Stmt *else_branch, int line)
{
    Stmt *stmt = new_stmt(STMT_IF, line);
    stmt->expr = condition;
    stmt->then_branch = then_branch;
    stmt->else_branch = else_branch;
    return stmt;
}

Stmt *ast_while(Expr *condition, Stmt *body, int line)
{
    Stmt *stmt = new_stmt(STMT_WHILE, line);
    stmt->expr = condition;
    stmt->body = body;
    return stmt;
}

Stmt *ast_for(Stmt *init, Expr *condition, Stmt *update, Stmt *body, int line)
{
    Stmt *stmt = new_stmt(STMT_FOR, line);
    stmt->init = init;
    stmt->expr = condition;
    stmt->update = update;
    stmt->body = body;
    return stmt;
}

Stmt *ast_break(int line)
{
    return new_stmt(STMT_BREAK, line);
}

Stmt *ast_continue(int line)
{
    return new_stmt(STMT_CONTINUE, line);
}

Stmt *ast_block(Stmt *first, int line)
{
    Stmt *stmt = new_stmt(STMT_BLOCK, line);
    stmt->first = first;
    return stmt;
}

Stmt *ast_function(const char *name, int name_line, Param *params,
                   size_t param_count, ValueType return_type, Stmt *body,
                   int line)
{
    Stmt *stmt = new_stmt(STMT_FUNCTION, line);
    stmt->name_line = name_line;
    copy_name(stmt->name, name);
    stmt->params = params;
    stmt->param_count = param_count;
    stmt->return_type = return_type;
    stmt->body = body;
    stmt->end_line = body != NULL ? body->end_line : line;
    return stmt;
}

Stmt *ast_prototype(const char *name, int name_line, Param *params,
                    size_t param_count, ValueType return_type, int line)
{
    Stmt *stmt = new_stmt(STMT_PROTOTYPE, line);
    stmt->name_line = name_line;
    copy_name(stmt->name, name);
    stmt->params = params;
    stmt->param_count = param_count;
    stmt->return_type = return_type;
    return stmt;
}

Stmt *ast_return(Expr *value, int line)
{
    Stmt *stmt = new_stmt(STMT_RETURN, line);
    stmt->expr = value;
    return stmt;
}

Stmt *ast_call_stmt(Expr *call, int line)
{
    Stmt *stmt = new_stmt(STMT_CALL, line);
    stmt->expr = call;
    return stmt;
}

void ast_free_expr(Expr *expr)
{
    if (expr == NULL) return;
    ast_free_expr(expr->left);
    ast_free_expr(expr->right);
    ast_free_expr(expr->index);
    for (size_t i = 0; i < expr->argument_count; ++i) {
        ast_free_expr(expr->arguments[i]);
    }
    free(expr->arguments);
    free(expr->string);
    free(expr);
}

void ast_free_stmt(Stmt *stmt)
{
    while (stmt != NULL) {
        Stmt *next = stmt->next;
        ast_free_expr(stmt->expr);
        ast_free_expr(stmt->index);
        for (size_t i = 0; i < stmt->array_initializer_count; ++i) {
            ast_free_expr(stmt->array_initializers[i]);
        }
        free(stmt->array_initializers);
        free(stmt->import_path);
        ast_free_stmt(stmt->then_branch);
        ast_free_stmt(stmt->else_branch);
        ast_free_stmt(stmt->body);
        ast_free_stmt(stmt->init);
        ast_free_stmt(stmt->update);
        ast_free_stmt(stmt->first);
        free(stmt->params);
        free(stmt);
        stmt = next;
    }
}

static void dump_indent(int depth)
{
    for (int i = 0; i < depth; ++i) printf("  ");
}

static const char *unary_symbol(UnaryOp op)
{
    return op == UNARY_NEGATE ? "-" : "!";
}

static const char *binary_symbol(BinaryOp op)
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

static void dump_expr(const Expr *expr, int depth);

static void dump_stmt(const Stmt *stmt, int depth)
{
    dump_indent(depth);
    switch (stmt->kind) {
        case STMT_IMPORT:
            printf("Import ");
            value_print_quoted_string(stmt->import_path,
                                      stmt->import_path_length);
            printf(" as %s (line %d)\n", stmt->name, stmt->line);
            return;
        case STMT_LET:
            if (stmt->is_array_decl) {
                printf("ArrayDeclaration %s (line %d, slot %d, type %s[], length %lld)\n",
                       stmt->name, stmt->name_line, stmt->slot,
                       value_type_name(stmt->array_element_type),
                       (long long)stmt->resolved_array_length);
                for (size_t i = 0; i < stmt->array_initializer_count; ++i) {
                    dump_expr(stmt->array_initializers[i], depth + 1);
                }
            } else {
                printf("Declaration %s (line %d, slot %d)\n",
                       stmt->name, stmt->name_line, stmt->slot);
                dump_expr(stmt->expr, depth + 1);
            }
            return;
        case STMT_ASSIGN:
            printf("Assignment %s (line %d, slot %d)\n",
                   stmt->name, stmt->line, stmt->slot);
            dump_expr(stmt->expr, depth + 1);
            return;
        case STMT_INDEX_ASSIGN:
            printf("IndexedAssignment %s (line %d, slot %d)\n",
                   stmt->name, stmt->line, stmt->slot);
            dump_indent(depth + 1);
            printf("Index:\n");
            dump_expr(stmt->index, depth + 2);
            dump_indent(depth + 1);
            printf("Value:\n");
            dump_expr(stmt->expr, depth + 2);
            return;
        case STMT_PRINT:
            printf("Print (line %d)\n", stmt->line);
            dump_expr(stmt->expr, depth + 1);
            return;
        case STMT_IF:
            printf("If (line %d)\n", stmt->line);
            dump_indent(depth + 1);
            printf("Condition:\n");
            dump_expr(stmt->expr, depth + 2);
            dump_indent(depth + 1);
            printf("Then:\n");
            dump_stmt(stmt->then_branch, depth + 2);
            if (stmt->else_branch != NULL) {
                dump_indent(depth + 1);
                printf("Else:\n");
                dump_stmt(stmt->else_branch, depth + 2);
            }
            return;
        case STMT_WHILE:
            printf("While (line %d)\n", stmt->line);
            dump_indent(depth + 1);
            printf("Condition:\n");
            dump_expr(stmt->expr, depth + 2);
            dump_indent(depth + 1);
            printf("Body:\n");
            dump_stmt(stmt->body, depth + 2);
            return;
        case STMT_FOR:
            printf("For (line %d)\n", stmt->line);
            dump_indent(depth + 1);
            printf("Init:\n");
            if (stmt->init != NULL) dump_stmt(stmt->init, depth + 2);
            else {
                dump_indent(depth + 2);
                printf("none\n");
            }
            dump_indent(depth + 1);
            printf("Condition:\n");
            if (stmt->expr != NULL) dump_expr(stmt->expr, depth + 2);
            else {
                dump_indent(depth + 2);
                printf("none\n");
            }
            dump_indent(depth + 1);
            printf("Update:\n");
            if (stmt->update != NULL) dump_stmt(stmt->update, depth + 2);
            else {
                dump_indent(depth + 2);
                printf("none\n");
            }
            dump_indent(depth + 1);
            printf("Body:\n");
            dump_stmt(stmt->body, depth + 2);
            return;
        case STMT_BREAK:
            printf("Break (line %d)\n", stmt->line);
            return;
        case STMT_CONTINUE:
            printf("Continue (line %d)\n", stmt->line);
            return;
        case STMT_BLOCK:
            printf("Block (line %d)\n", stmt->line);
            for (const Stmt *child = stmt->first; child != NULL; child = child->next) {
                dump_stmt(child, depth + 1);
            }
            return;
        case STMT_FUNCTION:
            printf("Function %s (line %d, returns %s)\n",
                   stmt->name, stmt->name_line, value_type_name(stmt->return_type));
            for (size_t i = 0; i < stmt->param_count; ++i) {
                dump_indent(depth + 1);
                printf("Parameter %s: %s%s (line %d, slot %d)\n",
                       stmt->params[i].name,
                       value_type_name(stmt->params[i].type),
                       stmt->params[i].is_array ? "[]" : "",
                       stmt->params[i].line, stmt->params[i].slot);
            }
            dump_stmt(stmt->body, depth + 1);
            return;
        case STMT_PROTOTYPE:
            printf("Prototype %s (line %d, returns %s)\n",
                   stmt->name, stmt->name_line, value_type_name(stmt->return_type));
            for (size_t i = 0; i < stmt->param_count; ++i) {
                dump_indent(depth + 1);
                printf("Parameter %s: %s%s (line %d, slot %d)\n",
                       stmt->params[i].name,
                       value_type_name(stmt->params[i].type),
                       stmt->params[i].is_array ? "[]" : "",
                       stmt->params[i].line, stmt->params[i].slot);
            }
            return;
        case STMT_RETURN:
            printf("Return (line %d)\n", stmt->line);
            if (stmt->expr != NULL) dump_expr(stmt->expr, depth + 1);
            return;
        case STMT_CALL:
            printf("CallStatement (line %d)\n", stmt->line);
            dump_expr(stmt->expr, depth + 1);
            return;
    }
}

static void dump_stmt_list(const Stmt *stmt, int depth)
{
    for (; stmt != NULL; stmt = stmt->next) dump_stmt(stmt, depth);
}

static void dump_expr(const Expr *expr, int depth)
{
    dump_indent(depth);
    switch (expr->kind) {
        case EXPR_INTEGER:
            printf("Integer %lld (line %d)\n", (long long)expr->value, expr->line);
            return;
        case EXPR_BOOLEAN:
            printf("Boolean %s (line %d)\n", expr->value ? "true" : "false", expr->line);
            return;
        case EXPR_STRING:
            printf("String ");
            value_print_quoted_string(expr->string, expr->string_length);
            printf(" (line %d)\n", expr->line);
            return;
        case EXPR_IDENTIFIER:
            if (expr->is_array) {
                printf("ArrayIdentifier %s: %s[] (line %d, slot %d)\n",
                       expr->name,
                       value_type_name(expr->array_element_type),
                       expr->line, expr->slot);
            } else {
                printf("Identifier %s (line %d, slot %d)\n",
                       expr->name, expr->line, expr->slot);
            }
            return;
        case EXPR_UNARY:
            printf("Unary %s (line %d)\n", unary_symbol(expr->unary_op), expr->line);
            dump_expr(expr->left, depth + 1);
            return;
        case EXPR_BINARY:
            printf("Binary %s (line %d)\n", binary_symbol(expr->binary_op), expr->line);
            dump_expr(expr->left, depth + 1);
            dump_expr(expr->right, depth + 1);
            return;
        case EXPR_CALL:
            if (expr->is_qualified) {
                printf("Call %s.%s (line %d)\n", expr->qualifier,
                       expr->name, expr->line);
            } else if (expr->is_length_call) {
                printf("LengthCall (line %d)\n", expr->line);
            } else if (expr->builtin != BUILTIN_NONE) {
                printf("BuiltinCall %s (line %d)\n",
                       ast_builtin_name(expr->builtin), expr->line);
            } else {
                printf("Call %s (line %d)\n", expr->name, expr->line);
            }
            for (size_t i = 0; i < expr->argument_count; ++i) {
                dump_expr(expr->arguments[i], depth + 1);
            }
            return;
        case EXPR_INDEX:
            printf("Index %s: %s (line %d, slot %d)\n",
                   expr->name, value_type_name(expr->array_element_type),
                   expr->line, expr->slot);
            dump_expr(expr->index, depth + 1);
            return;
    }
}

void ast_dump_program(const Stmt *program)
{
    printf("Program\n");
    dump_stmt_list(program, 1);
}
