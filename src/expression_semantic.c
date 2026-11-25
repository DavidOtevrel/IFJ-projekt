/**
 * IFJ26
 * @file expression_semantic.c
 *
 * @brief implementation of semantic analysis of expressions
 * 
 * @author Anna Svačinová (xsvacia00)
 */
#include "expression_semantic.h"

#include <stddef.h>

#include "ast.h"
#include "error.h"
#include "symtable.h"

// Main expression semantic analysis function

ErrorCode expression_semantic(ExprNode* expr_node, SymTable* table) {
  if (expr_node == NULL || table == NULL) {
    return ERR_INTERNAL;
  }

  // explicitni literaly uz nastavene z ast
  if (expr_node->kind == KIND_INT || expr_node->kind == KIND_DOUBLE ||
      expr_node->kind == KIND_INT_TO_DOUBLE || expr_node->kind == KIND_STRING ||
      expr_node->kind == KIND_UNIT) {
    return ERR_OK;
  }

  return ERR_INTERNAL;
}