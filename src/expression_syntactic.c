/**
 * IFJ26
 * @file expression_syntactic.c
 *
 * @brief implementation of precedence syntactic analysis of expressions and expression tree construction
 * 
 * @author Anna Svačinová (xsvacia00)
 */
#include "expression_syntactic.h"

#include <stdbool.h>
#include <stdlib.h>

#include "ast.h"
#include "error.h"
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

// Functions

// Stack functions

/**
 * @brief creates an empty stack
 *
 * @param[out] stack stack to initialize
 */
static void stack_init(Stack* stack) { stack->top = NULL; }

/**
 * @brief pushes an element on the top
 *
 * the pointer to the next element is ignored and set automatically
 *
 * @param[in,out] stack stack to modify
 * @param[in] input_elem element to push, copied into the stack
 * @return ERR_OK on success, ERR_INTERNAL on alloc failure (the stack is unchanged, the caller keeps ownership)
 */
static ErrorCode stack_push(Stack* stack, StackElem input_elem) {
  StackElem* new_elem = (StackElem*)malloc(sizeof(StackElem));
  if (new_elem == NULL) {
    return ERR_INTERNAL;
  }
  new_elem->kind = input_elem.kind;
  new_elem->data = input_elem.data;
  new_elem->next = stack->top;
  stack->top = new_elem;
  return ERR_OK;
}

/**
 * @brief removes the element on the top, does nothing if the stack is empty
 *
 * also frees string held by token if the element is a terminal
 *
 * @param[in,out] stack stack to modify
 */
static void stack_pop(Stack* stack) {
  if (stack->top != NULL) {
    StackElem* elem = stack->top;
    stack->top = stack->top->next;  // novy vrchol
    if (elem->kind == ELEM_TERMINAL) {
      free_token(&elem->data.elem_terminal.token);
    }
    free(elem);  // uvolnime stary vrchol
  }
}

/**
 * @brief copies the terminal element closest to the top, the stack is left unchanged
 *
 * the pointer to the next element of the copy is invalid and set to NULL
 *
 * @param[in] stack stack to read from
 * @param[out] topmost_terminal copy of the terminal element closest to the top
 * @return ERR_OK on success, ERR_INTERNAL if terminal element is not found
 */
static ErrorCode stack_topmost_terminal(Stack* stack, StackElem* topmost_terminal) {
  for (StackElem* elem = stack->top; elem != NULL; elem = elem->next) {  // prochazime zasobnik
    if (elem->kind == ELEM_TERMINAL) {
      *topmost_terminal = *elem;
      topmost_terminal->next = NULL;
      return ERR_OK;
    }
  }
  return ERR_INTERNAL;
}

/**
 * @brief inserts the handle element directly above the terminal element closest to the top
 *
 * @param[in,out] stack stack to modify
 * @return ERR_OK on success, ERR_INTERNAL on alloc failure or if terminal element is not found
 */
static ErrorCode stack_insert_handle(Stack* stack) {
  StackElem* prev_elem = NULL;
  StackElem* topmost_terminal = NULL;
  for (StackElem* elem = stack->top; elem != NULL; elem = elem->next) {  // prochazime zasobnik
    if (elem->kind == ELEM_TERMINAL) {
      topmost_terminal = elem;
      break;
    }
    prev_elem = elem;
  }
  if (topmost_terminal == NULL) {
    return ERR_INTERNAL;
  }

  StackElem* handle_elem = (StackElem*)malloc(sizeof(StackElem));
  if (handle_elem == NULL) {
    return ERR_INTERNAL;
  }
  handle_elem->kind = ELEM_HANDLE;
  handle_elem->next = topmost_terminal;
  if (prev_elem == NULL) {  // na vrcholu
    stack->top = handle_elem;
  } else {
    prev_elem->next = handle_elem;
  }
  return ERR_OK;
}

/**
 * @brief tests whether the stack is empty
 *
 * @param[in] stack stack to test
 * @return true if the stack is empty, false if not
 */
static bool stack_is_empty(const Stack* stack) { return (stack->top == NULL); }

/**
 * @brief removes all elements from the stack
 *
 * also frees expression tree if the element is an expression node (needed for cleanup on error)
 *
 * @param[in,out] stack stack to clear
 */
static void stack_clear(Stack* stack) {
  while (!stack_is_empty(stack)) {  // prochazime zasobnik
    if (stack->top->kind == ELEM_EXPR_NODE) {
      ast_expr_destroy(stack->top->data.elem_expr_node.expr_node);
    }
    stack_pop(stack);
  }
}

// Token conversion functions

/**
 * @brief converts a token type to a terminal class of the precedence table
 *
 * @param[in] type token type from the scanner
 * @param[in] prev_operand_or_rparen true if the previous token was an operand or ')'
 * @return terminal class of the token
 */
static TableTerminalClass token_to_terminal_class(TokenType type, bool prev_operand_or_rparen) {
  switch (type) {
    // unarni - nebo binarni + -
    case TOKEN_MINUS:
      if (prev_operand_or_rparen) {
        return TCLASS_ADD_SUB;
      } else {
        return TCLASS_NEG;
      }

    // * /
    case TOKEN_MUL:
    case TOKEN_DIV:
      return TCLASS_MUL_DIV;

    // + -
    case TOKEN_PLUS:
      return TCLASS_ADD_SUB;

    // < <= > >=
    case TOKEN_LT:
    case TOKEN_LE:
    case TOKEN_GT:
    case TOKEN_GE:
      return TCLASS_ORDERING;

    // == !=
    case TOKEN_EQ:
    case TOKEN_NEQ:
      return TCLASS_EQUALITY;

    // (
    case TOKEN_LPAR:
      return TCLASS_LPAREN;

    // )
    case TOKEN_RPAR:
      return TCLASS_RPAREN;

    // i
    case TOKEN_IDENTIFIER:
    case TOKEN_INT_LITERAL:
    case TOKEN_DOUBLE_LITERAL:
    case TOKEN_STRING_LITERAL:
    case TOKEN_KW_TRUE:
    case TOKEN_KW_FALSE:
      return TCLASS_ID;

    // !
    case TOKEN_NOT:
      return TCLASS_NOT;

    // &&
    case TOKEN_AND:
      return TCLASS_AND;

    // ||
    case TOKEN_OR:
      return TCLASS_OR;

    // $
    default:
      return TCLASS_EXPR_END;
  }
}

/**
 * @brief converts a token type to an AST Operator
 *
 * @param[in] type token type from the scanner
 * @param[in] terminal_class terminal class of the token
 * @param[out] op the AST Operator
 * @return ERR_OK on success, ERR_SYNTAX if the token is not an operator
 */
static ErrorCode token_to_operator(TokenType type, TableTerminalClass terminal_class,
                                   Operator* op) {
  switch (type) {
    case TOKEN_MINUS:
      if (terminal_class == TCLASS_NEG) {
        *op = OP_NEG;
      } else {
        *op = OP_SUB;
      }
      return ERR_OK;
    case TOKEN_MUL:
      *op = OP_MUL;
      return ERR_OK;
    case TOKEN_DIV:
      *op = OP_DIV;
      return ERR_OK;
    case TOKEN_PLUS:
      *op = OP_ADD;
      return ERR_OK;
    case TOKEN_LT:
      *op = OP_LT;
      return ERR_OK;
    case TOKEN_LE:
      *op = OP_LE;
      return ERR_OK;
    case TOKEN_GT:
      *op = OP_GT;
      return ERR_OK;
    case TOKEN_GE:
      *op = OP_GE;
      return ERR_OK;
    case TOKEN_EQ:
      *op = OP_EQ;
      return ERR_OK;
    case TOKEN_NEQ:
      *op = OP_NE;
      return ERR_OK;
    case TOKEN_NOT:
      *op = OP_NOT;
      return ERR_OK;
    case TOKEN_AND:
      *op = OP_AND;
      return ERR_OK;
    case TOKEN_OR:
      *op = OP_OR;
      return ERR_OK;
    default:
      return ERR_SYNTAX;
  }
}

// Reduction function

// 1 prvek
// 14: E -> i

// 2 prvky
// 1:  E -> -E
// 13: E -> ()
// 15: E -> !E

// 3 prvky
// 2:  E -> E * E
// 3:  E -> E / E
// 4:  E -> E + E
// 5:  E -> E - E
// 6:  E -> E < E
// 7:  E -> E <= E
// 8:  E -> E > E
// 9:  E -> E >= E
// 10: E -> E == E
// 11: E -> E != E
// 12: E -> (E)
// 16: E -> E && E
// 17: E -> E || E

/**
 * @brief reduces elements above the topmost handle element into one expression node element
 *
 * on any error the caller cleans up the stack
 *
 * @param[in,out] stack stack to modify
 * @return ERR_OK on success, ERR_SYNTAX if no rule matches, ERR_INTERNAL on missing handle or alloc failure
 */
static ErrorCode reduce(Stack* stack) {
  StackElem reduce_elems[3];  // pro otoceni poradi
  int elem_count = 0;         // pocet prvku nad prvkem handle
  StackElem* elem = stack->top;
  while (elem != NULL && elem->kind != ELEM_HANDLE) {
    if (elem_count < 3) {
      reduce_elems[elem_count] = *elem;
    }
    elem_count++;
    elem = elem->next;
  }
  if (elem == NULL) {
    return ERR_INTERNAL;
  }
  if (elem_count > 3) {  // nad prvkem handle vice nez 3 prvky
    return ERR_SYNTAX;
  }

  // otoceni poradi prvku (ze zasobniku jsou opacne)
  if (elem_count == 2) {
    StackElem temp = reduce_elems[0];
    reduce_elems[0] = reduce_elems[1];
    reduce_elems[1] = temp;
  } else if (elem_count == 3) {
    StackElem temp = reduce_elems[0];
    reduce_elems[0] = reduce_elems[2];
    reduce_elems[2] = temp;
  }

  ExprNode* new_expr_node = NULL;  // pro novy uzel
  ErrorCode error_code = ERR_SYNTAX;

  if (elem_count == 1 && stack->top->kind == ELEM_TERMINAL &&
      stack->top->data.elem_terminal.terminal_class == TCLASS_ID) {  // 14: E -> i

    if (stack->top->data.elem_terminal.token.type == TOKEN_IDENTIFIER) {
      error_code =
          ast_expr_create_variable(stack->top->data.elem_terminal.token.str,
                                   stack->top->data.elem_terminal.token.line, &new_expr_node);
    } else if (stack->top->data.elem_terminal.token.type == TOKEN_INT_LITERAL) {
      error_code = ast_expr_create_int(stack->top->data.elem_terminal.token.value.i,
                                       stack->top->data.elem_terminal.token.line, &new_expr_node);
    } else if (stack->top->data.elem_terminal.token.type == TOKEN_DOUBLE_LITERAL) {
      error_code =
          ast_expr_create_double(stack->top->data.elem_terminal.token.value.d,
                                 stack->top->data.elem_terminal.token.line, &new_expr_node);
    } else if (stack->top->data.elem_terminal.token.type == TOKEN_STRING_LITERAL) {
      error_code =
          ast_expr_create_string(stack->top->data.elem_terminal.token.str,
                                 stack->top->data.elem_terminal.token.line, &new_expr_node);
    } else if (stack->top->data.elem_terminal.token.type == TOKEN_KW_TRUE) {
      error_code =
          ast_expr_create_bool(true, stack->top->data.elem_terminal.token.line, &new_expr_node);
    } else if (stack->top->data.elem_terminal.token.type == TOKEN_KW_FALSE) {
      error_code =
          ast_expr_create_bool(false, stack->top->data.elem_terminal.token.line, &new_expr_node);
    }
  } else if (elem_count == 2 && reduce_elems[0].kind == ELEM_TERMINAL &&
             (reduce_elems[0].data.elem_terminal.terminal_class == TCLASS_NEG ||
              reduce_elems[0].data.elem_terminal.terminal_class == TCLASS_NOT) &&
             reduce_elems[1].kind == ELEM_EXPR_NODE) {  // 1: E -> -E, 15: E -> !E
    Operator unary_op;
    error_code = token_to_operator(reduce_elems[0].data.elem_terminal.token.type,
                                   reduce_elems[0].data.elem_terminal.terminal_class, &unary_op);
    if (error_code == ERR_OK) {
      error_code =
          ast_expr_create_unary(unary_op, reduce_elems[1].data.elem_expr_node.expr_node,
                                reduce_elems[0].data.elem_terminal.token.line, &new_expr_node);
    }
  } else if (elem_count == 2 && reduce_elems[0].kind == ELEM_TERMINAL &&
             reduce_elems[0].data.elem_terminal.terminal_class == TCLASS_LPAREN &&
             reduce_elems[1].kind == ELEM_TERMINAL &&
             reduce_elems[1].data.elem_terminal.terminal_class == TCLASS_RPAREN) {  //  13: E -> ()

    error_code =
        ast_expr_create_unit(reduce_elems[0].data.elem_terminal.token.line, &new_expr_node);
  } else if (elem_count == 3 && reduce_elems[0].kind == ELEM_EXPR_NODE &&
             reduce_elems[1].kind == ELEM_TERMINAL &&
             reduce_elems[1].data.elem_terminal.terminal_class != TCLASS_NEG &&
             reduce_elems[1].data.elem_terminal.terminal_class != TCLASS_NOT &&
             reduce_elems[2].kind == ELEM_EXPR_NODE) {  // 2-11, 16-17: E -> E binary_op E

    Operator binary_op;
    error_code = token_to_operator(reduce_elems[1].data.elem_terminal.token.type,
                                   reduce_elems[1].data.elem_terminal.terminal_class, &binary_op);
    if (error_code == ERR_OK) {
      error_code =
          ast_expr_create_binary(binary_op, reduce_elems[0].data.elem_expr_node.expr_node,
                                 reduce_elems[2].data.elem_expr_node.expr_node,
                                 reduce_elems[1].data.elem_terminal.token.line, &new_expr_node);
    }
  } else if (elem_count == 3 && reduce_elems[0].kind == ELEM_TERMINAL &&
             reduce_elems[0].data.elem_terminal.terminal_class == TCLASS_LPAREN &&
             reduce_elems[1].kind == ELEM_EXPR_NODE && reduce_elems[2].kind == ELEM_TERMINAL &&
             reduce_elems[2].data.elem_terminal.terminal_class == TCLASS_RPAREN) {  // 12: E -> (E)

    new_expr_node = reduce_elems[1].data.elem_expr_node.expr_node;
    error_code = ERR_OK;
  }

  if (error_code != ERR_OK) {
    return error_code;
  }

  for (int i = 0; i <= elem_count; i++) {  // redukovane prvky i prvek handle
    stack_pop(stack);
  }

  StackElem new_elem;
  new_elem.kind = ELEM_EXPR_NODE;
  new_elem.next = NULL;
  new_elem.data.elem_expr_node.expr_node = new_expr_node;

  error_code = stack_push(stack, new_elem);
  if (error_code != ERR_OK) {
    ast_expr_destroy(new_expr_node);
    return error_code;
  }
  return ERR_OK;
}

// Shift function

/**
 * @brief reads the next token and pushes it on the stack
 *
 * on error the caller cleans up the stack
 *
 * @param[in] input source file opened for reading
 * @param[in,out] stack stack to modify
 * @param[in] next_elem_tclass terminal class of the next token
 * @return ERR_OK on success, ERR_INTERNAL on alloc error
 */
static ErrorCode shift(FILE* input, Stack* stack, TableTerminalClass next_elem_tclass) {
  StackElem new_elem;
  new_elem.kind = ELEM_TERMINAL;
  new_elem.next = NULL;
  new_elem.data.elem_terminal.terminal_class = next_elem_tclass;
  new_elem.data.elem_terminal.token = get_token(input, EOL_EXPR);

  ErrorCode error_code = stack_push(stack, new_elem);
  if (error_code != ERR_OK) {
    free_token(&new_elem.data.elem_terminal.token);
    return error_code;
  }
  return ERR_OK;
}

// Main expression precedence syntactic analysis function

ErrorCode expression_syntactic(FILE* input, ExprNode** expr_node) {
  if (input == NULL || expr_node == NULL) {
    return ERR_INTERNAL;
  }

  *expr_node = NULL;

  Stack stack;
  stack_init(&stack);

  // na dno zasobniku '$'
  StackElem bottom_elem;
  bottom_elem.kind = ELEM_TERMINAL;
  bottom_elem.next = NULL;
  bottom_elem.data.elem_terminal.terminal_class = TCLASS_EXPR_END;
  bottom_elem.data.elem_terminal.token.type = TOKEN_EOF;
  bottom_elem.data.elem_terminal.token.line = 0;
  bottom_elem.data.elem_terminal.token.str = NULL;

  ErrorCode error_code = stack_push(&stack, bottom_elem);

  bool prev_operand_or_rparen = false;  // false - unarni, true - binarni operator

  while (error_code == ERR_OK) {
    StackElem topmost_terminal;  // radek tabuky
    error_code = stack_topmost_terminal(&stack, &topmost_terminal);

    if (error_code == ERR_OK) {
      Token peeked_token = peek_token(input, EOL_EXPR);
      TableTerminalClass peeked_tclass =
          token_to_terminal_class(peeked_token.type, prev_operand_or_rparen);  // sloupec tabulky
      free_token(&peeked_token);                                               // kopie z peek_token

      // uspech - na zasobniku "$ E" (bottom top)
      if (peeked_tclass == TCLASS_EXPR_END && stack.top != NULL &&
          stack.top->kind == ELEM_EXPR_NODE && stack.top->next != NULL &&
          stack.top->next->kind == ELEM_TERMINAL && stack.top->next->next == NULL) {
        *expr_node = stack.top->data.elem_expr_node.expr_node;
        stack_pop(&stack);  //  E
        stack_pop(&stack);  // '$'
        return ERR_OK;
      }

      // podle precedencni tabulky
      TableCell operation =
          PREC_TABLE[topmost_terminal.data.elem_terminal.terminal_class][peeked_tclass];

      if (operation == LES) {
        error_code = stack_insert_handle(&stack);  // '<' nad topmost terminal
        if (error_code == ERR_OK) {
          error_code = shift(input, &stack, peeked_tclass);
        }
        if (error_code == ERR_OK) {
          prev_operand_or_rparen =
              (peeked_tclass == TCLASS_ID || peeked_tclass == TCLASS_RPAREN);  // pro dalsi token
        }
      } else if (operation == EQL) {
        error_code = shift(input, &stack, peeked_tclass);
        if (error_code == ERR_OK) {
          prev_operand_or_rparen =
              (peeked_tclass == TCLASS_ID || peeked_tclass == TCLASS_RPAREN);  // pro dalsi token
        }
      } else if (operation == GRT) {
        error_code = reduce(&stack);
      } else {  // EMP
        error_code = ERR_SYNTAX;
      }
    }
  }

  // chyba
  stack_clear(&stack);
  return error_code;
}