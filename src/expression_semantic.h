/**
 * IFJ26
 * @file expression_semantic.h
 *
 * @brief public function declaration for semantic analysis of expressions 
 * @author Anna Svačinová (xsvacia00)
 */
#ifndef EXPRESSION_SEMANTIC_H
#define EXPRESSION_SEMANTIC_H

#include "ast.h"
#include "error.h"
#include "symtable.h"

/**
 * @brief performs semantic analysis of an expression tree
 *
 * @param[in,out] expr_node root of the expression tree
 * @param[in] table symtable
 * @return ERR_OK on success,
 *         ERR_UNDEF on use of undefined function/variable,
 *         ERR_ARGS on wrong number or type of arguments in function call,
 *         ERR_TYPE on type compatibility error,
 *         ERR_SEM_OTHER on other semantic error,
 *         ERR_INTERNAL on internal error
 */
ErrorCode expression_semantic(ExprNode* expr_node, SymTable* table);

#endif  // EXPRESSION_SEMANTIC_H