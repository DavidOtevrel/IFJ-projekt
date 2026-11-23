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