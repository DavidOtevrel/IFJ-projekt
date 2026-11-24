/**
 * IFJ26
 * @file statement_syntactic.c
 *
 * @brief recursive descent (LL) parser, one static function per nonterminal of the LL grammar
 * @author Johana Zatloukalova (xzatloj00)
 *
 * Rule numbers in the comments refer to LL_gramatika_IFJ26.
 * The mark after a terminal (^B, ^O, ^R) says how the NEXT token is read:
 *  ^B = EOL_OPTIONAL + check that a body on the next line is indented (check_body_start),
 *  ^O = EOL_OPTIONAL, ^R = EOL_REQUIRED, no mark = EOL_EXPR.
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
 * @param[in] next_rule EOL rule for the token after it (the mark of the terminal in the grammar)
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

/**
 * @brief Check of an empty block (^B), called after '=', then, else, do, for and ')' of extension.
 *
 * The line end after the terminal is optional. If the next token is on a later line than the
 * terminal, it must be INDENT (a block), otherwise the block would be empty.
 *
 * @param[in] p parser (the next token is peeked with EOL_OPTIONAL)
 * @param[in] open_line line of the terminal
 *
 * @return ERR_OK, ERR_SYNTAX for an empty block
 */
static ErrorCode check_block_start(Parser *p, int open_line) {
  Token t = peek_token(p->input, p->rule);
  TokenType type = t.type;
  int line = t.line;
  free_token(&t);
  if (line > open_line && type != TOKEN_INDENT) {
    return syntax_error(line, "an indented block is expected, the body must not be empty");
  }
  return ERR_OK;
}

/** @brief Frees an array of parameter lists, NULL is allowed. */
static void free_param_lists(ParamList *lists, int count) {
  if (lists == NULL) {
    return;
  }
  for (int i = 0; i < count; i++) {
    ast_paramlist_destroy(&lists[i]);
  }
  free(lists);
}

/* RULES */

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
  TRY(expect(p, TOKEN_MUL, EOL_REQUIRED, "'*' expected", NULL));  // ^R: the next token must be EOL
  return expect(p, TOKEN_EOL, EOL_EXPR, "end of line expected", NULL);
}

/** @brief type -> KW_INT | KW_DOUBLE | KW_STRING | KW_UNIT | KW_BOOLEAN (rules 24-28) */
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
    case TOKEN_KW_BOOLEAN:
      *out = TYPE_BOOLEAN;
      return ERR_OK;
    default:
      return syntax_error(line, "type expected (Int, Double, String, Unit or Boolean)");
  }
}

/** @brief params: IDENTIFIER COLON type {COMMA IDENTIFIER COLON type} [COMMA] (rules 18-23) */
static ErrorCode parse_params(Parser *p, ParamList *list) {
  while (peek_type(p) == TOKEN_IDENTIFIER) {
    Token name;
    DataType type;
    TRY(expect(p, TOKEN_IDENTIFIER, EOL_EXPR, "parameter name expected", &name));
    ErrorCode err = expect(p, TOKEN_COLON, EOL_EXPR, "':' expected after the parameter name", NULL);
    if (err == ERR_OK) {
      err = parse_type(p, &type);
    }
    if (err == ERR_OK) {
      err = ast_paramlist_add(list, name.str, type);  // the name is copied
    }
    free_token(&name);
    TRY(err);

    if (peek_type(p) != TOKEN_COMMA) {  // rule 21: eps
      break;
    }
    TRY(expect(p, TOKEN_COMMA, EOL_EXPR, "',' expected", NULL));  // rules 20, 22; a comma
  }  // before ')' is rule 23
  return ERR_OK;
}

/** @brief param_list -> LPAR params RPAR (rule 17) */
static ErrorCode parse_param_list(Parser *p, ParamList *out) {
  ParamList list;
  memset(&list, 0, sizeof list);

  ErrorCode err = expect(p, TOKEN_LPAR, EOL_EXPR, "'(' expected", NULL);
  if (err == ERR_OK) {
    err = parse_params(p, &list);
  }
  if (err == ERR_OK) {
    err = expect(p, TOKEN_RPAR, EOL_EXPR, "')' expected", NULL);
  }
  if (err != ERR_OK) {
    ast_paramlist_destroy(&list);
    return err;
  }
  *out = list;
  return ERR_OK;
}

/** @brief ret_type -> COLON type | eps (rules 29, 30); TYPE_UNKNOWN if it is not written */
static ErrorCode parse_ret_type(Parser *p, DataType *out) {
  *out = TYPE_UNKNOWN;
  if (peek_type(p) != TOKEN_COLON) {  // rule 30
    return ERR_OK;
  }
  TRY(expect(p, TOKEN_COLON, EOL_EXPR, "':' expected", NULL));
  return parse_type(p, out);
}

/**
 * @brief func_body -> block | rhs (rules 31, 32)
 *
 * TODO: stub, the body is not parsed yet.
 */
static ErrorCode parse_func_body(Parser *p, Block **out) {
  (void)out;
  Token t = peek_token(p->input, p->rule);
  int line = t.line;
  free_token(&t);
  return syntax_error(line, "function body is not implemented yet (rules 31, 32)");
}

/**
 * @brief def_item -> main_opt KW_DEF IDENTIFIER param_lists ret_type ASSIGN^B func_body
 *        (rules 12-16)
 *
 * @param[in,out] p parser
 * @param[in] receiver receiver of an extension method, NULL for a regular function
 * @param[in,out] program the function is added to it
 *
 * @return ERR_OK, ERR_SYNTAX, ERR_INTERNAL
 */
static ErrorCode parse_def_item(Parser *p, const Param *receiver, Program *program) {
  bool is_main = false;
  Token def;
  Token name;
  Token assign;
  ParamList *param_lists = NULL;
  int param_list_count = 0;
  DataType return_type = TYPE_UNKNOWN;
  Block *body = NULL;
  FuncDef *func = NULL;
  ErrorCode err;
  memset(&name, 0, sizeof name);

  if (peek_type(p) == TOKEN_AT_MAIN) {  // rule 13: AT_MAIN^O
    Token at_main = take(p, EOL_OPTIONAL);
    free_token(&at_main);
    is_main = true;
  }  // rule 14: eps

  err = expect(p, TOKEN_KW_DEF, EOL_EXPR, "'def' expected", &def);
  if (err != ERR_OK) {
    return err;
  }
  int line = def.line;
  free_token(&def);

  err = expect(p, TOKEN_IDENTIFIER, EOL_EXPR, "function name expected", &name);
  while (err == ERR_OK && peek_type(p) == TOKEN_LPAR) {  // rules 15, 16
    ParamList list;
    err = parse_param_list(p, &list);
    if (err == ERR_OK) {
      err = ast_paramlists_add(&param_lists, &param_list_count, list);
      if (err != ERR_OK) {
        ast_paramlist_destroy(&list);
      }
    }
  }
  if (err == ERR_OK) {
    err = parse_ret_type(p, &return_type);
  }
  if (err == ERR_OK) {
    err = expect(p, TOKEN_ASSIGN, EOL_OPTIONAL, "'=' expected", &assign);  // ASSIGN^B
  }
  if (err == ERR_OK) {
    int assign_line = assign.line;
    free_token(&assign);
    err = check_block_start(p, assign_line);
  }
  if (err == ERR_OK) {
    err = parse_func_body(p, &body);
  }
  if (err == ERR_OK) {
    err = ast_func_create(name.str, is_main, receiver, param_lists, param_list_count, return_type,
                          body, line, &func);
  }
  if (err == ERR_OK) {  // the parameter lists and the body belong to the function now
    param_lists = NULL;
    param_list_count = 0;
    body = NULL;
    err = ast_program_add_func(program, func);
    if (err != ERR_OK) {
      ast_func_destroy(func);
    }
  }

  free_token(&name);
  free_param_lists(param_lists, param_list_count);
  ast_block_destroy(body);
  return err;
}

/** @brief program -> prolog top_list EOF (rule 1), fills the program */
static ErrorCode parse_program(Parser *p, Program *program) {
  TRY(parse_prolog(p));

  // top_list -> top_item top_list | eps (rules 3-5)
  for (;;) {
    TokenType type = peek_type(p);
    if (type == TOKEN_KW_DEF || type == TOKEN_AT_MAIN) {  // rule 5: top_item -> def_item
      TRY(parse_def_item(p, NULL, program));
    } else {  // rule 4: eps (TODO rule 6: KW_EXTENSION)
      break;
    }
  }

  return expect(p, TOKEN_EOF, EOL_EXPR, "'def', '@main' or 'extension' expected", NULL);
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
