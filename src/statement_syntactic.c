/**
 * IFJ26
 * @file statement_syntactic.c
 *
 * @brief recursive descent (LL) parser, one static function per nonterminal of the LL grammar
 * @author Johana Zatloukalova (xzatloj00)
 *
 * Rule numbers in the comments refer to LL_gramatika_IFJ26 (rules 1-58, basic language only).
 *
 * How the next token is read (EOLRule, see scanner.h):
 *  - EOL_EXPR is the default, a line end after an operand or ')' is returned as TOKEN_EOL,
 *  - EOL_REQUIRED after '*' of the import (the line must end there),
 *  - EOL_OPTIONAL after '@main' (eol_opt) and after '=', then, else, do. A block starts on the
 *    next line, so the scanner skips the line end and returns TOKEN_INDENT directly
 *    (the EOL in 'block -> EOL INDENT ...' is the skipped line end).
 */

#include "statement_syntactic.h"

#include <stdbool.h>
#include <stdlib.h>
#include <string.h>

#include "ast.h"
#include "scanner.h"

/** @brief State of the parser. */
typedef struct Parser {
  FILE *input;  /**< source file */
  EOLRule rule; /**< EOL rule for reading the next token (set by the previous terminal) */
} Parser;

/** @brief Returns the error code of a call if it is not ERR_OK. */
#define TRY(call)                 \
  do {                            \
    ErrorCode try_error = (call); \
    if (try_error != ERR_OK) {    \
      return try_error;           \
    }                             \
  } while (0)

/* HELPERS */

/** @brief Prints a syntax error to stderr and returns ERR_SYNTAX. */
static ErrorCode syntax_error(int line, const char *msg) {
  fprintf(stderr, "Syntax error on line %d: %s\n", line, msg);
  return ERR_SYNTAX;
}

/**
 * @brief Consumes the next token.
 *
 * @param[in,out] p parser
 * @param[in] next_rule EOL rule for the token after it
 *
 * @return the token, free it with free_token()
 */
static Token take(Parser *p, EOLRule next_rule) {
  Token t = get_token(p->input, p->rule);
  p->rule = next_rule;
  return t;
}

/**
 * @brief Consumes the next token, it must have the given type.
 *
 * @param[in,out] p parser
 * @param[in] type expected type
 * @param[in] next_rule EOL rule for the token after it
 * @param[in] msg error message for a different token
 * @param[out] out the token (free it with free_token()), NULL if it is not needed
 *
 * @return ERR_OK, ERR_SYNTAX if the token has a different type
 */
static ErrorCode expect(Parser *p, TokenType type, EOLRule next_rule, const char *msg, Token *out) {
  Token t = take(p, next_rule);
  if (t.type != type) {
    int line = t.line;
    free_token(&t);
    return syntax_error(line, msg);
  }
  if (out != NULL) {
    *out = t;
  } else {
    free_token(&t);
  }
  return ERR_OK;
}

/** @brief Type of the next token, the token stays in the scanner. */
static TokenType peek_type(Parser *p) {
  Token t = peek_token(p->input, p->rule);
  TokenType type = t.type;
  free_token(&t);
  return type;
}

/* FORWARD DECLARATIONS */

static ErrorCode parse_block(Parser *p, Block **out);
static ErrorCode parse_stmt_list(Parser *p, Block *block);
static ErrorCode parse_rhs(Parser *p, ExprNode **out);

/* HELPER RULES */

/** @brief prolog -> KW_IMPORT IDENTIFIER("ifj26") DOT MUL^R EOL (rule 2) */
static ErrorCode parse_prolog(Parser *p) {
  Token id;
  TRY(expect(p, TOKEN_KW_IMPORT, EOL_EXPR, "the program must start with 'import ifj26.*'", NULL));
  TRY(expect(p, TOKEN_IDENTIFIER, EOL_EXPR, "'ifj26' expected after 'import'", &id));
  bool is_ifj26 = (strcmp(id.str, "ifj26") == 0);
  int line = id.line;
  free_token(&id);
  if (!is_ifj26) {
    return syntax_error(line, "'ifj26' expected after 'import'");
  }
  TRY(expect(p, TOKEN_DOT, EOL_EXPR, "'.' expected", NULL));
  TRY(expect(p, TOKEN_MUL, EOL_REQUIRED, "'*' expected", NULL));  // the next token must be EOL
  return expect(p, TOKEN_EOL, EOL_EXPR, "end of line expected", NULL);
}

/** @brief type -> Int | Double | String | Unit (rules 19-22) */
static ErrorCode parse_type(Parser *p, DataType *out) {
  Token t = take(p, EOL_EXPR);
  TokenType type = t.type;
  int line = t.line;
  free_token(&t);
  switch (type) {
    case TOKEN_KW_INT:
      *out = TYPE_INT;
      return ERR_OK;
    case TOKEN_KW_DOUBLE:
      *out = TYPE_DOUBLE;
      return ERR_OK;
    case TOKEN_KW_STRING:
      *out = TYPE_STRING;
      return ERR_OK;
    case TOKEN_KW_UNIT:
      *out = TYPE_UNIT;
      return ERR_OK;
    default:
      return syntax_error(line, "type expected (Int, Double, String or Unit)");
  }
}

/**
 * @brief params -> param param_list | eps (rules 10, 11)
 *        param_list -> COMMA param_tail | eps (rules 12, 13)
 *        param_tail -> param param_list | eps (rules 14, 15)
 *        param -> IDENTIFIER COLON type (rule 16)
 */
static ErrorCode parse_params(Parser *p, ParamList *list) {
  if (peek_type(p) != TOKEN_IDENTIFIER) {  // rule 11
    return ERR_OK;
  }

  for (;;) {
    Token name;
    DataType type;
    TRY(expect(p, TOKEN_IDENTIFIER, EOL_EXPR, "parameter name expected", &name));  // rules 10, 14, 16
    ErrorCode err = expect(p, TOKEN_COLON, EOL_EXPR, "':' expected after the parameter name", NULL);
    if (err == ERR_OK) {
      err = parse_type(p, &type);
    }
    if (err == ERR_OK) {
      err = ast_paramlist_add(list, name.str, type);  // the name is copied
    }
    free_token(&name);
    TRY(err);

    if (peek_type(p) != TOKEN_COMMA) {  // rule 13
      return ERR_OK;
    }
    TRY(expect(p, TOKEN_COMMA, EOL_EXPR, "',' expected", NULL));  // rule 12
    if (peek_type(p) != TOKEN_IDENTIFIER) {                       // rule 15: a comma before ')'
      return ERR_OK;
    }
  }
}

/** @brief ret_type_opt -> COLON type | eps (rules 17, 18); TYPE_UNKNOWN if it is not written */
static ErrorCode parse_ret_type(Parser *p, DataType *out) {
  *out = TYPE_UNKNOWN;
  if (peek_type(p) != TOKEN_COLON) {  // rule 18
    return ERR_OK;
  }
  TRY(expect(p, TOKEN_COLON, EOL_EXPR, "':' expected", NULL));
  return parse_type(p, out);
}

/**
 * @brief func_body -> block | rhs
 *
 * If the next token is TOKEN_INDENT, parses an indented block.
 * Otherwise parses an expression (rhs) and wraps it in a single-statement
 * STMT_EXPR block. The next token is read with EOL_OPTIONAL (set by '='), so the line end
 * of a block is skipped and INDENT follows.
 *
 * @param[in,out] p parser
 * @param[out] out parsed function body
 *
 * @return ERR_OK, ERR_SYNTAX or ERR_INTERNAL
 */
static ErrorCode parse_func_body(Parser *p, Block **out) {
  if (out == NULL) {
    return ERR_INTERNAL;
  }

  *out = NULL;

  if (peek_type(p) == TOKEN_INDENT) {  // block
    return parse_block(p, out);
  }

  // rhs
  ExprNode *expr = NULL;
  ErrorCode err = parse_rhs(p, &expr);

  if (err != ERR_OK) {
    return err;
  }

  if (expr == NULL) {
    return ERR_INTERNAL;
  }

  int line = expr->line;

  Block *block = NULL;
  err = ast_block_create(&block);

  if (err != ERR_OK) {
    ast_expr_destroy(expr);
    return err;
  }

  StmtNode *stmt = NULL;
  err = ast_stmt_create_expr(expr, line, &stmt);

  if (err != ERR_OK) {
    ast_expr_destroy(expr);
    ast_block_destroy(block);
    return err;
  }

  // The statement now owns the expression.
  expr = NULL;

  err = ast_block_add(block, stmt);

  if (err != ERR_OK) {
    ast_stmt_destroy(stmt);
    ast_block_destroy(block);
    return err;
  }

  // The block now owns the statement.
  stmt = NULL;

  *out = block;
  return ERR_OK;
}

/* BLOCK AND STATEMENT RULES */

/** @brief block -> EOL INDENT stmt_list DEDENT (rule 25), the EOL is skipped by the scanner */
static ErrorCode parse_block(Parser *p, Block **out) {
  *out = NULL;
  TRY(expect(p, TOKEN_INDENT, EOL_EXPR, "an indented block is expected", NULL));

  Block *block = NULL;
  TRY(ast_block_create(&block));

  ErrorCode err = parse_stmt_list(p, block);
  if (err == ERR_OK) {
    err = expect(p, TOKEN_DEDENT, EOL_EXPR, "end of the block expected", NULL);
  }
  if (err != ERR_OK) {
    ast_block_destroy(block);  // frees the statements parsed so far
    return err;
  }
  *out = block;
  return ERR_OK;
}

/** @brief stmt_list -> line line_list (rule 26) */
static ErrorCode parse_stmt_list(Parser *p, Block *block) {
  // implementation of parse_stmt_list goes here
  (void)p;
  (void)block;
  return ERR_OK;
}

/* PROGRAM RULES */

/**
 * @brief func_def -> main_opt KW_DEF IDENTIFIER LPAR params RPAR ret_type_opt ASSIGN func_body
 *        (rules 5-9)
 *
 * The parameter list and the body are built first and handed over to the function when it is
 * created, so each part is freed on its own if something fails.
 *
 * @param[in,out] p parser
 * @param[in,out] program the function is added to it
 *
 * @return ERR_OK, ERR_SYNTAX, ERR_INTERNAL
 */
static ErrorCode parse_func_def(Parser *p, Program *program) {
  bool is_main = false;
  if (peek_type(p) == TOKEN_AT_MAIN) {  // rule 6, eol_opt (rules 8, 9) is skipped by the scanner
    Token at_main = take(p, EOL_OPTIONAL);
    free_token(&at_main);
    is_main = true;
  }  // rule 7: eps

  Token def;
  TRY(expect(p, TOKEN_KW_DEF, EOL_EXPR, "'def' expected", &def));
  int line = def.line;
  free_token(&def);

  Token name;
  TRY(expect(p, TOKEN_IDENTIFIER, EOL_EXPR, "function name expected", &name));

  ParamList list;
  memset(&list, 0, sizeof list);
  ParamList *lists = NULL;
  int list_count = 0;
  int list_capacity = 0;
  DataType return_type = TYPE_UNKNOWN;
  Block *body = NULL;
  FuncDef *func = NULL;

  ErrorCode err = expect(p, TOKEN_LPAR, EOL_EXPR, "'(' expected", NULL);
  if (err == ERR_OK) {
    err = parse_params(p, &list);
  }
  if (err == ERR_OK) {
    err = expect(p, TOKEN_RPAR, EOL_EXPR, "')' expected", NULL);
  }
  if (err == ERR_OK) {
    err = ast_paramlists_add(&lists, &list_capacity, &list_count, list);  // takes over the list
    if (err == ERR_OK) {
      memset(&list, 0, sizeof list);
    }
  }
  ast_paramlist_destroy(&list);  // empty if the list was handed over
  if (err == ERR_OK) {
    err = parse_ret_type(p, &return_type);
  }
  if (err == ERR_OK) {
    err = expect(p, TOKEN_ASSIGN, EOL_OPTIONAL, "'=' expected", NULL);
  }
  if (err == ERR_OK) {
    err = parse_func_body(p, &body);
  }
  if (err == ERR_OK) {
    err = ast_func_create(name.str, is_main, NULL, lists, list_count, return_type, body, line,
                          &func);
  }

  if (err == ERR_OK) {
    err = ast_program_add_func(program, func);
    if (err != ERR_OK) {
      ast_func_destroy(func);  // frees the name, the parameter list and the body
    }
  } else {
    ast_paramlists_destroy(lists, list_count);
    ast_block_destroy(body);
  }
  free_token(&name);
  return err;
}

/** @brief prog -> prolog func_list EOF (rule 1), fills the program */
static ErrorCode parse_program(Parser *p, Program *program) {
  TRY(parse_prolog(p));

  // func_list -> func_def func_list | eps (rules 3, 4)
  for (;;) {
    TokenType type = peek_type(p);
    if (type != TOKEN_KW_DEF && type != TOKEN_AT_MAIN) {  // rule 4: eps
      break;
    }
    TRY(parse_func_def(p, program));  // rule 3
  }

  return expect(p, TOKEN_EOF, EOL_EXPR, "'def' or '@main' expected", NULL);
}

ErrorCode llparser_parse(FILE *input, Program **program) {
  *program = NULL;

  Parser parser;
  parser.input = input;
  parser.rule = EOL_EXPR;

  Program *result;
  TRY(ast_program_create(&result));

  ErrorCode err = parse_program(&parser, result);
  if (err != ERR_OK) {
    ast_program_destroy(result);  // the partly built AST is freed here
    return err;
  }
  *program = result;
  return ERR_OK;
}
