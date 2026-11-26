/**
 * IFJ26
 * @file ast.c
 *
 * @brief implementation of AST functions
 * 
 * sets a concrete DataType where it is explicit (literals),
 * the rest is set to TYPE_UNKNOWN
 * 
 * @author  Anna Svačinová (xsvacia00)
 *          David Otevřel (xotevrd00)
 */
#include "ast.h"

#include <stdlib.h>
#include <string.h>

#include "error.h"
#include "types.h"

// Expression node creation functions

ErrorCode ast_expr_create_int(long long value, int line, ExprNode** expr_node) {
  ExprNode* new_node = (ExprNode*)malloc(sizeof(ExprNode));
  if (new_node == NULL) {
    return ERR_INTERNAL;
  }

  new_node->kind = KIND_INT;
  new_node->type = TYPE_INT;
  new_node->line = line;
  new_node->data.kind_int.value = value;

  *expr_node = new_node;
  return ERR_OK;
}

ErrorCode ast_expr_create_double(double value, int line, ExprNode** expr_node) {
  ExprNode* new_node = (ExprNode*)malloc(sizeof(ExprNode));
  if (new_node == NULL) {
    return ERR_INTERNAL;
  }

  new_node->kind = KIND_DOUBLE;
  new_node->type = TYPE_DOUBLE;
  new_node->line = line;
  new_node->data.kind_double.value = value;

  *expr_node = new_node;
  return ERR_OK;
}

ErrorCode ast_expr_create_int_to_double(ExprNode* integer, ExprNode** expr_node) {
  ExprNode* new_node = (ExprNode*)malloc(sizeof(ExprNode));
  if (new_node == NULL) {
    return ERR_INTERNAL;
  }

  new_node->kind = KIND_INT_TO_DOUBLE;
  new_node->type = TYPE_DOUBLE;
  new_node->line = integer->line;
  new_node->data.kind_int_to_double.integer = integer;

  *expr_node = new_node;
  return ERR_OK;
}

ErrorCode ast_expr_create_string(const char* string_start, int line, ExprNode** expr_node) {
  ExprNode* new_node = (ExprNode*)malloc(sizeof(ExprNode));
  if (new_node == NULL) {
    return ERR_INTERNAL;
  }

  char* string_copy = (char*)malloc(strlen(string_start) + 1);  // misto i pro konec retezce
  if (string_copy == NULL) {
    free(new_node);
    return ERR_INTERNAL;
  }
  strcpy(string_copy, string_start);  // zkopiruje retezec

  new_node->kind = KIND_STRING;
  new_node->type = TYPE_STRING;
  new_node->line = line;
  new_node->data.kind_string.string_start = string_copy;

  *expr_node = new_node;
  return ERR_OK;
}

ErrorCode ast_expr_create_unit(int line, ExprNode** expr_node) {
  ExprNode* new_node = (ExprNode*)malloc(sizeof(ExprNode));
  if (new_node == NULL) {
    return ERR_INTERNAL;
  }

  new_node->kind = KIND_UNIT;
  new_node->type = TYPE_UNIT;
  new_node->line = line;

  *expr_node = new_node;
  return ERR_OK;
}

ErrorCode ast_expr_create_unary(Operator op, ExprNode* operand, int line, ExprNode** expr_node) {
  ExprNode* new_node = (ExprNode*)malloc(sizeof(ExprNode));
  if (new_node == NULL) {
    return ERR_INTERNAL;
  }

  new_node->kind = KIND_UNARY;
  new_node->type = TYPE_UNKNOWN;  // semanticka analyza
  new_node->line = line;
  new_node->data.kind_unary.op = op;
  new_node->data.kind_unary.operand = operand;

  *expr_node = new_node;
  return ERR_OK;
}

ErrorCode ast_expr_create_binary(Operator op, ExprNode* left_operand, ExprNode* right_operand,
                                 int line, ExprNode** expr_node) {
  ExprNode* new_node = (ExprNode*)malloc(sizeof(ExprNode));
  if (new_node == NULL) {
    return ERR_INTERNAL;
  }

  new_node->kind = KIND_BINARY;
  new_node->type = TYPE_UNKNOWN;  // semanticka analyza
  new_node->line = line;
  new_node->data.kind_binary.op = op;
  new_node->data.kind_binary.left_operand = left_operand;
  new_node->data.kind_binary.right_operand = right_operand;

  *expr_node = new_node;
  return ERR_OK;
}

ErrorCode ast_expr_create_variable(const char* name, int line, ExprNode** expr_node) {
  ExprNode* new_node = (ExprNode*)malloc(sizeof(ExprNode));
  if (new_node == NULL) {
    return ERR_INTERNAL;
  }

  char* name_copy = (char*)malloc(strlen(name) + 1);  // misto i pro konec retezce
  if (name_copy == NULL) {
    free(new_node);
    return ERR_INTERNAL;
  }
  strcpy(name_copy, name);  // zkopiruje retezec

  new_node->kind = KIND_VARIABLE;
  new_node->type = TYPE_UNKNOWN;  // semanticka analyza
  new_node->line = line;
  new_node->data.kind_variable.name = name_copy;
  new_node->data.kind_variable.sym = NULL;  // semanticka analyza

  *expr_node = new_node;
  return ERR_OK;
}

// rozsireni
ErrorCode ast_expr_create_bool(bool truth_value, int line, ExprNode** expr_node) {
  ExprNode* new_node = (ExprNode*)malloc(sizeof(ExprNode));
  if (new_node == NULL) {
    return ERR_INTERNAL;
  }

  new_node->kind = KIND_BOOL;
  new_node->type = TYPE_BOOLEAN;
  new_node->line = line;
  new_node->data.kind_bool.truth_value = truth_value;

  *expr_node = new_node;
  return ERR_OK;
}

ErrorCode ast_expr_create_call(const char* name, ArgList* arg_lists, int arg_list_count, int line,
                               ExprNode** expr_node) {
  ExprNode* new_node = (ExprNode*)malloc(sizeof(ExprNode));
  if (new_node == NULL) {
    return ERR_INTERNAL;
  }

  char* name_copy = (char*)malloc(strlen(name) + 1);  // misto i pro konec retezce
  if (name_copy == NULL) {
    free(new_node);
    return ERR_INTERNAL;
  }
  strcpy(name_copy, name);  // zkopiruje retezec

  new_node->kind = KIND_CALL;
  new_node->type = TYPE_UNKNOWN;  // semanticka analyza
  new_node->line = line;
  new_node->data.kind_call.name = name_copy;
  new_node->data.kind_call.arg_lists = arg_lists;
  new_node->data.kind_call.arg_list_count = arg_list_count;
  new_node->data.kind_call.sym = NULL;  // semanticka analyza

  *expr_node = new_node;
  return ERR_OK;
}

ErrorCode ast_expr_create_if(ExprNode* condition, ExprNode* then_expr, ExprNode* else_expr,
                             int line, ExprNode** expr_node) {
  ExprNode* new_node = (ExprNode*)malloc(sizeof(ExprNode));
  if (new_node == NULL) {
    return ERR_INTERNAL;
  }

  new_node->kind = KIND_IF;
  new_node->type = TYPE_UNKNOWN;  // semanticka analyza
  new_node->line = line;
  new_node->data.kind_if.condition = condition;
  new_node->data.kind_if.then_expr = then_expr;
  new_node->data.kind_if.else_expr = else_expr;

  *expr_node = new_node;
  return ERR_OK;
}

ErrorCode ast_expr_create_member(ExprNode* receiver, const char* name, ArgList* arg_lists,
                                 int arg_list_count, int line, ExprNode** expr_node) {
  ExprNode* new_node = (ExprNode*)malloc(sizeof(ExprNode));
  if (new_node == NULL) {
    return ERR_INTERNAL;
  }

  char* name_copy = (char*)malloc(strlen(name) + 1);  // misto i pro konec retezce
  if (name_copy == NULL) {
    free(new_node);
    return ERR_INTERNAL;
  }
  strcpy(name_copy, name);  // zkopiruje retezec

  new_node->kind = KIND_MEMBER;
  new_node->type = TYPE_UNKNOWN;  // semanticka analyza
  new_node->line = line;
  new_node->data.kind_member.receiver = receiver;
  new_node->data.kind_member.name = name_copy;
  new_node->data.kind_member.variant = MEMBER_UNKNOWN;  // semanticka analyza
  new_node->data.kind_member.arg_lists = arg_lists;
  new_node->data.kind_member.arg_list_count = arg_list_count;
  new_node->data.kind_member.sym = NULL;  // semanticka analyza

  *expr_node = new_node;
  return ERR_OK;
}

ErrorCode ast_expr_create_interp_string(ExprNode** parts, int part_count, int line,
                                        ExprNode** expr_node) {
  ExprNode* new_node = (ExprNode*)malloc(sizeof(ExprNode));
  if (new_node == NULL) {
    return ERR_INTERNAL;
  }

  new_node->kind = KIND_INTERP_STRING;
  new_node->type = TYPE_STRING;
  new_node->line = line;
  new_node->data.kind_interp_string.parts = parts;
  new_node->data.kind_interp_string.part_count = part_count;

  *expr_node = new_node;
  return ERR_OK;
}

// Argument addition functions

ErrorCode ast_arglist_add(ArgList* argument_list, ExprNode* expr_node) {
  ExprNode** new_arguments = (ExprNode**)realloc(
      argument_list->arguments, (argument_list->argument_count + 1) * sizeof(ExprNode*));
  if (new_arguments == NULL) {
    return ERR_INTERNAL;
  }

  argument_list->arguments = new_arguments;
  argument_list->arguments[argument_list->argument_count] = expr_node;
  argument_list->argument_count++;
  return ERR_OK;
}

ErrorCode ast_arglists_add(ArgList** arg_lists, int* arg_list_count, ArgList argument_list) {
  ArgList* new_arg_lists = (ArgList*)realloc(*arg_lists, (*arg_list_count + 1) * sizeof(ArgList));
  if (new_arg_lists == NULL) {
    return ERR_INTERNAL;
  }

  *arg_lists = new_arg_lists;
  (*arg_lists)[*arg_list_count] = argument_list;
  (*arg_list_count)++;
  return ERR_OK;
}

// Parts addition function

ErrorCode ast_parts_add(ExprNode*** parts, int* part_count, ExprNode* part) {
  ExprNode** new_parts = (ExprNode**)realloc(*parts, (*part_count + 1) * sizeof(ExprNode*));
  if (new_parts == NULL) {
    return ERR_INTERNAL;
  }

  *parts = new_parts;
  (*parts)[*part_count] = part;
  (*part_count)++;
  return ERR_OK;
}

// Argument destroy functions

void ast_arglist_destroy(ArgList* arg_list) {
  if (arg_list == NULL) {  // pro prazdny seznam argumentu se nic nestane
    return;
  }

  for (int i = 0; i < arg_list->argument_count; i++) {
    ast_expr_destroy(arg_list->arguments[i]);
  }
  free(arg_list->arguments);
  arg_list->arguments = NULL;
  arg_list->argument_count = 0;
}

void ast_arglists_destroy(ArgList* arg_lists, int arg_list_count) {
  if (arg_lists == NULL) {  // pro prazdne pole seznamu argumentu se nic nestane
    return;
  }

  for (int i = 0; i < arg_list_count; i++) {
    ast_arglist_destroy(&arg_lists[i]);
  }
  free(arg_lists);
}

// Parts destroy function

void ast_parts_destroy(ExprNode** parts, int part_count) {
  if (parts == NULL) {  // pro prazdne pole casti se nic nestane
    return;
  }

  for (int i = 0; i < part_count; i++) {
    ast_expr_destroy(parts[i]);
  }
  free(parts);
}

// Expression tree destroy function

void ast_expr_destroy(ExprNode* expr_node) {
  if (expr_node == NULL) {  // pro prazdny strom se nic nestane
    return;
  }

  if (expr_node->kind == KIND_INT_TO_DOUBLE) {
    ast_expr_destroy(expr_node->data.kind_int_to_double.integer);
  } else if (expr_node->kind == KIND_STRING) {
    free(expr_node->data.kind_string.string_start);
  } else if (expr_node->kind == KIND_UNARY) {
    ast_expr_destroy(expr_node->data.kind_unary.operand);
  } else if (expr_node->kind == KIND_BINARY) {
    ast_expr_destroy(expr_node->data.kind_binary.left_operand);
    ast_expr_destroy(expr_node->data.kind_binary.right_operand);
  } else if (expr_node->kind == KIND_VARIABLE) {
    free(expr_node->data.kind_variable.name);  // sym se neuvolnuje (vlastni symtable)
  } else if (expr_node->kind == KIND_CALL) {
    free(expr_node->data.kind_call.name);  // sym se neuvolnuje (vlastni symtable)
    ast_arglists_destroy(expr_node->data.kind_call.arg_lists,
                         expr_node->data.kind_call.arg_list_count);
  } else if (expr_node->kind == KIND_IF) {
    ast_expr_destroy(expr_node->data.kind_if.condition);
    ast_expr_destroy(expr_node->data.kind_if.then_expr);
    ast_expr_destroy(expr_node->data.kind_if.else_expr);
  } else if (expr_node->kind == KIND_MEMBER) {
    ast_expr_destroy(expr_node->data.kind_member.receiver);
    free(expr_node->data.kind_member.name);  // sym se neuvolnuje (vlastni symtable)
    ast_arglists_destroy(expr_node->data.kind_member.arg_lists,
                         expr_node->data.kind_member.arg_list_count);
  } else if (expr_node->kind == KIND_INTERP_STRING) {
    for (int i = 0; i < expr_node->data.kind_interp_string.part_count; i++) {
      ast_expr_destroy(expr_node->data.kind_interp_string.parts[i]);
    }
    free(expr_node->data.kind_interp_string.parts);
  }

  free(expr_node);
}

// Statement node creation functions

ErrorCode ast_program_create(Program** program) {
  if (!program) return ERR_INTERNAL;

  Program* new_program = malloc(sizeof(Program));
  if (!new_program) return ERR_INTERNAL;

  new_program->functions = NULL;  // alloced during first program_add_func()
  new_program->function_count = 0;
  new_program->function_capacity = 0;

  *program = new_program;
  return ERR_OK;
}

ErrorCode ast_program_add_func(Program* program, FuncDef* func) {
  if (!program || !func) return ERR_INTERNAL;

  if (program->function_count >= program->function_capacity) {
    int new_cap = program->function_capacity == 0 ? 4 : program->function_capacity * 2;
    FuncDef** tmp = realloc(program->functions, new_cap * sizeof(FuncDef*));
    if (!tmp) return ERR_INTERNAL;
    program->functions = tmp;
    program->function_capacity = (int)new_cap;
  }

  program->functions[program->function_count++] = func;
  return ERR_OK;
}

void ast_program_destroy(Program* program) {
  if (!program) return;

  for (int i = 0; i < program->function_count; i++) {
    ast_func_destroy(program->functions[i]);
  }
  free(program->functions);
  free(program);
}

ErrorCode ast_block_create(Block** block) {
  if (!block) return ERR_INTERNAL;

  Block* new_block = malloc(sizeof(Block));
  if (!new_block) return ERR_INTERNAL;

  new_block->statements = NULL;
  new_block->statement_count = 0;
  new_block->statement_capacity = 0;

  *block = new_block;
  return ERR_OK;
}

ErrorCode ast_block_add(Block* block, StmtNode* stmt_node) {
  if (!block || !stmt_node) return ERR_INTERNAL;

  if (block->statement_count >= block->statement_capacity) {
    int new_cap = block->statement_capacity == 0 ? 4 : block->statement_capacity * 2;
    StmtNode** tmp = realloc(block->statements, new_cap * sizeof(StmtNode*));
    if (!tmp) return ERR_INTERNAL;
    block->statements = tmp;
    block->statement_capacity = new_cap;
  }

  block->statements[block->statement_count++] = stmt_node;
  return ERR_OK;
}

void ast_block_destroy(Block* block) {
  if (!block) return;

  for (int i = 0; i < block->statement_count; i++) {
    ast_stmt_destroy(block->statements[i]);
  }

  free(block->statements);
  free(block);
}

ErrorCode ast_func_create(const char* name, bool is_main, const Param* receiver,
                          ParamLists param_lists, DataType return_type, Block* body, int line,
                          FuncDef** func) {
  if (!name || !body || !func) return ERR_INTERNAL;
  if (receiver && !receiver->name) return ERR_INTERNAL;
  if (param_lists.list_count > 0 && !param_lists.lists) return ERR_INTERNAL;

  FuncDef* new_func = calloc(1, sizeof(FuncDef));
  if (!new_func) return ERR_INTERNAL;

  char* tmp = malloc(strlen(name) + 1);
  if (!tmp) {
    free(new_func);
    return ERR_INTERNAL;
  }
  strcpy(tmp, name);
  new_func->name = tmp;

  // TODO: this shouldnt be done in general func init???
  if (receiver) {
    new_func->receiver = *receiver;
    if (receiver->name) {
      tmp = malloc(strlen(receiver->name) + 1);
      if (!tmp) {
        free(new_func->name);
        free(new_func);
        return ERR_INTERNAL;
      }
      new_func->receiver.name = tmp;
      strcpy(new_func->receiver.name, receiver->name);
    }
    new_func->has_receiver = true;
  }

  new_func->line = line;
  new_func->is_main = is_main;
  new_func->sym = NULL;  // set in semantics
  new_func->param_lists = param_lists;
  new_func->return_type = return_type;
  new_func->body = body;

  *func = new_func;
  return ERR_OK;
}

void ast_func_destroy(FuncDef* func) {
  if (!func) return;

  free(func->name);
  if (func->has_receiver) free(func->receiver.name);
  paramlists_destroy(&func->param_lists);
  ast_block_destroy(func->body);
  free(func);
}

ErrorCode ast_stmt_create_var_def(bool is_mutable, const char* name, DataType type, ExprNode* init,
                                  int line, StmtNode** stmt_node) {
  if (!name || !init || !stmt_node) return ERR_INTERNAL;

  StmtNode* new_stmt = malloc(sizeof(StmtNode));
  if (!new_stmt) return ERR_INTERNAL;

  new_stmt->kind = STMT_VAR_DEF;
  new_stmt->line = line;

  char* tmp = malloc(strlen(name) + 1);
  if (!tmp) {
    free(new_stmt);
    return ERR_INTERNAL;
  }
  strcpy(tmp, name);
  new_stmt->data.stmt_var_def.name = tmp;

  new_stmt->data.stmt_var_def.is_mutable = is_mutable;
  new_stmt->data.stmt_var_def.type = type;
  new_stmt->data.stmt_var_def.init = init;
  new_stmt->data.stmt_var_def.sym = NULL;

  *stmt_node = new_stmt;
  return ERR_OK;
}

ErrorCode ast_stmt_create_assign(const char* name, ExprNode* value, int line,
                                 StmtNode** stmt_node) {
  if (!name || !value || !stmt_node) return ERR_INTERNAL;

  StmtNode* new_stmt = malloc(sizeof(StmtNode));
  if (!new_stmt) return ERR_INTERNAL;
  new_stmt->kind = STMT_ASSIGN;
  new_stmt->line = line;

  char* tmp = malloc(strlen(name) + 1);
  if (!tmp) {
    free(new_stmt);
    return ERR_INTERNAL;
  }
  strcpy(tmp, name);
  new_stmt->data.stmt_assign.name = tmp;

  new_stmt->data.stmt_assign.value = value;
  new_stmt->data.stmt_assign.sym = NULL;
  *stmt_node = new_stmt;
  return ERR_OK;
}

ErrorCode ast_stmt_create_expr(ExprNode* expr, int line, StmtNode** stmt_node) {
  if (!expr || !stmt_node) return ERR_INTERNAL;

  StmtNode* new_stmt = malloc(sizeof(StmtNode));
  if (!new_stmt) return ERR_INTERNAL;
  new_stmt->kind = STMT_EXPR;
  new_stmt->line = line;

  new_stmt->data.stmt_expr.expr = expr;
  *stmt_node = new_stmt;
  return ERR_OK;
}

ErrorCode ast_stmt_create_return(ExprNode* value, int line, StmtNode** stmt_node) {
  if (!stmt_node) return ERR_INTERNAL;

  StmtNode* new_stmt = malloc(sizeof(StmtNode));
  if (!new_stmt) return ERR_INTERNAL;
  new_stmt->kind = STMT_RETURN;
  new_stmt->line = line;

  new_stmt->data.stmt_return.value = value;
  *stmt_node = new_stmt;
  return ERR_OK;
}

ErrorCode ast_stmt_create_if(ExprNode* condition, Block* then_block, Block* else_block, int line,
                             StmtNode** stmt_node) {
  if (!condition || !then_block || !stmt_node) return ERR_INTERNAL;

  StmtNode* new_stmt = malloc(sizeof(StmtNode));
  if (!new_stmt) return ERR_INTERNAL;
  new_stmt->kind = STMT_IF;
  new_stmt->line = line;

  new_stmt->data.stmt_if.condition = condition;
  new_stmt->data.stmt_if.then_block = then_block;
  new_stmt->data.stmt_if.else_block = else_block;
  *stmt_node = new_stmt;
  return ERR_OK;
}

ErrorCode ast_stmt_create_while(ExprNode* condition, Block* body, int line, StmtNode** stmt_node) {
  if (!condition || !body || !stmt_node) return ERR_INTERNAL;

  StmtNode* new_stmt = malloc(sizeof(StmtNode));
  if (!new_stmt) return ERR_INTERNAL;
  new_stmt->kind = STMT_WHILE;
  new_stmt->line = line;

  new_stmt->data.stmt_while.condition = condition;
  new_stmt->data.stmt_while.body = body;
  *stmt_node = new_stmt;
  return ERR_OK;
}

ErrorCode ast_stmt_create_for(const char* var_name, ExprNode* from, ExprNode* to, bool inclusive,
                              ExprNode* step, ExprNode** guards, int guard_count, Block* body,
                              int line, StmtNode** stmt_node) {
  if (!var_name || !from || !to || !body || !stmt_node) return ERR_INTERNAL;
  if (guard_count < 0 || (guard_count > 0 && !guards)) return ERR_INTERNAL;

  StmtNode* new_stmt = malloc(sizeof(StmtNode));
  if (!new_stmt) return ERR_INTERNAL;
  new_stmt->kind = STMT_FOR;
  new_stmt->line = line;

  char* tmp = malloc(strlen(var_name) + 1);
  if (!tmp) {
    free(new_stmt);
    return ERR_INTERNAL;
  }
  strcpy(tmp, var_name);
  new_stmt->data.stmt_for.var_name = tmp;

  new_stmt->data.stmt_for.from = from;
  new_stmt->data.stmt_for.to = to;
  new_stmt->data.stmt_for.inclusive = inclusive;
  new_stmt->data.stmt_for.step = step;
  new_stmt->data.stmt_for.guards = guards;
  new_stmt->data.stmt_for.guard_count = guard_count;
  new_stmt->data.stmt_for.sym = NULL;
  new_stmt->data.stmt_for.body = body;

  *stmt_node = new_stmt;
  return ERR_OK;
}

void ast_stmt_destroy(StmtNode* stmt_node) {
  if (!stmt_node) return;

  switch (stmt_node->kind) {
    case STMT_VAR_DEF:
      free(stmt_node->data.stmt_var_def.name);
      ast_expr_destroy(stmt_node->data.stmt_var_def.init);
      break;
    case STMT_ASSIGN:
      free(stmt_node->data.stmt_assign.name);
      ast_expr_destroy(stmt_node->data.stmt_assign.value);
      break;
    case STMT_EXPR:
      ast_expr_destroy(stmt_node->data.stmt_expr.expr);
      break;
    case STMT_RETURN:
      ast_expr_destroy(stmt_node->data.stmt_return.value);
      break;
    case STMT_IF:
      ast_expr_destroy(stmt_node->data.stmt_if.condition);
      ast_block_destroy(stmt_node->data.stmt_if.then_block);
      ast_block_destroy(stmt_node->data.stmt_if.else_block);
      break;
    case STMT_WHILE:
      ast_expr_destroy(stmt_node->data.stmt_while.condition);
      ast_block_destroy(stmt_node->data.stmt_while.body);
      break;
    case STMT_FOR:
      free(stmt_node->data.stmt_for.var_name);
      ast_expr_destroy(stmt_node->data.stmt_for.from);
      ast_expr_destroy(stmt_node->data.stmt_for.to);
      ast_expr_destroy(stmt_node->data.stmt_for.step);
      for (int i = 0; i < stmt_node->data.stmt_for.guard_count; i++) {
        ast_expr_destroy(stmt_node->data.stmt_for.guards[i]);
      }
      free(stmt_node->data.stmt_for.guards);
      ast_block_destroy(stmt_node->data.stmt_for.body);
      break;
  }

  free(stmt_node);
}