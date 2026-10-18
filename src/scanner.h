#ifndef SCANNER_H
#define SCANNER_H

#include <stdio.h>

typedef enum {
    /* special tokens */
    TOKEN_EOF,
    TOKEN_EOL,             // end of logical line (separates commands)
    TOKEN_INDENT,          // start of indented block
    TOKEN_DEDENT,          // end of indented block (restores previous indentation level)

    /* identifiers and literals */
    TOKEN_IDENTIFIER,      // str = name
    TOKEN_INT_LITERAL,     // value.i
    TOKEN_DOUBLE_LITERAL,  // value.d
    TOKEN_STRING_LITERAL,  // str = content AFTER processing escape sequences (single-line and multi-line """ literal)

    /* keywords */
    TOKEN_KW_DEF,
    TOKEN_KW_DO,
    TOKEN_KW_ELSE,
    TOKEN_KW_IF,

    TOKEN_KW_IMPORT,
    TOKEN_KW_RETURN,
    TOKEN_KW_THEN,
    TOKEN_KW_VAL,
    TOKEN_KW_VAR,
    TOKEN_KW_WHILE,
    TOKEN_KW_INT,           // Int
    TOKEN_KW_DOUBLE,        // Double
    TOKEN_KW_STRING,        // String
    TOKEN_KW_UNIT,          // Unit
    TOKEN_KW_BOOLEAN,       // Boolean   (BOOLTHEN)
    TOKEN_KW_TRUE,          // true      (BOOLTHEN)
    TOKEN_KW_FALSE,         // false     (BOOLTHEN)
    TOKEN_KW_FOR,           // for       (CONTROL)
    TOKEN_KW_EXTENSION,     // extension (EXTKW) 

    /* @main annotation (single token: '@' + immediately 'main') */
    TOKEN_AT_MAIN,

    /* operators */
    TOKEN_PLUS,             // +
    TOKEN_MINUS,            // -    (also unary; negative literals do not exist)
    TOKEN_MUL,              // *    (also in 'import ifj26.*')
    TOKEN_DIV,              // /
    TOKEN_LT,               // <
    TOKEN_LE,               // <=
    TOKEN_GT,               // >
    TOKEN_GE,               // >=
    TOKEN_EQ,               // ==
    TOKEN_NEQ,              // !=
    TOKEN_ASSIGN,           // =
    TOKEN_NOT,              // !    (BOOLTHEN)
    TOKEN_AND,              // &&   (BOOLTHEN)
    TOKEN_OR,               // ||   (BOOLTHEN)
    TOKEN_LARROW,           // <-   (CONTROL)

    /* punctuation */
    TOKEN_LPAR,             // (
    TOKEN_RPAR,             // )
    TOKEN_COMMA,            // ,
    TOKEN_COLON,            // :
    TOKEN_SEMICOLON,        // ;
    TOKEN_DOT,              // . 

/* INTERPOLATED STRINGS (e.g., s"Hello $name, next year you will be ${age + 1}"):
 *    The scanner does not return the entire string at once, but breaks it down into a sequence of tokens:
 *    - String start/end (INTERP_BEGIN, INTERP_END)
 *    - Plain text inside (INTERP_TEXT)
 *    - Variable following a dollar sign (INTERP_VAR -> $name)
 *    - Expression start/end (INTERP_EXPR_BEGIN/END -> ${...}), inside which
 *      it continues to return standard tokens (variables, numbers, plus, etc.)
 */

    TOKEN_INTERP_BEGIN,      // s" or s """
    TOKEN_INTERP_TEXT,       // str = liteeral part of string
    TOKEN_INTERP_VAR,        // str = variable naame after '$' 
    TOKEN_INTERP_EXPR_BEGIN, // ${
    TOKEN_INTERP_EXPR_END,   // } closing s ${...}
    TOKEN_INTERP_END,        // closing quote(s)

} TokenType;

typedef struct {
    TokenType type;
    int line;           // source code line number (for error messages)
    union {
        long long i;    // TOKEN_INT_LITERAL (int range from IFJcode26)
        double d;         // TOKEN_DOUBLE_LITERAL 
    } value;
    char *str;          /* TOKEN_IDENTIFIER, TOKEN_STRING_LITERAL, TOKEN_INTERP_TEXT, TOKEN_INTERP_VAR:
                            null-terminated, allocated by scanner (malloc);
                            NULL for other tokens. Source is ASCII only
                            and escape sequences do not produce '\0'. */
} Token;

/* reads the next token from the source file 
   on a lexical error prints a message to stderr and exits the program with code 1. */
Token getToken(FILE *input);

/* frees memory held by the token (str) and sets it to NULL */
void freeToken(Token *token); 

#endif /* SCANNER_H */