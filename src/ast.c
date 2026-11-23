/**
 * IFJ26
 * @file ast.c
 *
 * @brief implementation of AST functions
 * 
 * sets a concrete DataType where it is explicit (literals),
 * the rest is set to TYPE_UNKNOWN
 * 
 * @author Anna Svačinová (xsvacia00)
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
  }

  free(expr_node);
}