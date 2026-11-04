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

/**
 * @brief kind of an expression node
 * selects the active member of ExprNode->data
 */
typedef enum ExprNodeKind {
  KIND_INT

} ExprNodeKind;

// Expression nodes

/** @brief an expression node */
typedef struct ExprNode {
  ExprNodeKind kind;  // ktery clen v union aktivni

  union {
    struct {
      long long value;  // data pro uzel typu KIND_INT
    } kind_int;
  } data;
} ExprNode;

#endif  // AST_H