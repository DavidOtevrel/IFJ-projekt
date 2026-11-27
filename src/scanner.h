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
  TOKEN_EOL,    /**< end of logical line (separates commands) */
  TOKEN_INDENT, /**< start of indented block */
  TOKEN_DEDENT, /**< end of indented block */

  // identifiers and literals
  TOKEN_IDENTIFIER,     /**< name in Token::str = name */
  TOKEN_INT_LITERAL,    /**< value in Token::value.i */
  TOKEN_DOUBLE_LITERAL, /**< value in Token::value.d */
  TOKEN_STRING_LITERAL, /**< content in Token::str; escape sequence are already processed in single-line literals,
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
  TOKEN_KW_INT,        // Int
  TOKEN_KW_DOUBLE,     // Double
  TOKEN_KW_STRING,     // String
  TOKEN_KW_UNIT,       // Unit
  TOKEN_KW_BOOLEAN,    // Boolean   (BOOLTHEN)
  TOKEN_KW_TRUE,       // true      (BOOLTHEN)
  TOKEN_KW_FALSE,      // false     (BOOLTHEN)
  TOKEN_KW_FOR,        // for       (CONTROL)
  TOKEN_KW_EXTENSION,  // extension (EXTKW)

  TOKEN_AT_MAIN, /**< '\@main' annotation (one token) */

  // operators
  TOKEN_PLUS,    // +
  TOKEN_MINUS,   // -    (also unary; no negative literals)
  TOKEN_MUL,     // *    (also in 'import ifj26.*')
  TOKEN_DIV,     // /
  TOKEN_LT,      // <
  TOKEN_LE,      // <=
  TOKEN_GT,      // >
  TOKEN_GE,      // >=
  TOKEN_EQ,      // ==
  TOKEN_NEQ,     // !=
  TOKEN_ASSIGN,  // =
  TOKEN_NOT,     // !    (BOOLTHEN)
  TOKEN_AND,     // &&   (BOOLTHEN)
  TOKEN_OR,      // ||   (BOOLTHEN)
  TOKEN_LARROW,  // <-   (CONTROL)

  // punctuation
  TOKEN_LPAR,       // (
  TOKEN_RPAR,       // )
  TOKEN_COMMA,      // ,
  TOKEN_COLON,      // :
  TOKEN_SEMICOLON,  // ;
  TOKEN_DOT,        // .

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
  TokenType type; /**< token type */
  int line;       /**< source code line number (for error messages) */
  union {
    long long i; /**< TOKEN_INT_LITERAL (int range from IFJcode26) */
    double d;    /**< TOKEN_DOUBLE_LITERAL */
  } value;       /**< numeric value of the literal */
  char *str;     /**< text of identifiers, strings and interpolation parts;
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
typedef enum {
  EOL_FORBIDDEN, /**< line end is a syntax error (exit code 2) */
  EOL_OPTIONAL,  /**< line end is skipped like whitespace (INDENT / DEDENT still follow) */
  EOL_REQUIRED, /**< line end is returned as TOKEN_EOL, anything else is a syntax error (exit code 2) */
  EOL_EXPR,     /**< inside an expression (e.g. after '1 + 2'): other tokens are returned as usual,
                a line end is returned as TOKEN_EOL after an operand, ')' or a bare 'return',
                after anything else (e.g. an operator) it is a syntax error (exit code 2) */
  EOL_BODY /* after '=' of a function: the line end is returned as TOKEN_EOL, any other token passes */
} EOLRule;

/**
 * @brief Reads the next token from the source file.
 *
 * Exits with code 1 on a lexical error and with code 2 on a syntax error
 * (e.g. a line end where the rule forbids it). CRLF is read as LF.
 * After peek_token() / peek_next_token() the rule must match the peek (see peek_token()).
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
 * It must use the same rule as the peek, because the line end is handled when the token is read;
 * a different rule ends with exit code 99. Exception: a token peeked with EOL_EXPR or EOL_BODY
 * may be read with another rule unless it is TOKEN_EOL (then only EOL_REQUIRED, or the same rule,
 * is allowed); a token that is not TOKEN_EOL read with EOL_REQUIRED is a syntax error (code 2).
 * A lexical or syntax error is reported here, as the token is read by this call.
 *
 * @param[in] input source file opened for reading
 * @param[in] rule how a line end is treated at the current position (see EOLRule)
 *
 * @return copy of the next token, free it with free_token()
 */
Token peek_token(FILE *input, EOLRule rule);

/**
 * @brief Returns the token after the one returned by peek_token(), without consuming anything.
 *
 * Must be preceded by peek_token() (otherwise ERR_INTERNAL, 99). The line end after the first
 * token is handled when the second token is read, so use EOL_EXPR when the first token is an
 * operand (e.g. an identifier): a line end is then returned as TOKEN_EOL. The following
 * get_token() calls must use rules compatible with the ones the tokens were peeked with
 * (see peek_token()). A lexical or syntax error is reported here.
 * At most two tokens can be read ahead.
 *
 * @param[in] input source file opened for reading
 * @param[in] rule how a line end is treated after the first peeked token
 *
 * @return copy of the second next token, free it with free_token()
 */
Token peek_next_token(FILE *input, EOLRule rule);

/**
 * @brief Frees the memory held by the token and sets its str to NULL.
 * 
 * @param[in,out] token token to be freed
 */
void free_token(Token *token);

#endif /* SCANNER_H */
