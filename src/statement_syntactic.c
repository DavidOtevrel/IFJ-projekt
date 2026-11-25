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
#include "expression_syntactic.h"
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

/** @brief Frees the arguments of one argument list (the list itself is not freed). */
static void free_arglist(ArgList *list) {
  for (int i = 0; i < list->argument_count; i++) {
    ast_expr_destroy(list->arguments[i]);
  }
  free(list->arguments);
  list->arguments = NULL;
  list->argument_count = 0;
}

/** @brief Frees an array of parameter lists. */
static void free_paramlists(ParamList *lists, int count) {
  for (int i = 0; i < count; i++) {
    ast_paramlist_destroy(&lists[i]);
  }
  free(lists);
}

/** @brief Adds the statement to the block, the statement is freed if it cannot be added. */
static ErrorCode add_stmt(Block *block, StmtNode *stmt) {
  ErrorCode err = ast_block_add(block, stmt);
  if (err != ERR_OK) {
    ast_stmt_destroy(stmt);
  }
  return err;
}

/** @brief Wraps the expression in STMT_EXPR and adds it to the block, takes over the expression. */
static ErrorCode add_expr_stmt(Block *block, ExprNode *expr, int line) {
  StmtNode *stmt = NULL;
  ErrorCode err = ast_stmt_create_expr(expr, line, &stmt);
  if (err != ERR_OK) {
    ast_expr_destroy(expr);
    return err;
  }
  return add_stmt(block, stmt);
}

/* FORWARD DECLARATIONS */

static ErrorCode parse_block(Parser *p, Block **out);
static ErrorCode parse_stmt_list(Parser *p, Block *block);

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
    TRY(expect(p, TOKEN_IDENTIFIER, EOL_EXPR, "parameter name expected",
               &name));  // rules 10, 14, 16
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

/** @brief term -> IDENTIFIER | INT_LIT | DOUBLE_LIT | STRING_LIT | LPAR RPAR (rules 54-58) */
static ErrorCode parse_term(Parser *p, ExprNode **out) {
  *out = NULL;
  Token t = take(p, EOL_EXPR);
  ErrorCode err = ERR_OK;
  switch (t.type) {
    case TOKEN_IDENTIFIER:
      err = ast_expr_create_variable(t.str, t.line, out);
      break;
    case TOKEN_INT_LITERAL:
      err = ast_expr_create_int(t.value.i, t.line, out);
      break;
    case TOKEN_DOUBLE_LITERAL:
      err = ast_expr_create_double(t.value.d, t.line, out);
      break;
    case TOKEN_STRING_LITERAL:
      err = ast_expr_create_string(t.str, t.line, out);
      break;
    case TOKEN_LPAR:
      err = expect(p, TOKEN_RPAR, EOL_EXPR, "')' expected, only '()' is a term", NULL);
      if (err == ERR_OK) {
        err = ast_expr_create_unit(t.line, out);
      }
      break;
    default:
      err = syntax_error(t.line, "argument expected (identifier, literal or '()')");
      break;
  }
  free_token(&t);
  return err;
}

/**
 * @brief args -> term arg_list | eps (rules 48, 49)
 *        arg_list -> COMMA arg_tail | eps (rules 50, 51)
 *        arg_tail -> term arg_list | eps (rules 52, 53)
 *
 * On an error the caller frees the arguments parsed so far with free_arglist().
 */
static ErrorCode parse_args(Parser *p, ArgList *args) {
  if (peek_type(p) == TOKEN_RPAR) {  // rule 49
    return ERR_OK;
  }

  for (;;) {
    ExprNode *term = NULL;
    TRY(parse_term(p, &term));  // rules 48, 52
    ErrorCode err = ast_arglist_add(args, term);
    if (err != ERR_OK) {
      ast_expr_destroy(term);
      return err;
    }

    if (peek_type(p) != TOKEN_COMMA) {  // rule 51
      return ERR_OK;
    }
    TRY(expect(p, TOKEN_COMMA, EOL_EXPR, "',' expected", NULL));  // rule 50
    if (peek_type(p) == TOKEN_RPAR) {                             // rule 53: a comma before ')'
      return ERR_OK;
    }
  }
}

/** @brief Call 'LPAR args RPAR' of the function with the given name (rules 42, 46). */
static ErrorCode parse_call(Parser *p, const char *name, int line, ExprNode **out) {
  *out = NULL;
  ArgList args;
  memset(&args, 0, sizeof args);

  ErrorCode err = expect(p, TOKEN_LPAR, EOL_EXPR, "'(' expected", NULL);
  if (err == ERR_OK) {
    err = parse_args(p, &args);
  }
  if (err == ERR_OK) {
    err = expect(p, TOKEN_RPAR, EOL_EXPR, "')' expected", NULL);
  }
  if (err != ERR_OK) {
    free_arglist(&args);
    return err;
  }

  ArgList *lists = NULL;
  int list_count = 0;
  err = ast_arglists_add(&lists, &list_count, args);
  if (err != ERR_OK) {
    free_arglist(&args);
    return err;
  }

  err = ast_expr_create_call(name, lists, list_count, line, out);
  if (err != ERR_OK) {
    for (int i = 0; i < list_count; i++) {
      free_arglist(&lists[i]);
    }
    free(lists);
  }
  return err;
}

/**
 * @brief expr_or_call -> IDENTIFIER id_expr_or_call_tail | expr_not_id (rules 44, 45)
 *        id_expr_or_call_tail -> LPAR args RPAR | expr_after_id (rules 46, 47)
 *
 * The whole expression is parsed by expression_syntactic(). The only thing decided here is
 * a call: expression_syntactic() cannot parse 'id (' and stops with ERR_SYNTAX before the '('
 * is read, so the '(' is still the next token and the identifier (peeked and kept in a variable
 * node, which ast.c creates with its own copy of the name) is the name of the called function.
 *
 * @param[in,out] p parser
 * @param[out] out call or expression
 *
 * @return ERR_OK, ERR_SYNTAX or ERR_INTERNAL
 */
static ErrorCode parse_expr_or_call(Parser *p, ExprNode **out) {
  *out = NULL;

  Token first = peek_token(p->input, p->rule);
  if (first.type != TOKEN_IDENTIFIER) {  // rule 45
    free_token(&first);
    return expression_syntactic(p->input, out);
  }

  ExprNode *id = NULL;  // rule 44
  ErrorCode err = ast_expr_create_variable(first.str, first.line, &id);
  free_token(&first);
  TRY(err);

  err = expression_syntactic(p->input, out);              // rule 47
  if (err == ERR_SYNTAX && peek_type(p) == TOKEN_LPAR) {  // rule 46
    err = parse_call(p, id->data.kind_variable.name, id->line, out);
  }
  ast_expr_destroy(id);
  return err;
}

/**
 * @brief func_body -> expr_or_call EOL | block (rules 23, 24)
 *
 * A one-line body is wrapped in a block with one STMT_EXPR. The next token is read with
 * EOL_OPTIONAL (set by '='), so the line end of a block is skipped and INDENT follows.
 *
 * @param[in,out] p parser
 * @param[out] out body of the function
 *
 * @return ERR_OK, ERR_SYNTAX or ERR_INTERNAL
 */
static ErrorCode parse_func_body(Parser *p, Block **out) {
  *out = NULL;

  if (peek_type(p) == TOKEN_INDENT) {  // rule 24
    return parse_block(p, out);
  }

  // rule 23, the expression is read with EOL_EXPR from now on
  p->rule = EOL_EXPR;
  ExprNode *expr = NULL;
  TRY(parse_expr_or_call(p, &expr));

  ErrorCode err = expect(p, TOKEN_EOL, EOL_EXPR, "end of line expected after the expression", NULL);
  if (err != ERR_OK) {
    ast_expr_destroy(expr);
    return err;
  }

  Block *block = NULL;
  err = ast_block_create(&block);
  if (err != ERR_OK) {
    ast_expr_destroy(expr);
    return err;
  }
  err = add_expr_stmt(block, expr, expr->line);  // takes over the expression
  if (err != ERR_OK) {
    ast_block_destroy(block);
    return err;
  }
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

/** @brief val / var: simple_stmt -> (KW_VAL | KW_VAR) IDENTIFIER ret_type_opt ASSIGN expr_or_call (rules 34, 35) */
static ErrorCode parse_var_def(Parser *p, Block *block) {
  Token kw = take(p, EOL_EXPR);
  bool is_mutable = (kw.type == TOKEN_KW_VAR);
  int line = kw.line;
  free_token(&kw);

  Token name;
  TRY(expect(p, TOKEN_IDENTIFIER, EOL_EXPR, "variable name expected", &name));

  DataType type = TYPE_UNKNOWN;
  ExprNode *init = NULL;
  ErrorCode err = parse_ret_type(p, &type);
  if (err == ERR_OK) {
    err = expect(p, TOKEN_ASSIGN, EOL_EXPR, "'=' expected", NULL);
  }
  if (err == ERR_OK) {
    err = parse_expr_or_call(p, &init);
  }
  if (err == ERR_OK) {
    StmtNode *stmt = NULL;
    err = ast_stmt_create_var_def(is_mutable, name.str, type, init, line, &stmt);
    if (err != ERR_OK) {
      ast_expr_destroy(init);
    } else {
      err = add_stmt(block, stmt);
    }
  }
  free_token(&name);
  return err;
}

/** @brief simple_stmt -> KW_RETURN return_tail (rule 36); return_tail -> expr_or_call | eps (rules 39, 40) */
static ErrorCode parse_return(Parser *p, Block *block) {
  Token kw = take(p, EOL_EXPR);
  int line = kw.line;
  free_token(&kw);

  ExprNode *value = NULL;
  TokenType type = peek_type(p);
  if (type != TOKEN_SEMICOLON && type != TOKEN_EOL) {  // rule 40: eps
    TRY(parse_expr_or_call(p, &value));                // rule 39
  }

  StmtNode *stmt = NULL;
  ErrorCode err = ast_stmt_create_return(value, line, &stmt);
  if (err != ERR_OK) {
    ast_expr_destroy(value);
    return err;
  }
  return add_stmt(block, stmt);
}

/**
 * @brief simple_stmt -> IDENTIFIER id_stmt_tail (rule 37)
 *        id_stmt_tail -> ASSIGN expr_or_call | LPAR args RPAR | expr_after_id (rules 41-43)
 *
 * The identifier and the rest are read by parse_expr_or_call() (rules 42, 43). A lone variable
 * followed by '=' is the target of an assignment (rule 41).
 */
static ErrorCode parse_id_stmt(Parser *p, Block *block) {
  ExprNode *expr = NULL;
  TRY(parse_expr_or_call(p, &expr));  // rules 42, 43
  int line = expr->line;

  if (expr->kind == KIND_VARIABLE && peek_type(p) == TOKEN_ASSIGN) {  // rule 41
    ExprNode *value = NULL;
    StmtNode *stmt = NULL;
    ErrorCode err = expect(p, TOKEN_ASSIGN, EOL_EXPR, "'=' expected", NULL);
    if (err == ERR_OK) {
      err = parse_expr_or_call(p, &value);
    }
    if (err == ERR_OK) {
      err = ast_stmt_create_assign(expr->data.kind_variable.name, value, line, &stmt);
      if (err != ERR_OK) {
        ast_expr_destroy(value);
      } else {
        err = add_stmt(block, stmt);
      }
    }
    ast_expr_destroy(expr);
    return err;
  }

  return add_expr_stmt(block, expr, line);
}

/** @brief simple_stmt -> expr_not_id (rule 38), parsed by expression_syntactic() */
static ErrorCode parse_expr_stmt(Parser *p, Block *block) {
  ExprNode *expr = NULL;
  TRY(expression_syntactic(p->input, &expr));
  return add_expr_stmt(block, expr, expr->line);
}

/** @brief simple_stmt -> val | var | return | id ... | expr_not_id (rules 34-38) */
static ErrorCode parse_simple_stmt(Parser *p, Block *block) {
  switch (peek_type(p)) {
    case TOKEN_KW_VAL:  // rule 34
    case TOKEN_KW_VAR:  // rule 35
      return parse_var_def(p, block);
    case TOKEN_KW_RETURN:  // rule 36
      return parse_return(p, block);
    case TOKEN_IDENTIFIER:  // rule 37
      return parse_id_stmt(p, block);
    case TOKEN_INT_LITERAL:  // rule 38
    case TOKEN_DOUBLE_LITERAL:
    case TOKEN_STRING_LITERAL:
    case TOKEN_LPAR:
    case TOKEN_MINUS:
      return parse_expr_stmt(p, block);
    default: {
      Token t = take(p, p->rule);
      int line = t.line;
      free_token(&t);
      return syntax_error(line, "statement expected");
    }
  }
}

/** @brief line -> if expr then block else block (rule 30) */
static ErrorCode parse_if(Parser *p, Block *block) {
  Token kw = take(p, EOL_EXPR);
  int line = kw.line;
  free_token(&kw);

  ExprNode *cond = NULL;
  Block *then_block = NULL;
  Block *else_block = NULL;

  ErrorCode err = expression_syntactic(p->input, &cond);
  if (err == ERR_OK) {
    err = expect(p, TOKEN_KW_THEN, EOL_OPTIONAL, "'then' expected", NULL);
  }
  if (err == ERR_OK) {
    err = parse_block(p, &then_block);
  }
  if (err == ERR_OK) {
    err = expect(p, TOKEN_KW_ELSE, EOL_OPTIONAL, "'else' expected", NULL);
  }
  if (err == ERR_OK) {
    err = parse_block(p, &else_block);
  }
  if (err == ERR_OK) {
    StmtNode *stmt = NULL;
    err = ast_stmt_create_if(cond, then_block, else_block, line, &stmt);
    if (err == ERR_OK) {
      return add_stmt(block, stmt);
    }
  }

  ast_expr_destroy(cond);
  ast_block_destroy(then_block);
  ast_block_destroy(else_block);
  return err;
}

/** @brief line -> while expr do block (rule 31) */
static ErrorCode parse_while(Parser *p, Block *block) {
  Token kw = take(p, EOL_EXPR);
  int line = kw.line;
  free_token(&kw);

  ExprNode *cond = NULL;
  Block *body = NULL;

  ErrorCode err = expression_syntactic(p->input, &cond);
  if (err == ERR_OK) {
    err = expect(p, TOKEN_KW_DO, EOL_OPTIONAL, "'do' expected", NULL);
  }
  if (err == ERR_OK) {
    err = parse_block(p, &body);
  }
  if (err == ERR_OK) {
    StmtNode *stmt = NULL;
    err = ast_stmt_create_while(cond, body, line, &stmt);
    if (err == ERR_OK) {
      return add_stmt(block, stmt);
    }
  }

  ast_expr_destroy(cond);
  ast_block_destroy(body);
  return err;
}

/**
 * @brief line -> simple_stmt simple_tail EOL | if ... | while ... (rules 29-33)
 *        simple_tail -> SEMICOLON simple_stmt simple_tail | eps (rules 32, 33)
 */
static ErrorCode parse_line(Parser *p, Block *block) {
  TokenType type = peek_type(p);
  if (type == TOKEN_KW_IF) {  // rule 30
    return parse_if(p, block);
  }
  if (type == TOKEN_KW_WHILE) {  // rule 31
    return parse_while(p, block);
  }

  TRY(parse_simple_stmt(p, block));          // rule 29
  while (peek_type(p) == TOKEN_SEMICOLON) {  // rule 32 (rule 33: eps)
    TRY(expect(p, TOKEN_SEMICOLON, EOL_EXPR, "';' expected", NULL));
    TRY(parse_simple_stmt(p, block));
  }
  return expect(p, TOKEN_EOL, EOL_EXPR, "end of line expected", NULL);
}

/** @brief stmt_list -> line line_list (rule 26); line_list -> line line_list | eps (rules 27, 28) */
static ErrorCode parse_stmt_list(Parser *p, Block *block) {
  TRY(parse_line(p, block));              // rule 26
  while (peek_type(p) != TOKEN_DEDENT) {  // rule 28: eps
    TRY(parse_line(p, block));            // rule 27
  }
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
    err = ast_paramlists_add(&lists, &list_capacity, &list_count,
                             list);  // takes over the list if ERR_OK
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
    err =
        ast_func_create(name.str, is_main, NULL, lists, list_count, return_type, body, line, &func);
  }

  if (err == ERR_OK) {
    err = ast_program_add_func(program, func);
    if (err != ERR_OK) {
      ast_func_destroy(func);  // frees the name, the parameter lists and the body
    }
  } else {
    free_paramlists(lists, list_count);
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