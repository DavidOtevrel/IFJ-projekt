/**
 * IFJ26
 * @file statement_syntactic.c
 *
 * @brief recursive descent (LL) parser, one static function per nonterminal of the LL grammar
 * @author Johana Zatloukalova (xzatloj00)
 *
 * Rule numbers in the comments refer to the LL grammar of IFJ26 (rules 1-47).
 * Expressions (<expr>, including function calls) are parsed by expression_syntactic().
 *
 * How the next token is read (EOLRule, see scanner.h):
 *  - EOL_EXPR is the default, a line end after an operand or ')' is returned as TOKEN_EOL,
 *  - EOL_REQUIRED after '*' of the import (the line must end there),
 *  - EOL_OPTIONAL after '@main' (eol_opt) and after then, do. A block starts on the
 *    next line, so the scanner skips the line end and returns TOKEN_INDENT directly
 *    (the EOL in 'block -> EOL INDENT ...' is the skipped line end).
 *  - EOL_BODY after '=' and 'else', the line end decides between a block and the rest of
 *    the line (an expression or 'if').
 */

#include "statement_syntactic.h"

#include <stdbool.h>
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
static ErrorCode parse_if(Parser *p, Block *block);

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

/** @brief type -> Int | Double | String | Unit | Boolean (rules 19-22, 41) */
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
    case TOKEN_KW_BOOLEAN:  // rule 41
      *out = TYPE_BOOLEAN;
      return ERR_OK;
    default:
      return syntax_error(line, "type expected (Int, Double, String, Unit or Boolean)");
  }
}

/**
 * @brief params -> param param_list | eps (rules 10, 11)
 *        param_list -> COMMA param_tail | eps (rules 12, 13)
 *        param_tail -> param param_list | eps (rules 14, 15)
 *        param -> IDENTIFIER COLON type (rule 16)
 */
static ErrorCode parse_params(Parser *p, ParamList *list) {
  if (peek_type(p) == TOKEN_RPAR) {  // rule 11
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
      err = paramlist_add_param(list, name.str, type);
    }
    free_token(&name);
    TRY(err);

    if (peek_type(p) != TOKEN_COMMA) {  // rule 13
      return ERR_OK;
    }
    TRY(expect(p, TOKEN_COMMA, EOL_EXPR, "',' expected", NULL));  // rule 12
    if (peek_type(p) == TOKEN_RPAR) {                             // rule 15: a comma before ')'
      return ERR_OK;
    }
  }
}

/**
 * @brief param_groups -> LPAR params RPAR param_groups | eps (rules 46, 47)
 *
 * On an error the caller frees the lists parsed so far with paramlists_destroy().
 */
static ErrorCode parse_param_groups(Parser *p, ParamLists *lists) {
  while (peek_type(p) == TOKEN_LPAR) {  // rule 46 (rule 47: eps)
    ParamList *list = NULL;             // points into lists, valid until the next group is added
    TRY(expect(p, TOKEN_LPAR, EOL_EXPR, "'(' expected", NULL));
    TRY(paramlists_add_empty(lists, &list));
    TRY(parse_params(p, list));
    TRY(expect(p, TOKEN_RPAR, EOL_EXPR, "')' expected", NULL));
  }
  return ERR_OK;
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
 * @brief func_body -> expr EOL | block (rules 23, 24)
 *
 * A one-line body is wrapped in a block with one STMT_EXPR. The next token is read with
 * EOL_BODY (set by '='), so a line end tells that a block follows.
 *
 * @param[in,out] p parser
 * @param[out] out body of the function
 *
 * @return ERR_OK, ERR_SYNTAX or ERR_INTERNAL
 */
static ErrorCode parse_func_body(Parser *p, Block **out) {
  *out = NULL;

  if (peek_type(p) == TOKEN_EOL) {  // rule 24: '=' EOL INDENT ...
    TRY(expect(p, TOKEN_EOL, EOL_EXPR, "end of line expected", NULL));
    return parse_block(p, out);  // without INDENT, parse_block() returns ERR_SYNTAX
  }

  // rule 23, the expression is read with EOL_EXPR from now on
  p->rule = EOL_EXPR;
  ExprNode *expr = NULL;
  TRY(expression_syntactic(p->input, &expr));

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

/** @brief val / var: simple_stmt -> (KW_VAL | KW_VAR) IDENTIFIER ret_type_opt ASSIGN expr (rules 34, 35) */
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
    err = expression_syntactic(p->input, &init);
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

/** @brief simple_stmt -> KW_RETURN return_tail (rule 36); return_tail -> expr | eps (rules 39, 40) */
static ErrorCode parse_return(Parser *p, Block *block) {
  Token kw = take(p, EOL_EXPR);
  int line = kw.line;
  free_token(&kw);

  ExprNode *value = NULL;
  TokenType type = peek_type(p);
  if (type != TOKEN_SEMICOLON && type != TOKEN_EOL) {  // rule 40: eps
    TRY(expression_syntactic(p->input, &value));       // rule 39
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
 * @brief simple_stmt -> IDENTIFIER ASSIGN expr | expr (rules 37, 38), both start with IDENTIFIER
 *
 * The identifier stays in the scanner and is read by expression_syntactic(), which stops
 * before '='. A lone variable followed by '=' is the target of an assignment (rule 37),
 * anything else is an expression statement (rule 38).
 */
static ErrorCode parse_id_stmt(Parser *p, Block *block) {
  ExprNode *expr = NULL;
  TRY(expression_syntactic(p->input, &expr));
  int line = expr->line;

  if (expr->kind == KIND_VARIABLE && peek_type(p) == TOKEN_ASSIGN) {  // rule 37
    ExprNode *value = NULL;
    StmtNode *stmt = NULL;
    ErrorCode err = expect(p, TOKEN_ASSIGN, EOL_EXPR, "'=' expected", NULL);
    if (err == ERR_OK) {
      err = expression_syntactic(p->input, &value);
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

  return add_expr_stmt(block, expr, line);  // rule 38
}

/** @brief simple_stmt -> expr (rule 38), the expression does not start with an identifier */
static ErrorCode parse_expr_stmt(Parser *p, Block *block) {
  ExprNode *expr = NULL;
  TRY(expression_syntactic(p->input, &expr));
  return add_expr_stmt(block, expr, expr->line);
}

/** @brief simple_stmt -> val | var | return | id = expr | expr (rules 34-38) */
static ErrorCode parse_simple_stmt(Parser *p, Block *block) {
  switch (peek_type(p)) {
    case TOKEN_KW_VAL:  // rule 34
    case TOKEN_KW_VAR:  // rule 35
      return parse_var_def(p, block);
    case TOKEN_KW_RETURN:  // rule 36
      return parse_return(p, block);
    case TOKEN_IDENTIFIER:  // rules 37, 38
      return parse_id_stmt(p, block);
    case TOKEN_INT_LITERAL:  // rule 38
    case TOKEN_DOUBLE_LITERAL:
    case TOKEN_STRING_LITERAL:
    case TOKEN_LPAR:
    case TOKEN_MINUS:
    case TOKEN_NOT:
    case TOKEN_KW_TRUE:
    case TOKEN_KW_FALSE:
      return parse_expr_stmt(p, block);
    default: {
      Token t = take(p, p->rule);
      int line = t.line;
      free_token(&t);
      return syntax_error(line, "statement expected");
    }
  }
}

/**
 * @brief else_part -> KW_ELSE else_tail | eps (rules 42, 43)
 *        else_tail -> block | KW_IF expr KW_THEN block else_part (rules 44, 45)
 *
 * A missing else is stored as an empty block, 'else if' as a block with one if statement.
 *
 * @param[in,out] p parser
 * @param[out] out else branch
 *
 * @return ERR_OK, ERR_SYNTAX or ERR_INTERNAL
 */
static ErrorCode parse_else_part(Parser *p, Block **out) {
  *out = NULL;
  if (peek_type(p) != TOKEN_KW_ELSE) {  // rule 43: eps
    return ast_block_create(out);
  }
  TRY(expect(p, TOKEN_KW_ELSE, EOL_BODY, "'else' expected", NULL));  // rule 42

  if (peek_type(p) != TOKEN_KW_IF) {  // rule 44
    TRY(expect(p, TOKEN_EOL, EOL_EXPR, "end of line or 'if' expected after 'else'", NULL));
    return parse_block(p, out);
  }

  Block *block = NULL;  // rule 45
  TRY(ast_block_create(&block));
  ErrorCode err = parse_if(p, block);
  if (err != ERR_OK) {
    ast_block_destroy(block);
    return err;
  }
  *out = block;
  return ERR_OK;
}

/** @brief line -> if expr then block else_part (rule 30), also used for 'else if' (rule 45) */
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
    err = parse_else_part(p, &else_block);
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
 * @brief func_def -> main_opt KW_DEF IDENTIFIER param_groups ret_type_opt ASSIGN func_body
 *        (rules 5-9)
 *
 * The parameter lists and the body are built first and handed over to the function when it is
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

  ParamLists lists;
  memset(&lists, 0, sizeof lists);
  DataType return_type = TYPE_UNKNOWN;
  Block *body = NULL;
  FuncDef *func = NULL;

  ErrorCode err = parse_param_groups(p, &lists);
  if (err == ERR_OK) {
    err = parse_ret_type(p, &return_type);
  }
  if (err == ERR_OK) {
    err = expect(p, TOKEN_ASSIGN, EOL_BODY, "'=' expected", NULL);
  }
  if (err == ERR_OK) {
    err = parse_func_body(p, &body);
  }
  if (err == ERR_OK) {
    err = ast_func_create(name.str, is_main, NULL, lists, return_type, body, line, &func);
  }

  if (err == ERR_OK) {
    err = ast_program_add_func(program, func);
    if (err != ERR_OK) {
      ast_func_destroy(func);  // frees the name, the parameter lists and the body
    }
  } else {
    paramlists_destroy(&lists);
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
  if (input == NULL || program == NULL) {
    return ERR_INTERNAL;
  }
  *program = NULL;

  Parser parser;
  parser.input = input;
  parser.rule = EOL_EXPR;

  Program *result = NULL;
  TRY(ast_program_create(&result));

  ErrorCode err = parse_program(&parser, result);
  if (err != ERR_OK) {
    ast_program_destroy(result);  // the partly built AST is freed here
    return err;
  }
  *program = result;
  return ERR_OK;
}
