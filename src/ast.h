/**
 * IFJ26
 * @file ast.h
 *
 * @brief public type and function declarations for the AST
 * @author Anna Svačinová (xsvacia00)
 */
#ifndef AST_H
#define AST_H

#include "symtable.h"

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
  KIND_INT,
  KIND_DOUBLE,
  KIND_INT_TO_DOUBLE,  // semanticka analyza
  KIND_STRING,
  KIND_UNIT,  // zadna data
  KIND_UNARY,
  KIND_BINARY,
  KIND_VARIABLE
} ExprNodeKind;

// Expression nodes

typedef struct ExprNode ExprNode;  // pro ukazatele v uzlu na dalsi uzly

/** @brief an expression node */
struct ExprNode {
  ExprNodeKind kind;  // ktery clen v union aktivni
  DataType type;      // typ vysledku - semanticka analyza

  union {
    struct {
      long long value;  // data pro uzel typu KIND_INT
    } kind_int;
    struct {
      double value;
    } kind_double;
    struct {
      ExprNode* integer;  // ukazatel na puvodni int node
    } kind_int_to_double;
    struct {
      char* string_start;  // ukazatel na prvni znak retezce
    } kind_string;
    struct {
      Operator op;
      ExprNode* operand;
    } kind_unary;
    struct {
      Operator op;
      ExprNode* left_operand;
      ExprNode* right_operand;
    } kind_binary;
    struct {
      char* name;
      Symbol* sym;  // ukazatel na zaznam v tabulce symbolu
    } kind_variable;
  } data;
};

#endif  // AST_H