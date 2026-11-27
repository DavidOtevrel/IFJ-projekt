/**
 * IFJ26
 * @file scanner.c
 * 
 * @brief Lexical analyzer - implementation of the scanner (finite state machine).
 * @author Johana Zatloukalova - xzatloj00
 * 
 */

#include "scanner.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "error.h"

/* HELPER FUNCTIONS */

static int line_no = 1;  // current line number

#define PUSHBACK_MAX 4  // the closing '"""' of an interpolated string and the character after it
static int pushback[PUSHBACK_MAX];  // pushed-back characters (stack)
static int pushback_count = 0;

/* INDENTATION AND LINE STATE */

static int *indent_stack = NULL;  // indentation of open blocks, [0] = 0 means "no block"
static int indent_cap = 0;        // allocated size of indent_stack
static int indent_top = 0;        // index of the stack top
static int pending_dedent = 0;    // DEDENT tokens still to be returned
static int at_line_start = 1;     // next character is the first one on a physical line
static int line_pending = 0;      // indentation measured, no token was returned yet
static int line_indent = 0;       // leading spaces of the current line
static int line_has_tab = 0;      // leading whitespace of the current line contains a tab
static int line_has_token =
    0;  // a token (other than EOL / INDENT / DEDENT) was returned on this logical line
static int paren_depth = 0;   // depth of round brackets (a newline inside them is only whitespace)
static int cont_pending = 0;  // inside brackets: continuation line measured, no token yet
static int cont_indent = 0;   // leading spaces of that continuation line
static int cont_has_tab = 0;  // its leading whitespace contains a tab
static int newline_since_token =
    0;  // inside brackets: a line end was passed since the last returned token
static TokenType last_token =
    TOKEN_EOF;  // last returned token (EOL / INDENT / DEDENT do not count)

static void lex_error(const char *msg);
static void internal_error_msg(const char *msg);

/**
 * @brief Reads a character (pushed-back ones first) and counts lines.
 *
 * A CRLF pair from the file is returned as a single LF (files with Windows line ends),
 * a lone CR is a lexical error.
 *
 * @param[in] in source file
 *
 * @return the character, or EOF
 */
static int next_char(FILE *in) {
  int c;
  if (pushback_count > 0) {
    c = pushback[--pushback_count];
  } else {
    c = getc(in);
    if (c == '\r') {
      int n = getc(in);
      if (n == '\n') {
        c = '\n';  // CRLF -> LF
      } else {
        lex_error("standalone carriage return '\\r' is not allowed");
      }
    }
  }

  if (c == '\n') {
    line_no++;
  }
  return c;
}

/**
 * @brief Pushes a character back to the input (the last pushed is read first)
 * 
 * EOF is ignored. A pushed-back newline decrements the line number,
 * because next_char() counts it again.
 * 
 * @param[in] c character to push back
 */
static void unget_char(int c) {
  if (c == EOF) {
    return;  // EOF doesn't need to be pushed back; subsequent reads will return EOF anyway
  }

  if (c == '\n') {
    line_no--;
  }
  if (pushback_count >= PUSHBACK_MAX) {
    internal_error_msg("pushback buffer overflow");
  }
  pushback[pushback_count++] = c;
}

/** @brief Returns the next character without consuming it */
static int peek_char(FILE *in) {
  int c = next_char(in);
  unget_char(c);
  return c;
}

/** @brief Prints a lexical error to stderr and exits with ERR_LEXICAL (1) */
static void lex_error(const char *msg) {
  fprintf(stderr, "Lexical error on line %d: %s\n", line_no, msg);
  exit(ERR_LEXICAL);
}

/** @brief Prints a syntax error on the given line to stderr and exits with ERR_SYNTAX (2) */
static void syntax_error_at(int line, const char *msg) {
  fprintf(stderr, "Syntax error on line %d: %s\n", line, msg);
  exit(ERR_SYNTAX);
}

/** @brief Prints a syntax error on the current line to stderr and exits with ERR_SYNTAX (2)  */
static void syntax_error(const char *msg) { syntax_error_at(line_no, msg); }

/** @brief Prints an internal error (not caused by the input program) to stderr and exits with ERR_INTERNAL (99). */
static void internal_error_msg(const char *msg) {
  fprintf(stderr, "Internal compiler error: %s\n", msg);
  exit(ERR_INTERNAL);
}

/** @brief Prints an out-of-memory error to stderr and exits with ERR_INTERNAL (99). */
static void internal_error(void) { internal_error_msg("Out of memory"); }

/** @brief Creates a token of the given type on the current line, other fields get default values */
static Token make_token(TokenType type) {
  Token t;
  t.type = type;
  t.line = line_no;
  t.value.i = 0;
  t.str = NULL;
  return t;
}

/* CHARACTER CLASSIFICATION (ASCII, locale independent) */

/** @brief Checks if c is a decimal digit. */
static int is_digit(int c) { return c >= '0' && c <= '9'; }

/** @brief Checks if c can start an identifier (letter or '_') */
static int is_id_start(int c) {
  return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_';
}

/** @brief Checks if c can be part of an identifier (letter, digit or '_') */
static int is_id_char(int c) { return is_id_start(c) || is_digit(c); }

/* GROWING BUFFER FOR LEXEME TEXT (IDENTIFIER, STRING) */

/** @brief Growing text buffer for lexemes. */
typedef struct {
  char *data; /**< text, always null-terminated */
  size_t len; /**< current length */
  size_t cap; /**< allocated size */
} Buffer;

/** @brief Initializes the buffer with a capacity of 16 */
static void buf_init(Buffer *b) {
  b->cap = 16;
  b->len = 0;
  b->data = malloc(b->cap);
  if (b->data == NULL) {
    internal_error();
  }
  b->data[0] = '\0';
}

/** @brief Appends a character to the buffer, growing it when needed */
static void buf_push(Buffer *b, char c) {
  if (b->len + 1 >= b->cap)  // space for the character and the null terminator
  {
    size_t new_cap = b->cap * 2;
    char *tmp = realloc(b->data, new_cap);
    if (tmp == NULL) {
      free(b->data);
      internal_error();
    }
    b->data = tmp;
    b->cap = new_cap;
  }
  b->data[b->len++] = c;
  b->data[b->len] = '\0';
}

/* IDENTIFIERS, KEYWORDS, @main */

static const struct {
  const char *name;
  TokenType type;
} keywords[] = {
    {"def", TOKEN_KW_DEF},
    {"do", TOKEN_KW_DO},
    {"else", TOKEN_KW_ELSE},
    {"if", TOKEN_KW_IF},
    {"import", TOKEN_KW_IMPORT},
    {"return", TOKEN_KW_RETURN},
    {"then", TOKEN_KW_THEN},
    {"val", TOKEN_KW_VAL},
    {"var", TOKEN_KW_VAR},
    {"while", TOKEN_KW_WHILE},
    {"Int", TOKEN_KW_INT},
    {"Double", TOKEN_KW_DOUBLE},
    {"String", TOKEN_KW_STRING},
    {"Unit", TOKEN_KW_UNIT},
    {"Boolean", TOKEN_KW_BOOLEAN},
    {"true", TOKEN_KW_TRUE},
    {"false", TOKEN_KW_FALSE},
    {"for", TOKEN_KW_FOR},
    {"extension", TOKEN_KW_EXTENSION},
};

/**
 * @brief Looks a name up in the keyword table (case-sensitive)
 *
 * @param[in] name identifier text
 *
 * @return the keyword token type, or -1 if name is not a keyword
 */
static int keyword_type(const char *name) {
  size_t count = sizeof(keywords) / sizeof(keywords[0]);
  for (size_t i = 0; i < count; i++) {
    if (strcmp(name, keywords[i].name) == 0) {
      return keywords[i].type;
    }
  }
  return -1;
}

/**
 * @brief Reads an identifier or a keyword (case-sensitive)
 * 
 * The character that ends the word is pushed back.
 * 
 * @param[in] in source file
 * @param[in] first first character, already read
 * 
 * @return keyword token, or TOKEN_IDENTIFIER (name in str, freed by free_token)
 */
static Token read_word(FILE *in, int first) {
  Buffer b;
  buf_init(&b);
  buf_push(&b, (char)first);

  int c = next_char(in);
  while (c != EOF && is_id_char(c)) {
    buf_push(&b, (char)c);
    c = next_char(in);
  }
  unget_char(c);

  // standalone '_' is not an identifier (used only in extensions)
  if (b.len == 1 && b.data[0] == '_') {
    free(b.data);
    lex_error("standalone '_' is not a valid identifier");
  }

  // is it a keyword
  int kw = keyword_type(b.data);
  if (kw != -1) {
    free(b.data);
    return make_token((TokenType)kw);
  }
  Token t = make_token(TOKEN_IDENTIFIER);
  t.str = b.data;  // memory ownership is transferred to the token; freed by free_token
  return t;
}

/**
 * @brief Reads the rest of the '\@main' annotation ('@' is already read)
 * 
 * 'main' must follow immediately and no identifier character may follow it ('@mainx' is an error)
 * 
 * @param[in] in source file
 * 
 * @return TOKEN_AT_MAIN
 */
static Token read_at_main(FILE *in) {
  const char *expected = "main";
  for (const char *p = expected; *p != '\0'; p++) {
    int c = next_char(in);
    if (c != *p) {
      unget_char(c);
      lex_error("'@' must be immediately followed by 'main'");
    }
  }

  int c = next_char(in);
  if (c != EOF && is_id_char(c)) {
    lex_error("identifier cannot continue after '@main'");
  }
  unget_char(c);
  return make_token(TOKEN_AT_MAIN);
}

/**
 * @brief Reads an operator that may be followed by '=' (e.g. '<' or '<=')
 * 
 * @param[in] in source file
 * @param[in] single token type without '='
 * @param[in] with_eq token type with '='
 * 
 * @return the matching token
 */
static Token read_op_with_optional_eq(FILE *in, TokenType single, TokenType with_eq) {
  // check next character for '='
  int c = next_char(in);
  if (c == '=') {
    return make_token(with_eq);
  }
  // not '=', push back
  unget_char(c);
  return make_token(single);
}

/**
 * @brief Reads a sequence of digits into the buffer (underscores between digits are skipped)
 * 
 * @param[in] in source file 
 * @param[in,out] b buffer the digits are appended to
 * 
 * @return number of digits read
 */
static size_t read_digits(FILE *in, Buffer *b) {
  size_t count = 0;
  int c = next_char(in);
  while (1) {
    if (is_digit(c)) {
      buf_push(b, (char)c);
      count++;
      c = next_char(in);
    } else if (c == '_' && count > 0)  // handle underscores between digits
    {
      while (c == '_') {
        c = next_char(in);
      }

      if (!is_digit(c))  // must be followed by a digit
      {
        free(b->data);
        lex_error("underscore in a number must be followed by a digit");
      }
    } else {
      break;
    }
  }
  unget_char(c);
  return count;
}

/**
 * @brief Reads an Int or Double literal (fraction, exponent, optional 'd' suffix)
 * 
 * @param[in] in source file
 * 
 * @return TOKEN_INT_LITERAL or TOKEN_DOUBLE_LITERAL
 */
static Token read_number(FILE *in) {
  Buffer b;
  buf_init(&b);
  int is_double = 0;

  // read integer part
  size_t int_digits = read_digits(in, &b);
  int leading_zero = (int_digits > 1 && b.data[0] == '0');

  int c = next_char(in);  // next character after integer

  // read fractional part if '.' followed by a digit
  if (c == '.' && is_digit(peek_char(in))) {
    buf_push(&b, '.');
    read_digits(in, &b);
    is_double = 1;
    c = next_char(in);
  }

  // read exponent part (e/E)
  if (c == 'e' || c == 'E') {
    buf_push(&b, 'e');
    c = next_char(in);
    if (c == '+' || c == '-') {
      buf_push(&b, (char)c);
    } else {
      unget_char(c);
    }

    if (read_digits(in, &b) == 0) {
      free(b.data);
      lex_error("exponent must contain at least one digit");
    }
    is_double = 1;
    c = next_char(in);
  }

  // optional double suffix (d/D), the spec allows it only after a fraction or an exponent
  if (is_double && (c == 'd' || c == 'D')) {
    c = next_char(in);
  }

  // checks for invalid trailing characters
  if (c != EOF && is_id_char(c)) {
    free(b.data);
    lex_error("invalid character in a numeric literal");
  }
  unget_char(c);

  if (leading_zero &&
      !is_double)  // an Int cannot start with 0 followed by more digits (Double can, as in Scala)
  {
    free(b.data);
    lex_error("an Int literal cannot start with 0 followed by more digits");
  }

  Token t;
  if (is_double) {
    t = make_token(TOKEN_DOUBLE_LITERAL);
    t.value.d = strtod(b.data, NULL);
    if (isinf(t.value.d)) {
      free(b.data);
      lex_error("a Double literal is out of range");
    }
  } else {
    t = make_token(TOKEN_INT_LITERAL);
    t.value.i = strtoll(b.data, NULL, 10);
  }
  free(b.data);
  return t;
}

/* STRING LITERALS: single and multi-line lexing */

/**
 * @brief Wraps the buffer into a string token (the token takes over the buffer memory)
 * 
 * @param[in] b buffer with the string content
 * @param[in] start_line line where the literal starts
 * 
 * @return TOKEN_STRING_LITERAL
 */
static Token make_string_token(Buffer *b, int start_line) {
  Token t = make_token(TOKEN_STRING_LITERAL);  // base token
  t.line = start_line;                         // start line
  t.str = b->data;                             // move buffer data
  return t;
}

/**
 * @brief Reads a single-line string literal (opening quote already read)
 * 
 * Escape sequences are processed, a newline inside the string is an error
 * 
 * @param[in] in source file
 * @param[in] start_line line where the literal starts
 * 
 * @return TOKEN_STRING_LITERAL
 */
static Token read_single_line_string(FILE *in, int start_line) {
  Buffer b;
  buf_init(&b);  // Init char buffer

  while (1) {
    int c = next_char(in);

    if (c == '"')  // end of string
    {
      break;
    }

    if (c == EOF)  //unexpected EOF
    {
      free(b.data);
      lex_error("unterminated string literal");
    }

    if (c == '\n')  // newlines not allowed here
    {
      unget_char(c);
      free(b.data);
      lex_error("newline inside a single-line string literal");
    }

    if (c == '\\')  // handle escape sequences
    {
      int e = next_char(in);
      switch (e) {
        case '\\':
          buf_push(&b, '\\');
          break;
        case '"':
          buf_push(&b, '"');
          break;
        case 'n':
          buf_push(&b, '\n');
          break;
        case 'r':
          buf_push(&b, '\r');
          break;
        case 't':
          buf_push(&b, '\t');
          break;
        default:
          if (e == '\n') unget_char(e);
          free(b.data);
          lex_error("invalid escape sequence in a string literal");
      }
    } else  // regular character
    {
      buf_push(&b, (char)c);
    }
  }
  return make_string_token(&b, start_line);
}

/**
 * @brief Reads a multi-line string literal (opening triple quote already read)
 * 
 * The content is taken literally up to the closing triple quote
 * 
 * @param[in] in source file
 * @param[in] start_line line where the literal starts
 * 
 * @return TOKEN_STRING_LITERAL
 */
static Token read_multi_line_string(FILE *in, int start_line) {
  Buffer b;
  buf_init(&b);  // init char buffer

  while (1) {
    int c = next_char(in);

    if (c == EOF)  // unterminated multi-line literal
    {
      free(b.data);
      lex_error("unterminated multi-line string literal");
    }
    if (c == '"')  // potential quote sequence
    {
      int c2 = next_char(in);
      if (c2 == '"') {
        int c3 = next_char(in);
        if (c3 == '"') {
          int c4 = next_char(in);
          if (c4 == '"') {
            buf_push(&b, '"');
            unget_char(c4);
            unget_char('"');
            unget_char('"');
            continue;
          }
          unget_char(c4);
          break;  // closing triple quote found
        }
        // only two quotes inside text
        buf_push(&b, '"');
        buf_push(&b, '"');
        unget_char(c3);
        continue;
      }
      // only one quote inside text
      buf_push(&b, '"');
      unget_char(c2);
      continue;
    }
    buf_push(&b, (char)c);  // regular character
  }
  return make_string_token(&b, start_line);
}

/* INTERPOLATED STRING: s"..." and s"""...""" */

#define INTERP_MAX_DEPTH 16  // how many interpolated strings may be nested in '${ ... }'

/** @brief State of one interpolated string that is being read. */
typedef struct {
  int multiline; /**< 1 for s"""...""" (nothing is escaped), 0 for s"..." */
  int in_expr;   /**< 1 inside '${ ... }' (normal tokens are read), 0 in the text part */
} InterpContext;

static InterpContext
    interp_stack[INTERP_MAX_DEPTH];  // interpolated strings that are not closed yet
static int interp_depth = 0;         // number of them

/** @brief Starts a new interpolated string, its text part is read first */
static void interp_push(int multiline) {
  if (interp_depth >= INTERP_MAX_DEPTH) {
    lex_error("interpolated strings are nested too deeply");
  }
  interp_stack[interp_depth].multiline = multiline;
  interp_stack[interp_depth].in_expr = 0;
  interp_depth++;
}

/**
 * @brief Reads the start of an interpolated string ('s' is already read, the quote only peeked at)
 *
 * @param[in] in source file
 *
 * @return TOKEN_INTERP_BEGIN
 */
static Token read_interp_begin(FILE *in) {
  next_char(in);  // the opening quote
  int multiline = 0;

  int c1 = next_char(in);
  if (c1 == '"') {
    int c2 = next_char(in);
    if (c2 == '"')  // s"""
    {
      multiline = 1;
    } else  // s"" is an empty string, its closing quote is read again by the next call
    {
      unget_char(c2);
      unget_char(c1);
    }
  } else {
    unget_char(c1);
  }

  interp_push(multiline);
  return make_token(TOKEN_INTERP_BEGIN);
}

/**
 * @brief Reads the name after '$' ('$' and the first character of the name are already read)
 *
 * @param[in] in source file
 * @param[in] first first character of the name
 *
 * @return TOKEN_INTERP_VAR (name in str, freed by free_token)
 */
static Token read_interp_var(FILE *in, int first) {
  Buffer b;
  buf_init(&b);
  buf_push(&b, (char)first);

  int c = next_char(in);
  while (c != EOF && is_id_char(c)) {
    buf_push(&b, (char)c);
    c = next_char(in);
  }
  unget_char(c);

  // standalone '_' is not an identifier
  if (b.len == 1 && b.data[0] == '_') {
    free(b.data);
    lex_error("standalone '_' is not a valid identifier");
  }

  // a keyword is not an identifier, so it cannot be used after '$'
  if (keyword_type(b.data) != -1) {
    free(b.data);
    lex_error("a keyword cannot be used as a name after '$'");
  }

  Token t = make_token(TOKEN_INTERP_VAR);
  t.str = b.data;  // memory ownership is transferred to the token
  return t;
}

/** @brief Wraps the buffer into a text token of an interpolated string (the token takes over the buffer memory) */
static Token make_interp_text_token(Buffer *b, int start_line) {
  Token t = make_token(TOKEN_INTERP_TEXT);
  t.line = start_line;
  t.str = b->data;
  return t;
}

/**
 * @brief Reads the next piece of an interpolated string while its text part is being read
 *
 * The result is TOKEN_INTERP_TEXT (never empty), TOKEN_INTERP_VAR for '$name',
 * TOKEN_INTERP_EXPR_BEGIN for '${' or TOKEN_INTERP_END for the closing quote(s).
 * When a '$name', '${' or the closing quote(s) follow some text, the text is returned first
 * and they are read again by the next call.
 *
 * In s"..." the escape sequences are processed and a newline is an error,
 * in s"""...""" everything is taken literally. '$$' is one dollar sign in both.
 *
 * @param[in] in source file
 *
 * @return the matching token
 */
static Token read_interp_part(FILE *in) {
  InterpContext *ctx = &interp_stack[interp_depth - 1];
  int start_line = line_no;
  Buffer b;
  buf_init(&b);

  while (1) {
    int c = next_char(in);

    if (c == EOF) {
      free(b.data);
      lex_error("unterminated interpolated string literal");
    }

    if (c == '\n' && !ctx->multiline)  // newlines are allowed only in s"""..."""
    {
      unget_char(c);
      free(b.data);
      lex_error("newline inside a single-line interpolated string literal");
    }

    if (c == '"') {
      int quotes = 1;  // length of the closing delimiter
      if (ctx->multiline) {
        int c2 = next_char(in);
        if (c2 != '"')  // only one quote inside the text
        {
          buf_push(&b, '"');
          unget_char(c2);
          continue;
        }

        int c3 = next_char(in);
        if (c3 != '"')  // only two quotes inside the text
        {
          buf_push(&b, '"');
          buf_push(&b, '"');
          unget_char(c3);
          continue;
        }
        int c4 = next_char(in);
        if (c4 == '"') {
          buf_push(&b, '"');
          unget_char(c4);
          unget_char('"');
          unget_char('"');
          continue;
        }
        unget_char(c4);
        quotes = 3;
      }

      if (b.len > 0)  // return the text first, the closing quote(s) are read again
      {
        for (int i = 0; i < quotes; i++) {
          unget_char('"');
        }
        return make_interp_text_token(&b, start_line);
      }

      free(b.data);
      interp_depth--;  // the string is closed
      return make_token(TOKEN_INTERP_END);
    }

    if (c == '\\' && !ctx->multiline)  // escape sequences work only in s"..."
    {
      int e = next_char(in);
      switch (e) {
        case '\\':
          buf_push(&b, '\\');
          break;
        case '"':
          buf_push(&b, '"');
          break;
        case 'n':
          buf_push(&b, '\n');
          break;
        case 'r':
          buf_push(&b, '\r');
          break;
        case 't':
          buf_push(&b, '\t');
          break;
        default:
          if (e == '\n') unget_char(e);
          free(b.data);
          lex_error("invalid escape sequence in an interpolated string literal");
      }
      continue;
    }

    if (c == '$') {
      int n = next_char(in);

      if (n == '$')  // '$$' is one dollar sign
      {
        buf_push(&b, '$');
        continue;
      }

      if (n != '{' && !is_id_start(n)) {
        unget_char(n);
        free(b.data);
        lex_error("'$' in an interpolated string must be followed by a name, '{' or '$'");
      }

      if (b.len > 0)  // return the text first, '$' and what follows it are read again
      {
        unget_char(n);
        unget_char('$');
        return make_interp_text_token(&b, start_line);
      }

      free(b.data);
      if (n == '{')  // '${' starts an expression, a newline inside it is only whitespace
      {
        ctx->in_expr = 1;
        paren_depth++;
        return make_token(TOKEN_INTERP_EXPR_BEGIN);
      }
      return read_interp_var(in, n);
    }

    buf_push(&b, (char)c);  // regular character
  }
}

/* COMMENTS */
/** @brief Skips a line comment up to the newline (left for the caller) or EOF */
static void skip_line_comment(FILE *in) {
  int c = next_char(in);
  while (c != '\n' && c != EOF)  //read until EOF
  {
    c = next_char(in);
  }
  unget_char(c);  // leave new line for caller
}

/**
 * @brief Skips a (possibly nested) block comment, the opening mark is already read 
 * 
 * @param[in] in source file
 * 
 * @return 1 if the comment contains a newline, otherwise 0 
 */
static int skip_block_comment(FILE *in) {
  int depth = 1;        // nesting level tracker
  int had_newline = 0;  // newline flag
  int c = next_char(in);

  while (depth > 0) {
    if (c == EOF)  // unterminated block comment error
    {
      lex_error("unterminated block comment");
    }

    if (c == '\n')  // track newline inside comment
    {
      had_newline = 1;
    }

    if (c == '/')  // check for nested comment star '/*'
    {
      int n = next_char(in);
      if (n == '*') {
        depth++;  // increment depth
        c = next_char(in);
      } else {
        c = n;  // not nested, keep char
      }
      continue;
    }

    if (c == '*')  // check for close '*/'
    {
      int n = next_char(in);
      if (n == '/') {
        depth--;  // decrement depth
        if (depth == 0) {
          break;  // fully closed
        }
        c = next_char(in);
      } else {
        c = n;
      }
      continue;
    }
    c = next_char(in);  // read next char
  }
  return had_newline;
}

/**
 * @brief Checks that only whitespace follows a block comment that contains a newline
 *
 * Spaces, tabs and further block comments (with or without a newline) may follow, a '//' comment
 * is left for the caller to skip. The line end itself is left for the caller,
 * anything else is a lexical error
 *
 * @param[in] in source file
 * @param[in] err_msg text of the lexical error that is reported when something else follows
 */
static void expect_end_of_line(FILE *in, const char *err_msg) {
  while (1) {
    int c = next_char(in);
    while (c == ' ' || c == '\t')  // skip spaces and tabs
    {
      c = next_char(in);
    }
    if (c == '/') {
      int n = next_char(in);
      if (n == '/')  // a '//' comment may follow, the caller skips it
      {
        unget_char(n);
        unget_char(c);
        return;
      }
      if (n == '*')  // another block comment, it is whitespace too
      {
        skip_block_comment(in);
        continue;
      }
      unget_char(n);
    }
    if (c != '\n' && c != EOF)  // non-whitespace error
    {
      lex_error(err_msg);
    }
    unget_char(c);  // leave newline for caller
    return;
  }
}

/* INDENTATION */

/**
 * @brief Reads the leading whitespace of a physical line and counts the spaces
 * 
 * A tab is only remembered in has_tab (it is an error on a non-empty line).
 * The first character after the whitespace is left in the input.
 * 
 * @param[in] in source file
 * @param[out] has_tab set to 1 if the whitespace contains a tab, otherwise 0
 *
 * @return number of leading spaces
 */
static int measure_leading_whitespace(FILE *in, int *has_tab) {
  int spaces = 0;
  *has_tab = 0;

  int c = next_char(in);
  while (c == ' ' || c == '\t') {
    if (c == ' ') {
      spaces++;
    } else {
      *has_tab = 1;
    }
    c = next_char(in);
  }
  unget_char(c);  // the first character after the indentation is not ours
  return spaces;
}

/**
 * @brief Measures the leading spaces of a new physical line
 *
 * @param[in] in source file
 */
static void measure_indentation(FILE *in) {
  at_line_start = 0;
  line_pending = 1;
  line_indent = measure_leading_whitespace(in, &line_has_tab);
}

/** @brief Creates the stack of indentation levels (level 0 = no block is always at the bottom) */
static void indent_init(void) {
  indent_cap = 16;
  indent_stack = malloc((size_t)indent_cap * sizeof(int));
  if (indent_stack == NULL) {
    internal_error();
  }
  indent_stack[0] = 0;
  indent_top = 0;
}

/**
 * @brief Pushes a new indentation level, the stack grows when it is full
 *
 * @param[in] level number of leading spaces of the new block 
 */
static void indent_push(int level) {
  if (indent_top + 1 >= indent_cap) {
    int new_cap = indent_cap * 2;
    int *tmp = realloc(indent_stack, (size_t)new_cap * sizeof(int));
    if (tmp == NULL) {
      free(indent_stack);
      internal_error();
    }
    indent_stack = tmp;
    indent_cap = new_cap;
  }
  indent_top++;
  indent_stack[indent_top] = level;
}

/**
 * @brief Inside brackets: measures the leading spaces of a continuation line
 * 
 * The line must be indented more than the start of the logical line
 * This is checked at its first token (empty and comment-only lines are ignored)
 * 
 * @param[in] in source file
 */
static void measure_continuation(FILE *in) {
  cont_pending = 1;
  cont_indent = measure_leading_whitespace(in, &cont_has_tab);
}

/**
 * @brief Compares the indentation of the current line with the stack of open blocks
 * 
 * @param[out] type TOKEN_INDENT or TOKEN_DEDENT (further DEDENTs are stored in pending_dedent),
 *                  set only when the indentation changes
 *
 * @return 1 if the indentation changes, 0 otherwise
 */
static int indentation_changes(TokenType *type) {
  if (line_has_tab) {
    lex_error("tab character in the indentation");
  }

  if (line_indent > indent_stack[indent_top])  // deeper -> a new block starts
  {
    indent_push(line_indent);
    *type = TOKEN_INDENT;
    return 1;
  }

  if (line_indent < indent_stack[indent_top])  // shallower -> close blocks until the level matches
  {
    int closed = 0;
    while (indent_top > 0 && indent_stack[indent_top] > line_indent) {
      indent_top--;
      closed++;
    }

    if (indent_stack[indent_top] != line_indent)  // there is no block with this indentation
    {
      lex_error("inconsistent indentation");
    }
    pending_dedent = closed - 1;  // the first DEDENT is returned right now
    *type = TOKEN_DEDENT;
    return 1;
  }
  return 0;
}

/* TOKEN SCANNING */

/**
 * @brief Tells whether a logical line (an expression) may end after a token of this type
 *
 * Used by EOL_EXPR: after an operand or ')' the line end is returned,
 * after anything else (e.g. an operator) the expression is unfinished and cannot continue
 * on the next line (syntax error).
 *
 * @param[in] t type of the last returned token
 *
 * @return 1 if the line may end here, 0 otherwise
 */
static int can_end_expression(TokenType t) {
  switch (t) {
    case TOKEN_IDENTIFIER:
    case TOKEN_INT_LITERAL:
    case TOKEN_DOUBLE_LITERAL:
    case TOKEN_STRING_LITERAL:
    case TOKEN_KW_TRUE:
    case TOKEN_KW_FALSE:
    case TOKEN_RPAR:
    case TOKEN_INTERP_END:
    case TOKEN_KW_RETURN:  // a bare 'return' returns () (spec 2.3), so the line may end after it
      return 1;
    default:
      return 0;
  }
}

/**
 * @brief Reads the next token, line ends and indentation are handled according to the EOL rule
 * 
 * @param[in] input source file
 * @param[in] rule how a line end is treated at the current position (see EOLRule)
 * 
 * @return next token (including EOL, INDENT and DEDENT) 
 */
static Token scan_token(FILE *input, EOLRule rule) {
  int c;  // int, not char: must also fit EOF (-1)

  if (indent_stack == NULL) {
    indent_init();
  }

  if (pending_dedent > 0)  // DEDENTs of the previous line that have not been returned yet
  {
    pending_dedent--;
    return make_token(TOKEN_DEDENT);
  }

  // the text part of an interpolated string is not split into normal tokens
  if (interp_depth > 0 && !interp_stack[interp_depth - 1].in_expr) {
    return read_interp_part(input);
  }

  // skip whitespace, comments and empty lines; line ends follow the EOL rule
  while (1) {
    if (at_line_start) {
      measure_indentation(input);
    }

    c = next_char(input);

    if (c == ' ' || c == '\t') {
      continue;
    }

    // the last logical line may end with EOF instead of a newline (LF or EOF)
    int virtual_end = (c == EOF && line_has_token && paren_depth == 0);

    if (c == '\n' || virtual_end) {
      if (paren_depth > 0)  // inside brackets a newline is only whitespace
      {
        newline_since_token = 1;
        measure_continuation(input);
        continue;
      }

      int had_token = line_has_token;
      line_has_token = 0;
      line_pending = 0;
      at_line_start = 1;

      if (!had_token)  // an empty line is never a line end
      {
        continue;
      }

      // end of a non-empty logical line
      int eol_line =
          virtual_end ? line_no : line_no - 1;  // a real newline has already been counted
      EOLRule eff = rule;  // how this line end is treated (EOL_EXPR decides by the last token)
      if (rule == EOL_EXPR) {
        if (!can_end_expression(last_token)) {
          syntax_error_at(eol_line, "an unfinished expression cannot continue on the next line");
        }
        eff = EOL_REQUIRED;  // only the line end is returned, other tokens pass (see read_token())
      } else if (rule ==
                 EOL_BODY) {  // only the line end is returned, other tokens pass (see read_token())
        eff = EOL_REQUIRED;   // the line end after '=' is always returned (last token is '=')
      }

      if (eff == EOL_FORBIDDEN)  // line end not allowed here
      {
        syntax_error_at(eol_line, "end of line is not allowed here");
      }

      if (eff == EOL_REQUIRED)  // line end required, return it
      {
        Token eol = make_token(TOKEN_EOL);
        eol.line = eol_line;
        return eol;
      }
      continue;  // EOL_OPTIONAL: skipped like whitespace
    }

    if (c == EOF) {
      if (interp_depth > 0)  // the file ended inside an interpolated string, e.g. in '${ ... }'
      {
        lex_error("unterminated interpolated string literal");
      }

      if (indent_top > 0)  // close all blocks that are still open
      {
        pending_dedent = indent_top - 1;
        indent_top = 0;
        return make_token(TOKEN_DEDENT);
      }
      return make_token(TOKEN_EOF);
    }

    if (c == '/') {
      int n = peek_char(input);
      if (n == '/')  // line comment, the newline after it is handled above
      {
        next_char(input);
        skip_line_comment(input);
        continue;
      }

      if (n == '*')  // block comment
      {
        next_char(input);
        if (skip_block_comment(input))  // it contains a newline -> acts as the end of a line
        {
          // nothing but whitespace may follow, the newline itself is handled above
          expect_end_of_line(
              input,
              "a block comment containing a newline must be followed by the end of the line");
        }
        continue;
      }
    }

    // c is the first character of a real token
    if (cont_pending)  // a continuation line inside brackets
    {
      cont_pending = 0;
      if (cont_has_tab) {
        lex_error("tab character in the indentation");
      }
      // it must be indented more than the logical line (also a line with only ')')
      if (cont_indent <= line_indent) {
        lex_error(
            "a line continued inside brackets must be indented more than the start of the logical "
            "line");
      }
    }

    // the indentation of the line decides on the INDENT / DEDENT
    if (line_pending) {
      line_pending = 0;
      TokenType change;
      if (indentation_changes(&change)) {
        unget_char(c);  // the token itself is read by the next call
        return make_token(change);
      }
    }
    break;
  }

  // 's' directly followed by a quote starts an interpolated string: s"..." or s"""..."""
  if (c == 's' && peek_char(input) == '"') {
    return read_interp_begin(input);
  }

  if (is_id_start(c)) {
    return read_word(input, c);
  }

  // number starting with a digit: give the digit back, read_number reads the whole lexeme
  if (is_digit(c)) {
    unget_char(c);
    return read_number(input);
  }

  switch (c) {
    case '@':
      return read_at_main(input);

    // string literals dispatch: "", "...", or """..."""
    case '"': {
      int start_line = line_no;
      int c1 = next_char(input);
      if (c1 == '"')  // potential multi-line or empty string
      {
        int c2 = next_char(input);
        if (c2 == '"')  // triple quote: """..."""
        {
          return read_multi_line_string(input, start_line);
        }
        // two quotes only: "" (empty string)
        unget_char(c2);
        Buffer b;
        buf_init(&b);
        return make_string_token(&b, start_line);
      }
      // single quote followed by something else "..."
      unget_char(c1);
      return read_single_line_string(input, start_line);
    }

    // single-character tokens
    case '(':
      paren_depth++;
      return make_token(TOKEN_LPAR);
    case ')':
      // a trailing comma is allowed only if a line end stands between it and the bracket
      if (last_token == TOKEN_COMMA && !newline_since_token) {
        syntax_error("a comma before ')' must be followed by a line end");
      }
      if (paren_depth > 0) {
        paren_depth--;
      }
      return make_token(TOKEN_RPAR);
    case ',':
      return make_token(TOKEN_COMMA);
    case ':':
      return make_token(TOKEN_COLON);
    case ';':
      return make_token(TOKEN_SEMICOLON);
    // '.' is either the start of a number (.5) or TOKEN_DOT
    case '.':
      if (is_digit(peek_char(input))) {
        unget_char('.');
        return read_number(input);
      }
      return make_token(TOKEN_DOT);
    case '+':
      return make_token(TOKEN_PLUS);
    case '-':
      return make_token(TOKEN_MINUS);
    case '*':
      return make_token(TOKEN_MUL);

    // comments are skipped above, a '/' that gets here is division
    case '/':
      return make_token(TOKEN_DIV);

    // operators that can be followed by '='
    case '=':
      return read_op_with_optional_eq(input, TOKEN_ASSIGN, TOKEN_EQ);

    // '<=', '<-' (CONTROL) or just '<'
    case '<': {
      int next = next_char(input);
      if (next == '=') {
        return make_token(TOKEN_LE);
      }
      if (next == '-') {
        return make_token(TOKEN_LARROW);
      }
      unget_char(next);
      return make_token(TOKEN_LT);
    }
    case '>':
      return read_op_with_optional_eq(input, TOKEN_GT, TOKEN_GE);

    // '!=' or '!' (BOOLTHEN)
    case '!':
      return read_op_with_optional_eq(input, TOKEN_NOT, TOKEN_NEQ);

    // '&&' (BOOLTHEN), a single '&' is not valid token
    case '&': {
      if (next_char(input) == '&') {
        return make_token(TOKEN_AND);
      }
      lex_error("a single '&' is not valid, expected '&&'");
      break;
    }

    // '||' (BOOLTHEN), a single '|' is not a valid token
    case '|': {
      if (next_char(input) == '|') {
        return make_token(TOKEN_OR);
      }
      lex_error("a single '|' is not valid, expected '||'");
      break;
    }

    // '}' closes '${ ... }' in an interpolated string, its text part continues after it
    case '}':
      if (interp_depth > 0 && interp_stack[interp_depth - 1].in_expr) {
        interp_stack[interp_depth - 1].in_expr = 0;
        if (paren_depth > 0) {
          paren_depth--;
        }
        return make_token(TOKEN_INTERP_EXPR_END);
      }
      lex_error("'}' without a matching '${'");
      break;

    // anything else is not a token of the implemented language -> lexical error
    default: {
      char msg[64];
      snprintf(msg, sizeof msg, "unknown character (ASCII code %d)", c);
      lex_error(msg);
    }
  }
  // never reached (lex_error exits), but the function must return a value
  return make_token(TOKEN_EOF);
}

/* PUBLIC INTERFACE */

#define PEEK_MAX 2
static Token peek_buf[PEEK_MAX];      // tokens read ahead, [0] is returned by get_token() next
static EOLRule peek_rules[PEEK_MAX];  // EOL rule each token was read with
static int peek_count = 0;            // number of tokens in peek_buf

/**
 * @brief Reads the next token from the source file and updates the scanner state
 *
 * get_token(), peek_token() and peek_next_token() read tokens only through this function.
 *
 * @param[in] input source file opened for reading
 * @param[in] rule how a line end is treated at the current position (see EOLRule)
 *
 * @return next token
 */
static Token read_token(FILE *input, EOLRule rule) {
  Token t = scan_token(input, rule);

  if (rule == EOL_REQUIRED && t.type != TOKEN_EOL)  // the parser demanded a line end
  {
    free_token(&t);
    syntax_error_at(t.line, "end of line expected");  // t.line is still valid after free_token()
  }

  // remember the last token
  if (t.type != TOKEN_EOL && t.type != TOKEN_INDENT && t.type != TOKEN_DEDENT &&
      t.type != TOKEN_EOF) {
    line_has_token = 1;
    last_token = t.type;
    newline_since_token = 0;
  }
  return t;
}

/**
 * @brief Checks that a read uses a rule compatible with the pending token at position idx
 *        of the peek queue
 *
 * The rule must match the one the token was read with, otherwise it is a caller bug
 * (ERR_INTERNAL, 99). Exceptions:
 * - a token read with EOL_EXPR: TOKEN_EOL may be read with EOL_REQUIRED, any other token may be
 *   read with any rule except EOL_REQUIRED (syntax error, exit code 2),
 * - a token read with EOL_BODY: TOKEN_EOL (the body is a block) may be read with EOL_REQUIRED,
 *   any other token (one-line body) may be read with any rule except EOL_REQUIRED
 *   (syntax error, exit code 2).
 *
 * @param[in] idx index into the peek queue (0 or 1)
 * @param[in] rule rule of the current call
 */
static void check_peek_rule_at(int idx, EOLRule rule) {
  EOLRule saved_rule = peek_rules[idx];
  const Token *saved_tok = &peek_buf[idx];

  if (rule == saved_rule) {
    return;
  }

  if (saved_rule == EOL_EXPR || saved_rule == EOL_BODY) {
    if (saved_tok->type == TOKEN_EOL) {
      if (rule == EOL_REQUIRED) {
        return;  // the line end was already returned, which is what EOL_REQUIRED wants
      }
    } else {
      if (rule == EOL_REQUIRED) {
        syntax_error_at(saved_tok->line, "end of line expected");
      }
      return;  // other tokens pass with any other rule
    }
  }

  internal_error_msg(
      "get_token()/peek_token() called with a different EOL rule than the pending peek_token()");
}

/** @brief Returns a copy of the string in newly allocated memory */
static char *copy_string(const char *s) {
  size_t len = strlen(s);
  char *copy = malloc(len + 1);
  if (copy == NULL) {
    internal_error();
  }
  memcpy(copy, s, len + 1);
  return copy;
}

/** @brief Returns a copy of the token with its own copy of the string */
static Token clone_token(Token t) {
  if (t.str != NULL) {
    t.str = copy_string(t.str);
  }
  return t;
}

/**
 * @brief Returns the next token from the source file
 * 
 * Exits with ERR_LEXICAL (1) on a lexical error, ERR_SYNTAX (2) on a syntax error.
 * 
 * @param[in] input source file opened for reading
 * @param[in] rule how a line end is treated at the current position (see EOLRule)
 * 
 * @return next token (TOKEN_EOF at the end of the file), free it with free_token();
 *          a token already read by peek_token() is returned first
 */
Token get_token(FILE *input, EOLRule rule) {
  if (peek_count > 0)  // the token was already read by peek_token()
  {
    check_peek_rule_at(0, rule);  // the line end was handled when the token was read
    Token t = peek_buf[0];        // the caller takes over its string
    peek_count--;
    if (peek_count > 0) {
      peek_buf[0] = peek_buf[1];  // shift the queue
      peek_rules[0] = peek_rules[1];
    }
    return t;
  }
  return read_token(input, rule);
}

/**
 * @brief Returns the next token without consuming it
 *
 * The following get_token() returns the same token (so does another peek_token()).
 * Both calls must use the same rule, because the line end is handled when the token is read.
 * The token is read from the file by this call, so a lexical or syntax error is reported here.
 *
 * @param[in] input source file opened for reading
 * @param[in] rule how a line end is treated at the current position (see EOLRule)
 *
 * @return copy of the next token, free it with free_token()
 */
Token peek_token(FILE *input, EOLRule rule) {
  if (peek_count > 0) {
    check_peek_rule_at(0, rule);
  } else {
    peek_buf[0] = read_token(input, rule);
    peek_rules[0] = rule;
    peek_count = 1;
  }

  // the caller frees the copy, the original stays for get_token()
  return clone_token(peek_buf[0]);
}

/**
 * @brief Returns the token after the one returned by peek_token(), without consuming anything
 *
 * Must be preceded by peek_token(), otherwise it is a caller bug (ERR_INTERNAL, 99).
 * The line end after the first token is handled when this token is read, so the rule must fit
 * the position (e.g. EOL_EXPR after an operand). The later get_token() of this token must use
 * a compatible rule (see check_peek_rule_at()). A lexical or syntax error is reported here.
 *
 * @param[in] input source file opened for reading
 * @param[in] rule how a line end is treated at the current position (see EOLRule)
 *
 * @return copy of the second next token, free it with free_token()
 */
Token peek_next_token(FILE *input, EOLRule rule) {
  if (peek_count == 0) {
    internal_error_msg("peek_next_token() called without a preceding peek_token()");
  }
  if (peek_count == 1) {
    peek_buf[1] = read_token(input, rule);
    peek_rules[1] = rule;
    peek_count = 2;
  } else {
    check_peek_rule_at(1, rule);
  }
  return clone_token(peek_buf[1]);
}

/**
 * @brief Frees the string held by the token (identifiers, strings, interpolation parts)
 * 
 * Safe for tokens without a string and for repeated calls on the same token
 * 
 * @param[in,out] token token to be freed, its str is set to NULL
 */
void free_token(Token *token) {
  free(token->str);
  token->str = NULL;
}

/** @brief Resets the scanner state (used only by unit tests). */
void scanner_reset(void) {
  line_no = 1;
  pushback_count = 0;
  free(indent_stack);
  indent_stack = NULL;
  indent_cap = 0;
  indent_top = 0;
  pending_dedent = 0;
  at_line_start = 1;
  line_pending = 0;
  line_indent = 0;
  line_has_tab = 0;
  line_has_token = 0;
  paren_depth = 0;
  cont_pending = 0;
  cont_indent = 0;
  cont_has_tab = 0;
  newline_since_token = 0;
  last_token = TOKEN_EOF;
  interp_depth = 0;
  for (int i = 0; i < peek_count; i++) {
    free_token(&peek_buf[i]);
  }
  peek_count = 0;
}
