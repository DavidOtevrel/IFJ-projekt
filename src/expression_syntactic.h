/**
 * IFJ26
 * @file expression_syntactic.h
 *
 * @brief public function declaration for precedence syntactic analysis of expressions 
 * @author Anna Svačinová (xsvacia00)
 */
#ifndef EXPRESSION_SYNTACTIC_H
#define EXPRESSION_SYNTACTIC_H

#include <stdio.h>

#include "ast.h"
#include "error.h"

/**
 * @brief parses an expression using precedence syntactic analysis
 *
 * builds the expression tree, fills in DataType only where it is explicit (literals)
 *
 * @param[in] input source file opened for reading
 * @param[out] expr_node pointer to the root of the expression tree
 * @return ERR_OK on success, ERR_SYNTAX on syntax error, ERR_INTERNAL on internal error
 */
ErrorCode expression_syntactic(FILE* input, ExprNode** expr_node);

#endif  // EXPRESSION_SYNTACTIC_H