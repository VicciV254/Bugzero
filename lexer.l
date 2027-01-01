%option noyywrap nodefault yylineno never-interactive noinput nounput
%x COMMENT STRING

%{
#include "lang.h"
#include <errno.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

Token lexer_token;
bool lexer_failed = false;
static int comment_start_line = 1;
static int string_start_line = 1;

#define TOKEN(kind_) do { \
    lexer_token.kind = (kind_); \
    lexer_token.line = yylineno; \
    lexer_token.text[0] = '\0'; \
    lexer_token.string[0] = '\0'; \
    lexer_token.string_length = 0; \
    lexer_token.integer = 0; \
    return (kind_); \
} while (0)

static int lexical_error_at(int line, const char *message)
{
    fprintf(stderr, "%s:%d: lexical error: %s\n", source_path, line, message);
    lexer_failed = true;
    lexer_token.kind = TOK_ERROR;
    lexer_token.line = line;
    return TOK_ERROR;
}

static int lexical_error(const char *message)
{
    return lexical_error_at(yylineno, message);
}

static int append_string_bytes(const char *bytes, size_t length)
{
    if (length > BUGZERO_STRING_LITERAL_MAX - lexer_token.string_length) return 0;
    memcpy(lexer_token.string + lexer_token.string_length, bytes, length);
    lexer_token.string_length += length;
    lexer_token.string[lexer_token.string_length] = '\0';
    return 1;
}
%}

DIGIT       [0-9]
IDENT_START [A-Za-z_]
IDENT_CONT  [A-Za-z0-9_]
IDENT       {IDENT_START}{IDENT_CONT}*
INTEGER     {DIGIT}+

%%

[ \t\r\f\v]+          ;
\n                      ;
"//"[^\n]*              ;
"/*"                    { comment_start_line = yylineno; BEGIN(COMMENT); }
<COMMENT>"*/"           { BEGIN(INITIAL); }
<COMMENT>\n              ;
<COMMENT>.               ;
<COMMENT><<EOF>>         {
                            fprintf(stderr, "%s:%d: lexical error: unterminated block comment\n",
                                    source_path, comment_start_line);
                            lexer_failed = true;
                            lexer_token.kind = TOK_ERROR;
                            lexer_token.line = comment_start_line;
                            return TOK_ERROR;
                        }

"let"                   { TOKEN(TOK_LET); }
"print"                 { TOKEN(TOK_PRINT); }
"if"                    { TOKEN(TOK_IF); }
"else"                  { TOKEN(TOK_ELSE); }
"while"                 { TOKEN(TOK_WHILE); }
"for"                   { TOKEN(TOK_FOR); }
"break"                 { TOKEN(TOK_BREAK); }
"continue"              { TOKEN(TOK_CONTINUE); }
"true"                  { TOKEN(TOK_TRUE); }
"false"                 { TOKEN(TOK_FALSE); }
"fn"                    { TOKEN(TOK_FN); }
"return"                { TOKEN(TOK_RETURN); }
"int"                   { TOKEN(TOK_INT_TYPE); }
"bool"                  { TOKEN(TOK_BOOL_TYPE); }
"string"                { TOKEN(TOK_STRING_TYPE); }
"void"                  { TOKEN(TOK_VOID_TYPE); }
"import"                { TOKEN(TOK_IMPORT); }
"as"                    { TOKEN(TOK_AS); }

{INTEGER}               {
                            char *end = NULL;
                            errno = 0;
                            long long value = strtoll(yytext, &end, 10);
                            if (errno == ERANGE || end == yytext || *end != '\0'
                                || value > INT64_MAX || value < INT64_MIN) {
                                return lexical_error("integer literal is outside the signed 64-bit range");
                            }
                            lexer_token.kind = TOK_INTEGER;
                            lexer_token.line = yylineno;
                            lexer_token.integer = (int64_t)value;
                            lexer_token.text[0] = '\0';
                            lexer_token.string[0] = '\0';
                            lexer_token.string_length = 0;
                            return TOK_INTEGER;
                        }
{IDENT}                 {
                            size_t length = (size_t)yyleng;
                            if (length > BUGZERO_IDENTIFIER_MAX) {
                                return lexical_error("identifier is longer than 63 characters");
                            }
                            lexer_token.kind = TOK_IDENTIFIER;
                            lexer_token.line = yylineno;
                            lexer_token.integer = 0;
                            lexer_token.string[0] = '\0';
                            lexer_token.string_length = 0;
                            memcpy(lexer_token.text, yytext, length);
                            lexer_token.text[length] = '\0';
                            return TOK_IDENTIFIER;
                        }

\"                      {
                            string_start_line = yylineno;
                            lexer_token.string[0] = '\0';
                            lexer_token.string_length = 0;
                            BEGIN(STRING);
                        }
<STRING>\"              {
                            lexer_token.kind = TOK_STRING;
                            lexer_token.line = string_start_line;
                            lexer_token.integer = 0;
                            lexer_token.text[0] = '\0';
                            lexer_token.string[lexer_token.string_length] = '\0';
                            BEGIN(INITIAL);
                            return TOK_STRING;
                        }
<STRING>\\\"            {
                            if (!append_string_bytes("\"", 1)) {
                                return lexical_error_at(string_start_line,
                                    "string literal is longer than 4096 decoded bytes");
                            }
                        }
<STRING>\\\\            {
                            if (!append_string_bytes("\\", 1)) {
                                return lexical_error_at(string_start_line,
                                    "string literal is longer than 4096 decoded bytes");
                            }
                        }
<STRING>\\n             {
                            if (!append_string_bytes("\n", 1)) {
                                return lexical_error_at(string_start_line,
                                    "string literal is longer than 4096 decoded bytes");
                            }
                        }
<STRING>\\t             {
                            if (!append_string_bytes("\t", 1)) {
                                return lexical_error_at(string_start_line,
                                    "string literal is longer than 4096 decoded bytes");
                            }
                        }
<STRING>\\r             {
                            if (!append_string_bytes("\r", 1)) {
                                return lexical_error_at(string_start_line,
                                    "string literal is longer than 4096 decoded bytes");
                            }
                        }
<STRING>\\.              {
                            return lexical_error_at(string_start_line,
                                "invalid escape sequence in string literal");
                        }
<STRING>\\\n            {
                            return lexical_error_at(string_start_line,
                                "unterminated string literal");
                        }
<STRING>\\              {
                            return lexical_error_at(string_start_line,
                                "unterminated string literal");
                        }
<STRING>\n              {
                            return lexical_error_at(string_start_line,
                                "unterminated string literal");
                        }
<STRING><<EOF>>          {
                            return lexical_error_at(string_start_line,
                                "unterminated string literal");
                        }
<STRING>[^"\\\n]        {
                            if (!append_string_bytes(yytext, (size_t)yyleng)) {
                                return lexical_error_at(string_start_line,
                                    "string literal is longer than 4096 decoded bytes");
                            }
                        }

"=="                    { TOKEN(TOK_EQUAL_EQUAL); }
"!="                    { TOKEN(TOK_BANG_EQUAL); }
"&&"                    { TOKEN(TOK_AND_AND); }
"||"                    { TOKEN(TOK_OR_OR); }
"<="                    { TOKEN(TOK_LESS_EQUAL); }
">="                    { TOKEN(TOK_GREATER_EQUAL); }
"->"                    { TOKEN(TOK_ARROW); }
"="                     { TOKEN(TOK_ASSIGN); }
"<"                     { TOKEN(TOK_LESS); }
">"                     { TOKEN(TOK_GREATER); }
"+"                     { TOKEN(TOK_PLUS); }
"-"                     { TOKEN(TOK_MINUS); }
"*"                     { TOKEN(TOK_STAR); }
"/"                     { TOKEN(TOK_SLASH); }
"%"                     { TOKEN(TOK_PERCENT); }
"!"                     { TOKEN(TOK_BANG); }
"("                     { TOKEN(TOK_LPAREN); }
")"                     { TOKEN(TOK_RPAREN); }
"{"                     { TOKEN(TOK_LBRACE); }
"}"                     { TOKEN(TOK_RBRACE); }
"["                     { TOKEN(TOK_LBRACKET); }
"]"                     { TOKEN(TOK_RBRACKET); }
";"                     { TOKEN(TOK_SEMICOLON); }
","                     { TOKEN(TOK_COMMA); }
"."                     { TOKEN(TOK_DOT); }

.                       {
                            char message[96];
                            snprintf(message, sizeof message, "unexpected character '%s'", yytext);
                            return lexical_error(message);
                        }

<<EOF>>                 {
                            lexer_token.kind = TOK_EOF;
                            lexer_token.line = yylineno;
                            lexer_token.text[0] = '\0';
                            lexer_token.string[0] = '\0';
                            lexer_token.string_length = 0;
                            lexer_token.integer = 0;
                            return TOK_EOF;
                        }

%%
