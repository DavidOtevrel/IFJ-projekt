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

#include "error.h"
#include "types.h"

/* ==== Data types ==== */

/**
 * @brief whether a symbol is a variable or a function
 * selects the active member of Symbol::data
 * */
typedef enum SymbolKind { SYM_VAR, SYM_FUNC } SymbolKind;

/* ==== Variable symbol data ==== */

/** @brief variable-specific symbol data */
typedef struct VarData {
  DataType type;  // var types cannot be overwritten after definition
  int unique_id;  // for codegen var name construction (LF/TF@<name>$<unique_id>)

  bool is_mutable;  // var => true; val, param, for-variable => false (err 7)
  bool is_param;
} VarData;

/* ==== Function symbol data ==== */

/** @brief state of return type analysis for a function */
typedef enum AnalysisState {
  ANALYSIS_NONE = 0,     // header known
  ANALYSIS_IN_PROGRESS,  // body being analysed
  ANALYSIS_DONE          // return type decided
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
  char* label;  // LABEL name for codegen

  DataType return_type;
  bool return_explicit;  // if func return type is in the header
  AnalysisState analysis_state;

  bool is_main;       // @main
  BuiltinId builtin;  // BI_NONE user created functions

  // PARAMLISTS
  ParamLists param_lists;

  // EXTKW
  bool is_extension;
  Param receiver;

  struct Symbol** locals;  // list of every declared local variable
  size_t local_count;
  size_t local_capacity;
} FuncData;

/* ==== Symbol struct ==== */

/** @brief a symbol, either a variable or a function */
typedef struct Symbol {
  char* name;
  SymbolKind kind;
  union {
    VarData var;
    FuncData func;
  } data;
} Symbol;

/* ==== Symtable interface ==== */

/** @brief symbol table struct */
typedef struct SymTable SymTable;

/* ==== Lifecycle functions ==== */

/**
 * @brief creates a symbol table with an empty global scope
 * @param[out] out_table pointer to the new table
 * @return ERR_OK on success, ERR_INTERNAL on alloc failure
 */
ErrorCode symtable_create(SymTable** out_table);

/**
 * @brief frees the table and any internally allocated resources
 * @param[in] table pointer to table to be destroyed
 */
void symtable_destroy(SymTable* table);

/* ==== Generic functions ==== */

/**
 * @brief inserts a new variable symbol (SYM_VAR) to the table
 * 
 * all symbol data set at insert
 * 
 * @param[in,out] table pointer to symtable
 * @param[in] name name of the variable
 * @param[in] type variable type (TYPE_UNKNOWN if implicit)
 * @param[in] is_mutable var = true, val = false
 * @param[out] out_symbol inserted symbol passed out via pointer (can be NULL)
 * @return ERR_OK on success, ERR_REDEF if symbol already exists, ERR_INTERNAL on alloc failure
 */
ErrorCode symtable_insert_var(SymTable* table, const char* name, DataType type, bool is_mutable,
                              Symbol** out_symbol);

/**
 * @brief inserts a new function symbol (SYM_FUNC) to the table
 * 
 * must use add_param_list() and add_param() afterwards to populate parameters
 * 
 * @param[in,out] table pointer to symtable
 * @param[in] name name of the function
 * @param[in] return_type return type (TYPE_UNKNOWN if implicit)
 * @param[in] is_main true if function is @main
 * @param[out] out_symbol inserted symbol passed out via pointer (can be NULL)
 * @return ERR_OK on success, ERR_REDEF if symbol already exists, ERR_INTERNAL on alloc failure
 */
ErrorCode symtable_insert_func(SymTable* table, const char* name, DataType return_type,
                               bool is_main, Symbol** out_symbol);

/**
 * @brief performs lookup for a variable with matching name
 *
 * walks from the table's current scope outwards to global (innermost match wins)
 *
 * @param[in] table pointer to symtable
 * @param[in] name name of symbol to find
 * @param[out] out_symbol pointer to found symbol
 * @return ERR_OK on success, ERR_UNDEF if not found
 */
ErrorCode symtable_lookup_var(const SymTable* table, const char* name, Symbol** out_symbol);

/**
 * @brief performs lookup for a function with matching name
 *
 * only searches the table's global scope
 *
 * @param[in] table pointer to symtable
 * @param[in] name name of symbol to find
 * @param[out] out_symbol pointer to found symbol
 * @return ERR_OK on success, ERR_UNDEF if not found
 */
ErrorCode symtable_lookup_func(const SymTable* table, const char* name, Symbol** out_symbol);

/* ==== Scopes ==== */

/**
 * @brief opens a new innermost scope
 *
 * (pushes new symtable to scope stack)
 * call when entering a nested code block (if/while/for)
 *
 * @param[in,out] table pointer to symtable
 * @return ERR_OK on success, ERR_INTERNAL on alloc failure
 */
ErrorCode symtable_scope_push(SymTable* table);

/**
 * @brief closes the innermost scope
 *
 * (pops the current symtable from scope stack)
 * names stop being visible, but remain reachable through locals
 *
 * @param[in,out] table pointer to symtable
 */
ErrorCode symtable_scope_pop(SymTable* table);

/* ==== Function bodies ==== */

/**
 * @brief begins analysis of a function body
 *
 * saves the current scope and function, creates the body scope with the global scope as its parent, declares the parameters
 *
 * @param[in,out] table pointer to symtable
 * @param[in] func_symbol symbol of function being stepped into (SYM_FUNC)
 * @return ERR_OK on success, ERR_INTERNAL on alloc failure
 */
ErrorCode symtable_enter_func(SymTable* table, Symbol* func_symbol);

/**
 * @brief ends analysis of a function body
 *
 * restores the state saved by the matching symtable_enter_func().
 *
 * @param[in,out] table pointer to symtable
 */
void symtable_leave_func(SymTable* table);

/**
 * @brief returns symbol of the function currently being analysed
 *
 * @param[in] table pointer to symtable
 * @return symbol of current function (SYM_FUNC), NULL outside a function body
 */
Symbol* symtable_current_func(const SymTable* table);

/* ==== Function header analysis (PARAMLISTS) ==== */

/**
 * @brief starts a new parameter list - one per each "()"
 *
 * @param[in,out] func_symbol symbol of the function (SYM_FUNC)
 * @return ERR_OK on success, ERR_INTERNAL on alloc failure
 */
ErrorCode symtable_func_add_param_list(Symbol* func_symbol);

/**
 * @brief appends a parameter to the most recently started parameter list
 *
 * @param[in,out] func_symbol symbol of the function (SYM_FUNC)
 * @param[in] name parameter name (copied)
 * @param[in] type parameter type
 * @return ERR_OK on success, ERR_REDEF if param collides with any other param across lists or ext receiver, ERR_INTERNAL on alloc failure
 */
ErrorCode symtable_func_add_param(Symbol* func_symbol, const char* name, DataType type);

/**
 * @brief validate all Params and transfer ownership of ParamLists from AST FuncDef -> SymTable FuncData
 * @param[in,out] func_symbol symbol of function to receive ParamLists
 * @param[in] src_lists FuncDef's ParamLists to transfer
 * @return  ERR_OK on success
 *          ERR_REDEF if any Param is a redefinition (betwen Params across lists or with ext receiver)
 *          ERR_INTERNAL on invalid args
 */
ErrorCode symtable_func_take_params(Symbol* func_symbol, ParamLists* src_lists);

/* ==== Extension methods (EXTKW) ==== */

/**
 * @brief declares an extension method, keyed by (receiver type, name)
 *
 * @param[in,out] table pointer to symtable
 * @param[in] recv_name name of extension receiver
 * @param[in] recv_type type of extension receiver
 * @param[in] name method name
 * @param[in] return_type return type (UNKNOWN if implicit)
 * @param[out] out_symbol new function symbol with is_extension set
 * @return ERR_OK on success, ERR_TYPE on unsupproted recv_type, ERR_REDEF if (recv_type, name) pair already exists, or ERR_INTERNAL
 */
ErrorCode symtable_add_ext(SymTable* table, const char* recv_name, DataType recv_type,
                           const char* name, DataType return_type, Symbol** out_symbol);

/**
 * @brief finds an extension method by receiver type and name
 *
 * @param[in] table pointer to symtable
 * @param[in] recv_type type of the receiver expression
 * @param[in] name method name
 * @param[out] out_symbol symbol of found method
 * @return ERR_OK on success, ERR_TYPE on unsupported recv_type, ERR_UNDEF if not found, or ERR_INTERNAL
 */
ErrorCode symtable_find_ext(const SymTable* table, DataType recv_type, const char* name,
                            Symbol** out_symbol);

/* ==== Tools ==== */

/**
 * @brief dumps all symbols into a stream (for debugging)
 *
 * @param[in] table pointer to the table
 */
void symtable_dump(const SymTable* table);

#endif