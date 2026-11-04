/**
 * IFJ26
 * @file ast.h
 *
 * @brief public type and function declarations for the AST
 * @author Anna Svačinová (xsvacia00)
 */
#ifndef AST_H
#define AST_H

// Expression data types

/** @brief operators of IFJ26 expressions */
typedef enum Operator {
  OP_NEG,  // unarni -
  OP_MUL,
  OP_DIV,
  OP_ADD,
  OP_SUB,
  OP_LT,   // <
  OP_LE,   // <=
  OP_GT,   // >
  OP_GE,   // >=
  OP_EQ,   // ==
  OP_NE,   // !=
  OP_NOT,  // !
  OP_AND,
  OP_OR
} Operator;

#endif  // AST_H