#ifndef BUGZERO_AST_H
#define BUGZERO_AST_H

#include "lang.h"

#include <stddef.h>

typedef enum ExprKind {
    EXPR_INTEGER,
    EXPR_BOOLEAN,
    EXPR_STRING,
    EXPR_IDENTIFIER,
    EXPR_UNARY,
    EXPR_BINARY,
    EXPR_CALL,
    EXPR_INDEX
} ExprKind;

typedef enum UnaryOp {
    UNARY_NEGATE,
    UNARY_NOT
} UnaryOp;

typedef enum BuiltinKind {
    BUILTIN_NONE = 0,
    BUILTIN_INPUT,
    BUILTIN_EOF,
    BUILTIN_TO_INT,
    BUILTIN_TO_STRING,
    BUILTIN_LENGTH
} BuiltinKind;

typedef enum BinaryOp {
    BINARY_ADD,
    BINARY_SUBTRACT,
    BINARY_MULTIPLY,
    BINARY_DIVIDE,
    BINARY_REMAINDER,
    BINARY_EQUAL,
    BINARY_NOT_EQUAL,
    BINARY_LESS,
    BINARY_LESS_EQUAL,
    BINARY_GREATER,
    BINARY_GREATER_EQUAL,
    BINARY_LOGICAL_AND,
    BINARY_LOGICAL_OR
} BinaryOp;

typedef struct Expr Expr;
struct Expr {
    ExprKind kind;
    ValueType type;
    int line;
    int64_t value;
    char name[BUGZERO_IDENTIFIER_MAX + 1];
    char qualifier[BUGZERO_IDENTIFIER_MAX + 1];
    bool is_qualified;
    char *string;
    size_t string_length;
    UnaryOp unary_op;
    BinaryOp binary_op;
    Expr *left;
    Expr *right;
    Expr *index;
    Expr **arguments;
    size_t argument_count;
    int function_index;
    ValueType call_return_type;
    BuiltinKind builtin;
    bool is_array;
    ValueType array_element_type;
    bool is_length_call;
    int slot;
};

typedef struct Param {
    char name[BUGZERO_IDENTIFIER_MAX + 1];
    ValueType type;
    bool is_array;
    int line;
    int slot;
} Param;

typedef enum StmtKind {
    STMT_IMPORT,
    STMT_LET,
    STMT_ASSIGN,
    STMT_PRINT,
    STMT_IF,
    STMT_WHILE,
    STMT_FOR,
    STMT_BREAK,
    STMT_CONTINUE,
    STMT_BLOCK,
    STMT_FUNCTION,
    STMT_PROTOTYPE,
    STMT_RETURN,
    STMT_CALL,
    STMT_INDEX_ASSIGN
} StmtKind;

typedef struct Stmt Stmt;
struct Stmt {
    StmtKind kind;
    int line;
    int name_line;
    char name[BUGZERO_IDENTIFIER_MAX + 1];
    char *import_path;
    size_t import_path_length;
    Expr *expr;
    Stmt *then_branch;
    Stmt *else_branch;
    Stmt *body;
    Stmt *init;
    Stmt *update;
    Stmt *first;
    Stmt *next;
    Param *params;
    size_t param_count;
    ValueType return_type;
    int function_index;
    int first_slot;
    int slot_count;
    int end_line;
    int slot;
    bool is_array_decl;
    bool has_type_annotation;
    ValueType annotation_type;
    ValueType scalar_type;
    bool has_declared_length;
    int64_t declared_length;
    ValueType array_element_type;
    int64_t resolved_array_length;
    Expr **array_initializers;
    size_t array_initializer_count;
    Expr *index;
};

Expr *ast_integer(int64_t value, int line);
Expr *ast_boolean(bool value, int line);
Expr *ast_string(const char *bytes, size_t length, int line);
Expr *ast_identifier(const char *name, int line);
Expr *ast_unary(UnaryOp op, Expr *operand, int line);
Expr *ast_binary(BinaryOp op, Expr *left, Expr *right, int line);
BuiltinKind ast_builtin_kind(const char *name);
const char *ast_builtin_name(BuiltinKind builtin);
Expr *ast_call(const char *name, Expr **arguments, size_t argument_count, int line);
Expr *ast_qualified_call(const char *qualifier, const char *name,
                         Expr **arguments, size_t argument_count, int line);
Expr *ast_index(const char *name, Expr *index, int line);

Stmt *ast_import(const char *path, size_t path_length, const char *alias,
                 int line);
Stmt *ast_let(const char *name, int name_line, bool has_type,
              ValueType annotation_type, Expr *initializer, int line);
Stmt *ast_array_let(const char *name, int name_line, bool has_type,
                    ValueType annotation_type, bool has_length,
                    int64_t declared_length, Expr **initializers,
                    size_t initializer_count, int line);
Stmt *ast_assign(const char *name, Expr *value, int line);
Stmt *ast_index_assign(const char *name, Expr *index, Expr *value, int line);
Stmt *ast_print(Expr *value, int line);
Stmt *ast_if(Expr *condition, Stmt *then_branch, Stmt *else_branch, int line);
Stmt *ast_while(Expr *condition, Stmt *body, int line);
Stmt *ast_for(Stmt *init, Expr *condition, Stmt *update, Stmt *body, int line);
Stmt *ast_break(int line);
Stmt *ast_continue(int line);
Stmt *ast_block(Stmt *first, int line);
Stmt *ast_function(const char *name, int name_line, Param *params,
                   size_t param_count, ValueType return_type, Stmt *body,
                   int line);
Stmt *ast_prototype(const char *name, int name_line, Param *params,
                    size_t param_count, ValueType return_type, int line);
Stmt *ast_return(Expr *value, int line);
Stmt *ast_call_stmt(Expr *call, int line);

void ast_free_expr(Expr *expr);
void ast_free_stmt(Stmt *stmt);
void ast_dump_program(const Stmt *program);

#endif
