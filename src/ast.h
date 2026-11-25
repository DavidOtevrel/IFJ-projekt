/**
 * IFJ26
 * @file ast.h
 *
 * @brief public type and function declarations for the AST
 * @author  Anna Svačinová (xsvacia00)
 *          Johana Zatloukalova (xzatloj00)
 *          David Otevřel (xotevrd00)
 */
#ifndef AST_H
#define AST_H

#include <stdbool.h>
#include <stddef.h>

#include "error.h"
#include "types.h"

/**
 * @brief forward declaration for symtable symbol
 */
typedef struct Symbol Symbol;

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

// Statement data types

/**
 * @brief kind of a statement node
 * selects the active member of StmtNode->data
 */
typedef enum StmtKind {
  STMT_VAR_DEF,  // val / var id [: type] = expression
  STMT_ASSIGN,   // id = expression
  STMT_EXPR,     // standalone expression or function call
  STMT_RETURN,   // return [expression]
  STMT_IF,       // if condition then block [else block]
  STMT_WHILE,    // while condition do block
  STMT_FOR       // CONTROL
} StmtKind;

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

// Statement nodes

typedef struct StmtNode StmtNode;  // for pointers to other nodes in a block

/**
 * @brief an indented block of statements
 * a one-line body (after then, else, do, =) is a block with one statement,
 * a block is never empty (an empty body is written as the expression "()")
 */
typedef struct Block {
  StmtNode** statements;  // array of pointers to the statements
  int statement_count;    // number of statements
  int statement_capacity;
} Block;

/** @brief a statement node */
struct StmtNode {
  StmtKind kind;  // which member of the union is active
  int line;       // line in the source code for error messages

  union {
    struct {
      bool is_mutable;  // true for var, false for val
      char* name;
      DataType type;  // declared type, TYPE_UNKNOWN if not written
      ExprNode* init;
      Symbol* sym;  // symbol of the variable, set by semantic analysis (not owned)
    } stmt_var_def;
    struct {
      char* name;
      ExprNode* value;
      Symbol* sym;  // symbol of the assigned variable, set by semantic analysis (not owned)
    } stmt_assign;
    struct {
      ExprNode* expr;
    } stmt_expr;
    struct {
      ExprNode* value;  // NULL for a standalone return
    } stmt_return;
    struct {
      ExprNode* condition;
      Block* then_block;
      Block* else_block;  // NULL if else is missing, "else if" is a block with one STMT_IF
    } stmt_if;
    struct {
      ExprNode* condition;
      Block* body;
    } stmt_while;

    // extension
    struct {
      char* var_name;     // control variable
      ExprNode* from;     // lower bound
      ExprNode* to;       // upper bound
      bool inclusive;     // true for "to", false for "until"
      ExprNode* step;     // "by", NULL if missing
      ExprNode** guards;  // array of guards "if condition", NULL if there are none
      int guard_count;    // number of guards
      Symbol* sym;        // symbol of the control variable, set by semantic analysis (not owned)
      Block* body;
    } stmt_for;
  } data;
};

// Function and program nodes

/** @brief a function definition */
typedef struct FuncDef {
  char* name;
  int line;      // line in the source code for error messages
  bool is_main;  // function annotated with @main
  Symbol* sym;   // symbol of the function (also of an extension method), set by semantic
                 // analysis (not owned)

  // EXTKW
  bool has_receiver;  // true for an extension method
  Param receiver;     // receiver (own copy), valid only if has_receiver is true

  // PARAMLISTS
  ParamList* param_lists;   // array of "()" - parameter lists
  size_t param_list_count;  // 0 = no list (def x: Int = ...), 1 = regular function

  DataType return_type;  // declared type, TYPE_UNKNOWN if not written
  Block* body;           // a one-line body is a block with one statement
} FuncDef;

/** @brief the whole program - function definitions in order of appearance */
typedef struct Program {
  FuncDef** functions;  // array of pointers to the functions (including extension methods)
  int function_count;   // number of functions
  int function_capacity;
} Program;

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

// Statement node creation functions

/**
 * @brief creates a variable definition node "val/var id [: type] = expression"
 *
 * @param[in] is_mutable true for var, false for val
 * @param[in] name name of the variable (copied)
 * @param[in] type declared type, TYPE_UNKNOWN if the type is not written in the source
 * @param[in] init initialization expression, taken over by the node
 * @param[in] line line number in the source code
 * @param[out] stmt_node pointer to the new node
 * @return ERR_OK on success, ERR_INTERNAL on alloc failure
 */
ErrorCode ast_stmt_create_var_def(bool is_mutable, const char* name, DataType type, ExprNode* init,
                                  int line, StmtNode** stmt_node);

/**
 * @brief creates an assignment node "id = expression"
 *
 * @param[in] name name of the variable (copied)
 * @param[in] value assigned expression, taken over by the node
 * @param[in] line line number in the source code
 * @param[out] stmt_node pointer to the new node
 * @return ERR_OK on success, ERR_INTERNAL on alloc failure
 */
ErrorCode ast_stmt_create_assign(const char* name, ExprNode* value, int line, StmtNode** stmt_node);

/**
 * @brief creates an expression statement node (also a standalone function call)
 *
 * @param[in] expr expression, taken over by the node
 * @param[in] line line number in the source code
 * @param[out] stmt_node pointer to the new node
 * @return ERR_OK on success, ERR_INTERNAL on alloc failure
 */
ErrorCode ast_stmt_create_expr(ExprNode* expr, int line, StmtNode** stmt_node);

/**
 * @brief creates a return statement node
 *
 * @param[in] value returned expression, NULL for a standalone return, taken over by the node
 * @param[in] line line number in the source code
 * @param[out] stmt_node pointer to the new node
 * @return ERR_OK on success, ERR_INTERNAL on alloc failure
 */
ErrorCode ast_stmt_create_return(ExprNode* value, int line, StmtNode** stmt_node);

/**
 * @brief creates an if statement node
 *
 * @param[in] condition condition, taken over by the node
 * @param[in] then_block first branch, taken over by the node
 * @param[in] else_block second branch, NULL if there is no else, taken over by the node
 * @param[in] line line number in the source code
 * @param[out] stmt_node pointer to the new node
 * @return ERR_OK on success, ERR_INTERNAL on alloc failure
 */
ErrorCode ast_stmt_create_if(ExprNode* condition, Block* then_block, Block* else_block, int line,
                             StmtNode** stmt_node);

/**
 * @brief creates a while statement node
 *
 * @param[in] condition condition, taken over by the node
 * @param[in] body body of the loop, taken over by the node
 * @param[in] line line number in the source code
 * @param[out] stmt_node pointer to the new node
 * @return ERR_OK on success, ERR_INTERNAL on alloc failure
 */
ErrorCode ast_stmt_create_while(ExprNode* condition, Block* body, int line, StmtNode** stmt_node);

// extension
/**
 * @brief creates a for statement node "for var <- from to/until to [by step] [if guard]... do"
 *
 * @param[in] var_name name of the control variable (copied)
 * @param[in] from lower bound, taken over by the node
 * @param[in] to upper bound, taken over by the node
 * @param[in] inclusive true for "to", false for "until"
 * @param[in] step step, NULL if "by" is missing, taken over by the node
 * @param[in] guards array of guard expressions, NULL if none, taken over by the node
 * @param[in] guard_count number of guards
 * @param[in] body body of the loop, taken over by the node
 * @param[in] line line number in the source code
 * @param[out] stmt_node pointer to the new node
 * @return ERR_OK on success, ERR_INTERNAL on alloc failure
 */
ErrorCode ast_stmt_create_for(const char* var_name, ExprNode* from, ExprNode* to, bool inclusive,
                              ExprNode* step, ExprNode** guards, int guard_count, Block* body,
                              int line, StmtNode** stmt_node);

// Block, function and program creation functions

/**
 * @brief creates an empty block
 *
 * @param[out] block pointer to the new block
 * @return ERR_OK on success, ERR_INTERNAL on alloc failure
 */
ErrorCode ast_block_create(Block** block);

/**
 * @brief creates a function definition node
 *
 * @param[in] name name of the function (copied)
 * @param[in] is_main true for a function annotated with @main
 * @param[in] receiver receiver of an extension method, NULL for a regular function,
 *                     the structure and its name are copied (the caller keeps the original,
 *                     so one receiver can be used for several methods)
 * @param[in] param_lists array of parameter lists, NULL if none, taken over by the node
 * @param[in] param_list_count number of parameter lists
 * @param[in] return_type declared return type, TYPE_UNKNOWN if it is not written in the source
 * @param[in] body body of the function, taken over by the node
 * @param[in] line line number in the source code
 * @param[out] func pointer to the new node
 * @return ERR_OK on success, ERR_INTERNAL on alloc failure
 */
ErrorCode ast_func_create(const char* name, bool is_main, const Param* receiver,
                          ParamList* param_lists, int param_list_count, DataType return_type,
                          Block* body, int line, FuncDef** func);

/**
 * @brief creates an empty program
 *
 * @param[out] program pointer to the new program
 * @return ERR_OK on success, ERR_INTERNAL on alloc failure
 */
ErrorCode ast_program_create(Program** program);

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

/**
 * @brief adds a guard expression to an array of guards of a for statement
 *
 * @param[in,out] guards array of guard expressions (NULL when empty)
 * @param[in,out] guard_count number of guards in the array
 * @param[in] guard guard expression, taken over by the array
 * @return ERR_OK on success, ERR_INTERNAL on alloc failure
 */
ErrorCode ast_guards_add(ExprNode*** guards, int* guard_count, ExprNode* guard);

// Block, parameter and program addition functions

/**
 * @brief adds a statement to the end of a block
 *
 * @param[in,out] block block
 * @param[in] stmt_node statement, taken over by the block
 * @return ERR_OK on success, ERR_INTERNAL on alloc failure
 */
ErrorCode ast_block_add(Block* block, StmtNode* stmt_node);

/**
 * @brief adds a parameter to a parameter list
 *
 * @param[in,out] param_list parameter list from symtable.h (zero-initialized when empty)
 * @param[in] name name of the parameter (copied)
 * @param[in] type type of the parameter
 * @return ERR_OK on success, ERR_INTERNAL on alloc failure
 */
ErrorCode ast_paramlist_add(ParamList* param_list, const char* name, DataType type);

/**
 * @brief adds a parameter list to an array of parameter lists
 *
 * @param[in,out] param_lists array of parameter lists
 * @param[in,out] param_lists_capacity current capacity of the dynamic array
 * @param[in,out] param_list_count number of parameter lists in the array
 * @param[in] param_list parameter list, taken over by the array
 * @return ERR_OK on success, ERR_INTERNAL on alloc failure
 */
ErrorCode ast_paramlists_add(ParamList** param_lists, int* param_list_capacity,
                             int* param_list_count, ParamList param_list);

/**
 * @brief adds a function definition to the end of a program
 *
 * @param[in,out] program program
 * @param[in] func function definition, taken over by the program
 * @return ERR_OK on success, ERR_INTERNAL on alloc failure
 */
ErrorCode ast_program_add_func(Program* program, FuncDef* func);

// Expression tree destroy function

/**
 * @brief frees the expression tree
 *
 * @param[in] expr_node root of the tree, NULL is allowed
 */
void ast_expr_destroy(ExprNode* expr_node);

// Statement, block, function and program destroy functions
// the symbols (sym) belong to the symbol table and are never freed here

/**
 * @brief frees the statement including everything it owns
 *
 * @param[in] stmt_node statement, NULL is allowed
 */
void ast_stmt_destroy(StmtNode* stmt_node);

/**
 * @brief frees the contents of an argument list and zeroes it
 * 
 * @param[in] arg_list argument list
 */
void ast_arglist_destroy(ArgList* arg_list);

/**
 * @brief frees each argument list, and the structure itself
 */
void ast_arglists_destroy(ArgList* arg_lists, int arg_list_count);

/**
 * @brief frees the block including all its statements
 *
 * @param[in] block block, NULL is allowed
 */
void ast_block_destroy(Block* block);

/**
 * @brief frees the contents of a parameter list (not the structure itself) and zeroes it
 *
 * @param[in] param_list parameter list, NULL is allowed
 */
void ast_paramlist_destroy(ParamList* param_list);

/**
 * @brief frees each parameter list, and the structure itself
 */
void ast_paramlists_destroy(ParamList* param_lists, int param_list_count);

/**
 * @brief frees the function definition including its body and its own copy of the receiver name
 *
 * @param[in] func function definition, NULL is allowed
 */
void ast_func_destroy(FuncDef* func);

/**
 * @brief frees the program including all its functions
 *
 * @param[in] program program, NULL is allowed
 */
void ast_program_destroy(Program* program);

// Expression tree debug function

/**
 * @brief dumps the expression tree to stderr (for debugging)
 *
 * @param[in] expr_node root of the tree, NULL is allowed
 */
void ast_expr_dump(const ExprNode* expr_node);

#endif  // AST_H
