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
  TYPE_ANY  // parameters of built-in functions
} DataType;

/**
 * @brief whether a symbol is a variable or a function
 * selects the active member of Symbol::is
 * */
typedef enum SymbolKind { SYM_VAR, SYM_FUNC } SymbolKind;

/* ==== Variable symbol data ==== */
/** @brief variable-specific symbol data */
typedef struct VarData {
  DataType type;  // var types cannot be overwritten after definition
  int unique_id;  // generated name for codegen (LF@<name>$<unique_id>)

  bool is_mutable;  // var => true; val, param, for-variable => false (err 7)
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
  ParamList* lists;
  int list_count;

  // EXTKW
  bool is_extension;
  Param receiver;

  struct Symbol** locals;  // list of every declared local variable
  int local_count;
  int local_capacity;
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
 *
 * @return pointer to new table, NULL on allocation failure (err 99)
 */
SymTable* symtable_create(void);

/**
 * @brief frees the table and any internally allocated resources
 *
 * @param[in] table pointer to table to be destroyed
 */
void symtable_destroy(SymTable* table);

/* ==== Generic functions ==== */
/**
 * @brief inserts a new symbol to the symtable
 *
 * @param[in] table pointer to symtable
 * @param[in] kind if symbol is a variable or a function (SYM_VAR/SYM_FUNC)
 * @param[in] name name of the symbol
 * @return new symbol, NULL on redeclaration (err 4)
 */
Symbol* symtable_insert(SymTable* table, SymbolKind kind, const char* name);

/**
 * @brief performs a lookup for symbol
 * SYM_VAR - current scope outwards to global (innermost match wins)
 * SYM_FUNC - global scope
 *
 * @param[in] table pointer to symtable
 * @param[in] kind if symbol is a variable or a function (SYM_VAR/SYM_FUNC)
 * @param[in] name name of symbol to find
 * @return found symbol, NULL if no match (err 3)
 */
Symbol* symtable_lookup(const SymTable* table, SymbolKind kind,
                        const char* name);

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
 * names stop being visible, but remain reachable through locals
 *
 * @param[in] table pointer to symtable
 */
void symtable_scope_pop(SymTable* table);

/* ==== Function bodies ==== */
/**
 * @brief begins analysis of a function body
 *
 * saves the current scope and function, creates the body scope with the global
 * scope as its parent, declares the parameters
 *
 * @param[in] table pointer to symtable
 * @param[in] func_symbol symbol of function being stepped into (SYM_FUNC)
 */
void symtable_enter_func(SymTable* table, Symbol* func_symbol);

/**
 * @brief ends analysis of a function body
 *
 * restores the state saved by the matching symtable_enter_func().
 *
 * @param[in] table pointer to symtable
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
 * @param[in] func_symbol symbol of the function (SYM_FUNC)
 */
void symtable_func_add_param_list(Symbol* func_symbol);

/**
 * @brief appends a parameter to the most recently started parameter list
 *
 * @param[in] func_symbol symbol of the function (SYM_FUNC)
 * @param[in] name parameter name (copied)
 * @param[in] type parameter type
 * @return false if the name already exists in any list of func_symbol (err 4)
 */
bool symtable_func_add_param(Symbol* func_symbol, const char* name,
                             DataType type);

/* ==== Extension methods (EXTKW) ==== */
/**
 * @brief declares an extension method, keyed by (receiver type, name)
 *
 * @param[in] table pointer to symtable
 * @param[in] recv_name name of extension receiver
 * @param[in] recv_type type of extension receiver
 * @param[in] name method name
 * @return new function symbol (SYM_FUNC) with is_extension set, NULL if the
 * pair already exists (err 4).
 */
Symbol* symtable_add_ext(SymTable* table, const char* recv_name,
                         DataType recv_type, const char* name);

/**
 * @brief finds an extension method by receiver type and name
 *
 * @param[in] table pointer to symtable
 * @param[in] recv_type type of the receiver expression
 * @param[in] name method name
 * @return symbol of found method (SYM_FUNC), NULL if it doesnt exist (err 3)
 */
Symbol* symtable_find_ext(const SymTable* t, DataType recv_type,
                          const char* name);

/* ==== Tools ==== */
/**
 * @brief dumps all symbols into a stream (for debugging)
 *
 * @param[in] table pointer to the table
 */
void symtable_dump(const SymTable* table);

#endif