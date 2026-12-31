#ifndef BUGZERO_LANG_H
#define BUGZERO_LANG_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define BUGZERO_IDENTIFIER_MAX 63
#define BUGZERO_STRING_LITERAL_MAX 4096
#define BUGZERO_ARRAY_LENGTH_MAX 65536

typedef enum ValueType {
    VALUE_TYPE_INT = 0,
    VALUE_TYPE_BOOL,
    VALUE_TYPE_STRING,
    VALUE_TYPE_VOID
} ValueType;

typedef enum TokenKind {
    TOK_EOF = 0,
    TOK_ERROR = 256,
    TOK_LET,
    TOK_PRINT,
    TOK_IF,
    TOK_ELSE,
    TOK_WHILE,
    TOK_FOR,
    TOK_BREAK,
    TOK_CONTINUE,
    TOK_TRUE,
    TOK_FALSE,
    TOK_IDENTIFIER,
    TOK_INTEGER,
    TOK_STRING,
    TOK_LPAREN,
    TOK_RPAREN,
    TOK_LBRACE,
    TOK_RBRACE,
    TOK_LBRACKET,
    TOK_RBRACKET,
    TOK_SEMICOLON,
    TOK_ASSIGN,
    TOK_PLUS,
    TOK_MINUS,
    TOK_STAR,
    TOK_SLASH,
    TOK_PERCENT,
    TOK_BANG,
    TOK_AND_AND,
    TOK_OR_OR,
    TOK_EQUAL_EQUAL,
    TOK_BANG_EQUAL,
    TOK_LESS,
    TOK_LESS_EQUAL,
    TOK_GREATER,
    TOK_GREATER_EQUAL,
    TOK_FN,
    TOK_RETURN,
    TOK_INT_TYPE,
    TOK_BOOL_TYPE,
    TOK_STRING_TYPE,
    TOK_VOID_TYPE,
    TOK_IMPORT,
    TOK_AS,
    TOK_DOT,
    TOK_ARROW,
    TOK_COMMA
} TokenKind;

typedef struct Token {
    TokenKind kind;
    int line;
    int64_t integer;
    char text[BUGZERO_IDENTIFIER_MAX + 1];
    char string[BUGZERO_STRING_LITERAL_MAX + 1];
    size_t string_length;
} Token;

extern Token lexer_token;
extern bool lexer_failed;
extern const char *source_path;

#endif
