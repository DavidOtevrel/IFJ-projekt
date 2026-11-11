/**
 * IFJ26
 * @file ast.h
 *
 * @brief public type and function declarations for the AST
 * @author Anna Svačinová (xsvacia00)
 */
#ifndef AST_H
#define AST_H

#include <stdbool.h>

#include "error.h"
#include "symtable.h"
#include "types.h"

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
  KIND_VARIABLE,
  KIND_BOOL,          // BOOLTHEN
  KIND_CALL,          // FUNEXP, PARAMLISTS
  KIND_IF,            // CONTROL
  KIND_MEMBER,        // VALMEM, EXTKW
  KIND_INTERP_STRING  // INTERPOLATEDS
} ExprNodeKind;

/** @brief variant of a member */
typedef enum MemberVariant {
  MEMBER_UNKNOWN,  // vychozi, prepise semanticka analyza
  MEMBER_TOSTRING,
  MEMBER_TOINT,
  MEMBER_FLOOR,
  MEMBER_LENGTH,
  MEMBER_EXTENSION
} MemberVariant;

// Expression nodes

typedef struct ExprNode ExprNode;  // pro ukazatele v uzlu na dalsi uzly

/** @brief arguments of a function call inside one pair of parentheses */
typedef struct ArgList {
  ExprNode** arguments;  // pole ukazatelu na argumenty
  int argument_count;    // pocet argumentu
} ArgList;

/** @brief an expression node */
struct ExprNode {
  ExprNodeKind kind;  // ktery clen v union aktivni
  DataType type;      // typ vysledku - semanticka analyza
  int line;           // radek ve zdrojovem kodu pro chybove hlaseni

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

    // rozsireni
    struct {
      bool truth_value;
    } kind_bool;
    struct {
      char* name;
      ArgList* arg_lists;  // ukazatel na pole "()" - seznamu argumentu
      int arg_list_count;  // pocet "()" za sebou
      Symbol* sym;         // ukazatel na zaznam v tabulce symbolu
    } kind_call;
    struct {
      ExprNode* condition;  // if(condition) - podminka, root pro podstrom
      ExprNode* then_expr;
      ExprNode* else_expr;
    } kind_if;
    struct {
      ExprNode* receiver;
      char* name;  // nazev clenu
      MemberVariant variant;
      ArgList* arg_lists;  // ukazatel na pole "()" - seznamu argumentu
      int arg_list_count;  // pocet "()" za sebou
      Symbol* sym;         // metoda (funkce) pro MEMBER_EXTENSION, jinak NULL
    } kind_member;
    struct {
      ExprNode** parts;  // pole ukazatelu na casti - KIND_STRING pro text, jinak vlozeny vyraz
      int part_count;
    } kind_interp_string;
  } data;
};

// Functions
// strings are copied, other pointers are taken over by the new node only if ERR_OK

// Expression node creation functions

/**
 * @brief creates an int literal node
 *
 * @param[in] value value of the literal
 * @param[in] line line number in the source code
 * @param[out] expr_node pointer to the new node
 * @return ERR_OK on success, ERR_INTERNAL on alloc failure
 */
ErrorCode ast_expr_create_int(long long value, int line, ExprNode** expr_node);

/**
 * @brief creates a double literal node
 *
 * @param[in] value value of the literal
 * @param[in] line line number in the source code
 * @param[out] expr_node pointer to the new node
 * @return ERR_OK on success, ERR_INTERNAL on alloc failure
 */
ErrorCode ast_expr_create_double(double value, int line, ExprNode** expr_node);

/**
 * @brief wraps an int expression in an int to double conversion
 *
 * @param[in] integer expression of type TYPE_INT, taken over by the node
 * @param[out] expr_node new node of type TYPE_DOUBLE
 * @return ERR_OK on success, ERR_INTERNAL on alloc failure
 */
ErrorCode ast_expr_create_int_to_double(ExprNode* integer, ExprNode** expr_node);

/**
 * @brief creates a string literal node
 *
 * @param[in] string_start the beginning of the decoded (copied) string
 * @param[in] line line number in the source code
 * @param[out] expr_node pointer to the new node
 * @return ERR_OK on success, ERR_INTERNAL on alloc failure
 */
ErrorCode ast_expr_create_string(const char* string_start, int line, ExprNode** expr_node);

/**
 * @brief creates a unit literal node "()"
 *
 * @param[in] line line number in the source code
 * @param[out] expr_node pointer to the new node
 * @return ERR_OK on success, ERR_INTERNAL on alloc failure
 */
ErrorCode ast_expr_create_unit(int line, ExprNode** expr_node);

/**
 * @brief creates a unary operator node
 *
 * @param[in] op operator
 * @param[in] operand operand, taken over by the node
 * @param[in] line line number in the source code
 * @param[out] expr_node pointer to the new node
 * @return ERR_OK on success, ERR_INTERNAL on alloc failure
 */
ErrorCode ast_expr_create_unary(Operator op, ExprNode* operand, int line, ExprNode** expr_node);

/**
 * @brief creates a binary operator node
 *
 * @param[in] op operator
 * @param[in] left_operand left operand, taken over by the node
 * @param[in] right_operand right operand, taken over by the node
 * @param[in] line line number in the source code
 * @param[out] expr_node pointer to the new node
 * @return ERR_OK on success, ERR_INTERNAL on alloc failure
 */
ErrorCode ast_expr_create_binary(Operator op, ExprNode* left_operand, ExprNode* right_operand,
                                 int line, ExprNode** expr_node);

/**
 * @brief creates a variable node
 *
 * @param[in] name name of the identifier (copied)
 * @param[in] line line number in the source code
 * @param[out] expr_node pointer to the new node
 * @return ERR_OK on success, ERR_INTERNAL on alloc failure
 */
ErrorCode ast_expr_create_variable(const char* name, int line, ExprNode** expr_node);

// rozsireni
/**
 * @brief creates a boolean literal node
 *
 * @param[in] truth_value truth value of the literal
 * @param[in] line line number in the source code
 * @param[out] expr_node pointer to the new node
 * @return ERR_OK on success, ERR_INTERNAL on alloc failure
 */
ErrorCode ast_expr_create_bool(bool truth_value, int line, ExprNode** expr_node);

/**
 * @brief creates a function call node
 *
 * @param[in] name name of the function (copied)
 * @param[in] arg_lists array of argument lists, taken over by the node
 * @param[in] arg_list_count number of argument lists
 * @param[in] line line number in the source code
 * @param[out] expr_node pointer to the new node
 * @return ERR_OK on success, ERR_INTERNAL on alloc failure
 */
ErrorCode ast_expr_create_call(const char* name, ArgList* arg_lists, int arg_list_count, int line,
                               ExprNode** expr_node);

/**
 * @brief creates an if expression node
 *
 * @param[in] condition condition, taken over by the node
 * @param[in] then_expr first branch, taken over by the node
 * @param[in] else_expr second branch, taken over by the node
 * @param[in] line line number in the source code
 * @param[out] expr_node pointer to the new node
 * @return ERR_OK on success, ERR_INTERNAL on alloc failure
 */
ErrorCode ast_expr_create_if(ExprNode* condition, ExprNode* then_expr, ExprNode* else_expr,
                             int line, ExprNode** expr_node);

/**
 * @brief creates a member access node
 *
 * @param[in] receiver receiver expression, taken over by the node
 * @param[in] name name of the member (copied)
 * @param[in] arg_lists array of argument lists, taken over by the node
 * @param[in] arg_list_count number of argument lists
 * @param[in] line line number in the source code
 * @param[out] expr_node pointer to the new node
 * @return ERR_OK on success, ERR_INTERNAL on alloc failure
 */
ErrorCode ast_expr_create_member(ExprNode* receiver, const char* name, ArgList* arg_lists,
                                 int arg_list_count, int line, ExprNode** expr_node);

/**
 * @brief creates an interpolated string node
 *
 * @param[in] parts parts of the string, taken over by the node
 * @param[in] part_count number of parts
 * @param[in] line line number in the source code
 * @param[out] expr_node pointer to the new node
 * @return ERR_OK on success, ERR_INTERNAL on alloc failure
 */
ErrorCode ast_expr_create_interp_string(ExprNode** parts, int part_count, int line,
                                        ExprNode** expr_node);

// Argument addition functions

/**
 * @brief adds an expression to an argument list
 *
 * @param[in,out] argument_list argument list
 * @param[in] expr_node expression (root of the expression tree), taken over by the list
 * @return ERR_OK on success, ERR_INTERNAL on alloc failure
 */
ErrorCode ast_arglist_add(ArgList* argument_list, ExprNode* expr_node);

/**
 * @brief adds an argument list to an array of argument lists
 *
 * @param[in,out] arg_lists array of argument lists
 * @param[in,out] arg_list_count number of argument lists in the array
 * @param[in] argument_list argument list, taken over by the array
 * @return ERR_OK on success, ERR_INTERNAL on alloc failure
 */
ErrorCode ast_arglists_add(ArgList** arg_lists, int* arg_list_count, ArgList argument_list);

// Expression tree destroy function

/**
 * @brief frees the expression tree
 *
 * @param[in] expr_node root of the tree, NULL is allowed
 */
void ast_expr_destroy(ExprNode* expr_node);

// Expression tree debug function

/**
 * @brief dumps the expression tree to stderr (for debugging)
 *
 * @param[in] expr_node root of the tree, NULL is allowed
 */
void ast_expr_dump(const ExprNode* expr_node);

#endif  // AST_H