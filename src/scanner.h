/**
 * IFJ26
 * @file scanner.h
 * 
 * @brief Lexical analyzer - token types and scanner interface.
 * @author Johana Zatloukalova - xzatloj00
 */

#ifndef SCANNER_H
#define SCANNER_H

#include <stdio.h>

/** @brief Token types returned by the scanner. */
typedef enum {
    // special tokens
    TOKEN_EOF,
    TOKEN_EOL,             /**< end of logical line (separates commands) */
    TOKEN_INDENT,          /**< start of indented block */
    TOKEN_DEDENT,          /**< end of indented block */

    // identifiers and literals
    TOKEN_IDENTIFIER,      /**< name in Token::str = name */
    TOKEN_INT_LITERAL,     /**< value in Token::value.i */
    TOKEN_DOUBLE_LITERAL,  /**< value in Token::value.d */
    TOKEN_STRING_LITERAL,  /**< content in Token::str; escape sequence are already processed in single-line literals,
                                 and multiple literals ('"""') are taken literally) */

    // keywords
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

    TOKEN_AT_MAIN, /**< '\@main' annotation (one token) */

    // operators
    TOKEN_PLUS,             // +
    TOKEN_MINUS,            // -    (also unary; no negative literals)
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

    // punctuation
    TOKEN_LPAR,             // (
    TOKEN_RPAR,             // )
    TOKEN_COMMA,            // ,
    TOKEN_COLON,            // :
    TOKEN_SEMICOLON,        // ;
    TOKEN_DOT,              // . 

    // interpolated strings
    TOKEN_INTERP_BEGIN,      /**< start of the string: 's"' or 's"""' */
    TOKEN_INTERP_TEXT,       /**< literal text in Token::str */
    TOKEN_INTERP_VAR,        /**< variable name after '$' in Token::str */
    TOKEN_INTERP_EXPR_BEGIN, /**< '${' */
    TOKEN_INTERP_EXPR_END,   /**< '}' closing  '${...}' */
    TOKEN_INTERP_END,        /**<  closing quote(s) of the string */

} TokenType;

/** @brief Token returned by the scanner. */
typedef struct {
    TokenType type;     /**< token type */
    int line;           /**< source code line number (for error messages) */
    union {
        long long i;    /**< TOKEN_INT_LITERAL (int range from IFJcode26) */
        double d;       /**< TOKEN_DOUBLE_LITERAL */ 
    } value;            /**< numeric value of the literal */
    char *str;          /**< text of identifiers, strings and interpolation parts;
                             allocated by the scanner, NULL for other tokens;
                             never contains '\0' */
} Token;

/** 
 * @brief Tells the scanner how to treat a line end at the current position.
 * 
 * A line end is the end of a non-empty logical line: an LF or the end of the file,
 * a block comment containing a new line counts as one too.
 * Empty lines (only whitespace or comments) are never a line end.
 */
typedef enum{
    EOL_FORBIDDEN,  /**< line end is a syntax error (exit code 2) */
    EOL_OPTIONAL,   /**< line end is skipped like whitespace (INDENT / DEDENT still follow) */
    EOL_REQUIRED    /**< line end is returned as TOKEN_EOL, anything else is a syntax error (exit code 2) */
} EOLRule;

/**
 * @brief Reads the next token from the source file.
 * 
 * On lexical error prints a message to stderr and exits with code 1,
 * on a syntax error (e.g. a line end where the rule does not allow it) with code 2.
 * A line end in the file is LF (CRLF is read as LF).
 * After a token was read by peek_token(), the rule must be the same as in that peek (see peek_token()).
 * 
 * @param[in] input source file opened for reading
 * @param[in] rule how a line end is treated at the current position (see EOLRule)
 * 
 * @return next token (TOKEN_EOF at the end of the file), free it with free_token()
 */
Token get_token(FILE *input, EOLRule rule);

/**
 * @brief Returns the next token without consuming it.
 *
 * The following get_token() returns the same token (so does another peek_token()).
 * Both calls must use the same rule, because the line end is handled when the token is read
 * (a line end skipped by a peek with EOL_OPTIONAL cannot be asked for later).
 * A different rule is a bug of the caller and ends with exit code 99.
 * The token is read from the file by this call, so a lexical or syntax error is reported here.
 *
 * @param[in] input source file opened for reading
 * @param[in] rule how a line end is treated at the current position (see EOLRule)
 *
 * @return copy of the next token, free it with free_token()
 */
Token peek_token(FILE *input, EOLRule rule);

/**
 * @brief Frees the memory held by the token and sets its str to NULL.
 * 
 * @param[in,out] token token to be freed
 */
void free_token(Token *token); 

#endif /* SCANNER_H */