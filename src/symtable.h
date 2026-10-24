/**
 * IFJ26
 * @file symtable.h
 *
 * @brief public type and function declarations for working with the symtable
 * @author David Otevřel(xotevrd00)
 */
#ifndef SYMTABLE_H
#define SYMTABLE_H

#include <stdbool.h>
#include <stddef.h>

/* ==== Data types ==== */
// TODO maybe seperate types into "types.h"?
/** @brief all data types of IFJ26 */
typedef enum DataType {
  TYPE_UNKNOWN = 0,  // function hasnt been fully analyzed yet
  TYPE_INT,
  TYPE_DOUBLE,
  TYPE_STRING,
  TYPE_UNIT,  // = void
  TYPE_BOOLEAN,
  TYPE_ANY  // parameters of lang built-in functions
} DataType;

/**
 * @brief whether a symbol is a variable or a function
 * selects the active member of Symbol::is
 * */
typedef enum SymbolKind { SYM_VAR, SYM_FUNC } SymbolKind;

/* ==== Variable symbol data ==== */
/** @brief variable-specific symbol data */
typedef struct VarData {
  DataType type;  // var type cannot be overwritten after definition
  int unique_id;  // generated name for codegen (LF@name$<unique_id>)

  bool is_mutable;  // var => true; val, param, for-variable => false (error 7)
  bool is_param;
} VarData;

/* ==== Function symbol data ==== */
/** @brief a single parameter */
typedef struct Param {
  char* name;
  DataType type;
} Param;

/** @brief parameter list with parentheses (PARAMLISTS extension) */
typedef struct ParamList {
  Param* params;
  int count;
} ParamList;

/** @brief state of return type analysis for a function */
typedef enum AnalysisState {
  ANALYSIS_NONE = 0,     // header known
  ANALYSIS_IN_PROGRESS,  // body being analysed
  ANALYSIS_DONE          // return type found
} AnalysisState;

/**
 * @brief identifies a built-in function of IFJ26
 * useful for codegen, so it knows which built-in LABEL to jump to
 * */
typedef enum BuiltinId {
  BI_NONE = 0,  // user defined functions
  BI_PRINT,
  BI_READLINE,
  BI_READINT,
  BI_READDOUBLE,
  BI_READBOOLEAN,
  BI_TOSTR,
  BI_TOINT,
  BI_STRLENGTH,
  BI_SUBSTR,
  BI_ORD,
  BI_CHR
} BuiltinId;

/** @brief function-specific symbol data */
typedef struct FuncData {
  char* label;  // label name for codegen

  /* PARAMLISTS:
   * list_count == 0 -> def answer: Int (no parentheses)
   * list_count == 1 && lists[0].count==0 -> def foo(): Int
   * list_count > 1 -> def add(a: Int)(b: Int)
   */
  ParamList* lists;
  int list_count;
  int total_params;

  DataType return_type;
  bool return_explicit;  // if func return type is stated in header
  AnalysisState analysis_state;
  bool has_return;

  bool is_main;       //@main
  BuiltinId builtin;  // BI_NONE user created functions

  // EXKTW ???
  bool is_extension;
  Param receiver;

  struct FuncLocals* locals;  // func_local_* ???
} FuncData;

/* ==== Symbol struct ==== */
/** @brief a symbol, either a variable or a function */
typedef struct Symbol {
  char* name;
  SymbolKind kind;
  union {
    VarData var;
    FuncData func;
  } is;
} Symbol;

/* ==== Symtable interface ==== */
/** @brief symbol table struct */
typedef struct SymTable SymTable;

/* ==== Lifecycle functions ==== */
/**
 * @brief creates a symbol table with an empty global scope
 *
 * @return pointer to new table, NULL on allocation failure (err 99)
 */
SymTable* symtable_create();

/**
 * @brief frees the table and any internally allocated resources
 *
 * @param[in] table pointer to table to be destroyed
 */
void symtable_destroy(SymTable* table);

/* ==== Generic functions ==== */
/**
 * @brief declares a new, empty symbol in the current scope
 *
 * @param[in] table pointer to symtable
 * @param[in] kind kind of new symbol (var/func)
 * @param[in] name TODO
 * @return new symbol, or NULL on redeclaration (err 4)
 */
Symbol* symtable_declare(SymTable* table, SymbolKind kind, const char* name);

/**
 * @brief performs a lookup from current scope outwards to global
 * (innermost match wins)
 *
 * @param[in] table pointer to symtable
 * @param[in] name name to find
 * @return found symbol, NULL if no match (err 3)
 */
Symbol* symtable_lookup(const SymTable* table, const char* name);

/**
 * @brief performs a lookup in the current scope only
 *
 * @param[in] table pointer to symtable
 * @param[in] name name to find
 * @return found symbol, NULL if no match in current scope
 */
Symbol* symtable_lookup_local(const SymTable* table, const char* name);

/* ==== Scopes ==== */
/**
 * @brief opens a new innermost scope
 * (pushes new symtable to scope stack)
 * call when entering a nested code block (if/while/for)
 *
 * @param[in] table pointer to symtable
 */
void symtable_scope_push(SymTable* table);

/**
 * @brief closes the innermost scope
 * (pops the current symtable from scope stack)
 * names stop being visible, but remain reachable through func_local_count() and
 * func_local_at() ?????
 *
 * @param[in] table pointer to symtable
 */
void symtable_scope_pop(SymTable* table);

/* ==== Function bodies ==== */
/**
 * @brief begins analysis of a function body
 *
 * Saves the current scope and function, creates the body scope with the global
 * scope as its parent (not the previous current scope), and declares the
 * parameters (and the extension receiver) in it. May be nested to support
 * on-demand return type inference.
 *
 * @param[in] table pointer to symtable
 * @param func_symbol symbol of kind SYM_FUNC
 */
void symtable_enter_func(SymTable* table, Symbol* func_symbol);

/**
 * @brief Ends analysis of a function body
 * restores the state saved by the matching symtable_enter_func().
 *
 * @param table pointer to symtable
 */
void symtable_leave_func(SymTable* table);

/**
 * @brief returns symbol of the function currently being analysed
 *
 * @param[in] table pointer to symtable
 * @return function symbol, NULL outside a function body
 */
Symbol* symtable_current_func(const SymTable* table);

/* ==== Function header analysis ==== */
/**
 * @brief starts a new parameter list - one per each "()"
 * @param[in] func_symbol symbol of kind SYM_FUNC
 */
void symtable_func_add_param_list(Symbol* func_symbol);

/**
 * @brief appends a parameter to the most recently started parameter list
 *
 * @param func_symbol symbol of kind SYM_FUNC
 * @param name parameter name (copied)
 * @param type parameter type
 * @return false if the name already exists in any list of func_symbol (err 4)
 */
bool symtable_func_add_param(Symbol* func_symbol, const char* name,
                             DataType type);

/* ==== @main ==== */

/**
 * @brief returns symbol of function marked with @main
 *
 * @param[in] table pointer to symtable
 * @return function symbol of @main, NULL no @main found (err 3)
 */
Symbol* symtable_get_main(const SymTable* table);

/**
 * @brief marks a function symbol as the @main function
 *
 * @param[in] table pointer to symtable
 * @param[in] func_symbol symbol of kind SYM_FUNC
 * @return false if main already exists (err 4)
 */
bool symtable_set_main(SymTable* table, Symbol* func_symbol);

/* ==== Extension methods (EXTKW) ==== */
/**
 * @brief declares an extension method, keyed by (receiver type, name)
 *
 * @param table pointer to symtable
 * @param recv_type type of the extension receiver
 * @param name method name
 * @return new function symbol with is_extension set, NULL if the pair already
 * exists (err 4).
 */
Symbol* symtable_add_ext(SymTable* table, DataType recv_type, const char* name);

/**
 * @brief finds an extension method by receiver type and name
 *
 * @param table pointer to symtable
 * @param recv_type type of the receiver expression
 * @param name method name
 * @return function symbol of found method, NULL if it doesnt exist (err 3)
 */
Symbol* symtable_find_ext(const SymTable* t, DataType recv_type,
                          const char* name);

/* ==== Locals of a function (for DEFVARs) ==== */
/**
 * @brief returns number of local variables the function ever declared
 * (including it's parameters and variables from already-closed scopes)
 *
 * @param func_symbol function symbol
 * @return num of local variables
 */
int func_local_count(const Symbol* f);

/**
 * @brief returns the local variable at the given position in declaration order
 * @param func_symbol symbol of kind SYM_FUNC
 * @param index index in range <0, func_local_count(func_symbol)>
 * @return variable symbol
 */
Symbol* func_local_at(const Symbol* func_symbol, int index);

/* ==== Optional typed wrappers ==== */
/**
 * @brief Like symtable_lookup(), but returns NULL if the symbol is not a
 * function.
 * @param table symtable
 * @param name name to find
 */
Symbol* symtable_lookup_func(const SymTable* table, const char* name);

/**
 * @brief Like symtable_lookup(), but returns NULL if the symbol is not a
 * variable.
 * @param table symtable
 * @param name name to find
 */
Symbol* symtable_lookup_var(const SymTable* table, const char* name);

/* ==== Tools ==== */
/**
 * @brief dumps all symbols into a stream (for debugging)
 *
 * @param[in] table pointer to the table
 */
void symtable_dump(const SymTable* table);

#endif