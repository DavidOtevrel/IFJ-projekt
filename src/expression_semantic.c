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

// Expression node analysis functions

/**
 * @brief analyzes a unary node
 *
 * @param[in,out] expr_node unary node
 * @param[in] table symbol table
 * @return ERR_OK on success, ERR_TYPE if the operand is not a number,
 *         or an error code from operand analysis
 */
static ErrorCode analyze_unary(ExprNode* expr_node, SymTable* table) {
  ErrorCode error_code = expression_semantic(expr_node->data.kind_unary.operand,
                                             table);  // zanalyzuje operand
  if (error_code != ERR_OK) {
    return error_code;
  }

  if (expr_node->data.kind_unary.operand->type == TYPE_INT ||
      expr_node->data.kind_unary.operand->type == TYPE_DOUBLE) {  // uz zjisteny typ operandu
    expr_node->type = expr_node->data.kind_unary.operand->type;   // prenese se na unarni uzel
    return ERR_OK;
  }
  return ERR_TYPE;
}

/**
 * @brief analyzes a variable node, takes its type from the symbol table
 *
 * @param[in,out] expr_node variable node
 * @param[in] table symbol table
 * @return ERR_OK on success, ERR_UNDEF if the variable is not defined
 */
static ErrorCode analyze_variable(ExprNode* expr_node, SymTable* table) {
  Symbol* found_sym = NULL;  // pro nalezeny symbol

  ErrorCode error_code = symtable_lookup_var(table, expr_node->data.kind_variable.name, &found_sym);
  if (error_code != ERR_OK) {
    return error_code;
  }

  expr_node->data.kind_variable.sym = found_sym;
  expr_node->type = found_sym->data.var.type;
  return ERR_OK;
}

// Main expression semantic analysis function

ErrorCode expression_semantic(ExprNode* expr_node, SymTable* table) {
  if (expr_node == NULL || table == NULL) {
    return ERR_INTERNAL;
  }

  if (expr_node->kind == KIND_INT || expr_node->kind == KIND_DOUBLE ||
      expr_node->kind == KIND_INT_TO_DOUBLE || expr_node->kind == KIND_STRING ||
      expr_node->kind == KIND_UNIT) {  // explicitni literaly uz nastavene z ast
    return ERR_OK;
  } else if (expr_node->kind == KIND_UNARY) {
    return analyze_unary(expr_node, table);
  } else if (expr_node->kind == KIND_VARIABLE) {
    return analyze_variable(expr_node, table);
  }

  return ERR_INTERNAL;
}