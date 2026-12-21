#ifndef BUGZERO_AST_H
#define BUGZERO_AST_H

#include "lang.h"

#include <stddef.h>

typedef enum ExprType {
    EXPR_TYPE_SCALAR = 0,
    EXPR_TYPE_STRING
} ExprType;

typedef enum ExprKind {
    EXPR_INTEGER,
    EXPR_BOOLEAN,
    EXPR_STRING,
    EXPR_IDENTIFIER,
    EXPR_UNARY,
    EXPR_BINARY
} ExprKind;

typedef enum UnaryOp {
    UNARY_NEGATE,
    UNARY_NOT
} UnaryOp;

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
    ExprType type;
    int line;
    int64_t value;
    char name[BUGZERO_IDENTIFIER_MAX + 1];
    char *string;
    size_t string_length;
    UnaryOp unary_op;
    BinaryOp binary_op;
    Expr *left;
    Expr *right;
    int slot;
};

typedef enum StmtKind {
    STMT_LET,
    STMT_ASSIGN,
    STMT_PRINT,
    STMT_IF,
    STMT_WHILE,
    STMT_FOR,
    STMT_BREAK,
    STMT_CONTINUE,
    STMT_BLOCK
} StmtKind;

typedef struct Stmt Stmt;
struct Stmt {
    StmtKind kind;
    int line;
    int name_line;
    char name[BUGZERO_IDENTIFIER_MAX + 1];
    Expr *expr;
    Stmt *then_branch;
    Stmt *else_branch;
    Stmt *body;
    Stmt *init;
    Stmt *update;
    Stmt *first;
    Stmt *next;
    int slot;
};

Expr *ast_integer(int64_t value, int line);
Expr *ast_boolean(bool value, int line);
Expr *ast_string(const char *bytes, size_t length, int line);
Expr *ast_identifier(const char *name, int line);
Expr *ast_unary(UnaryOp op, Expr *operand, int line);
Expr *ast_binary(BinaryOp op, Expr *left, Expr *right, int line);

Stmt *ast_let(const char *name, int name_line, Expr *initializer, int line);
Stmt *ast_assign(const char *name, Expr *value, int line);
Stmt *ast_print(Expr *value, int line);
Stmt *ast_if(Expr *condition, Stmt *then_branch, Stmt *else_branch, int line);
Stmt *ast_while(Expr *condition, Stmt *body, int line);
Stmt *ast_for(Stmt *init, Expr *condition, Stmt *update, Stmt *body, int line);
Stmt *ast_break(int line);
Stmt *ast_continue(int line);
Stmt *ast_block(Stmt *first, int line);

void ast_free_expr(Expr *expr);
void ast_free_stmt(Stmt *stmt);
void ast_dump_program(const Stmt *program);

#endif
