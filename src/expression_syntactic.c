/**
 * IFJ26
 * @file expression_syntactic.c
 *
 * @brief implementation of precedence syntactic analysis of expressions
 * 
 * builds the expression tree, fills in DataType only where it is explicit (literals)
 * 
 * @author Anna Svačinová (xsvacia00)
 */

#include "ast.h"
#include "scanner.h"

// Precedence table data types

/**
 * @brief terminal classes of the precedence table
 *
 * each class is one row and one column of PREC_TABLE, so the table can be
 * indexed by the class name instead of a number
 */
typedef enum TableTerminalClass {
  TCLASS_NEG,       // unarni -
  TCLASS_MUL_DIV,   // * /
  TCLASS_ADD_SUB,   // + -
  TCLASS_ORDERING,  // < <= > >=
  TCLASS_EQUALITY,  // == !=
  TCLASS_LPAREN,    // (
  TCLASS_RPAREN,    // )
  TCLASS_ID,        // i
  TCLASS_EXPR_END,  // $
  TCLASS_NOT,       // !
  TCLASS_AND,       // &&
  TCLASS_OR,        // ||
  TCLASS_COMMA,     // ,
  TCLASS_FUNC,      // f
  TCLASS_DOT        // .
} TableTerminalClass;

/** @brief content of a precedence table cell */
typedef enum TableCell {
  EMP,  // prazdne
  LES,  // <
  EQL,  // =
  GRT   // >
} TableCell;

// Precedence table

/**
 * @brief the precedence table
 *
 * rows: terminal class on top of the stack, columns: terminal class of the input token
 */
static const TableCell PREC_TABLE[15][15] = {
    // const - pouze pro cteni

    //un-  */   +-  <>=  =!=   (    )    i    $    !    &&   ||   ,    f    .
    {LES, GRT, GRT, GRT, GRT, LES, GRT, LES, GRT, LES, GRT, GRT, GRT, LES, LES},  // unarni -
    {LES, GRT, GRT, GRT, GRT, LES, GRT, LES, GRT, LES, GRT, GRT, GRT, LES, LES},  // * /
    {LES, LES, GRT, GRT, GRT, LES, GRT, LES, GRT, LES, GRT, GRT, GRT, LES, LES},  // + -
    {LES, LES, LES, EMP, GRT, LES, GRT, LES, GRT, LES, GRT, GRT, GRT, LES, LES},  // < <= > >=
    {LES, LES, LES, LES, EMP, LES, GRT, LES, GRT, LES, GRT, GRT, GRT, LES, LES},  // == !=
    {LES, LES, LES, LES, LES, LES, EQL, LES, EMP, LES, LES, LES, EQL, LES, LES},  // (
    {EMP, GRT, GRT, GRT, GRT, EQL, GRT, EMP, GRT, EMP, GRT, GRT, GRT, EMP, GRT},  // )
    {EMP, GRT, GRT, GRT, GRT, EMP, GRT, EMP, GRT, EMP, GRT, GRT, GRT, EMP, GRT},  // i
    {LES, LES, LES, LES, LES, LES, EMP, LES, EMP, LES, LES, LES, EMP, LES, LES},  // $
    {LES, GRT, GRT, GRT, GRT, LES, GRT, LES, GRT, LES, GRT, GRT, GRT, LES, LES},  // !
    {LES, LES, LES, LES, LES, LES, GRT, LES, GRT, LES, GRT, GRT, GRT, LES, LES},  // &&
    {LES, LES, LES, LES, LES, LES, GRT, LES, GRT, LES, LES, GRT, GRT, LES, LES},  // ||
    {LES, LES, LES, LES, LES, LES, EQL, LES, EMP, LES, LES, LES, EQL, LES, LES},  // ,
    {EMP, EMP, EMP, EMP, EMP, EQL, EMP, EMP, EMP, EMP, EMP, EMP, EMP, EMP, EMP},  // f
    {EMP, EMP, EMP, EMP, EMP, EMP, EMP, EQL, EMP, EMP, EMP, EMP, EMP, EQL, EMP}   // .
};

// Stack data types

/**
 * @brief kind of stack element
 *
 * selects the active member of StackElem->data
 */
typedef enum StackElemKind {
  ELEM_TERMINAL,   // terminal
  ELEM_EXPR_NODE,  // neterminal E, (pod)strom vyrazu
  ELEM_HANDLE      // '<', zadna data
} StackElemKind;

/** @brief element of the stack */
typedef struct StackElem {
  StackElemKind kind;  // ktery clen v union aktivni
  struct StackElem* next;

  union {
    struct {
      TableTerminalClass terminal_class;
      Token token;  // data pro vytvoreni uzlu, cislo radku pro chybove hlaseni
    } elem_terminal;
    struct {
      ExprNode* expr_node;
    } elem_expr_node;
  } data;
} StackElem;

/** @brief stack implemented by a linked list */
typedef struct Stack {
  StackElem* top;
} Stack;