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

#include "scanner.h"

// TODO enums for types, kinds, parameter descriptors
/*
 * data types as per the lang specifications
 */
typedef enum DataType {
  TYPE_UNKNOWN = 0,
  TYPE_INT,
  TYPE_DOUBLE,
  TYPE_STRING,
  TYPE_UNIT,  // prakticky void
  TYPE_BOOLEAN,
  TYPE_ANY
} DataType;

/*
 * whether a symbol is a variable or a function
 */
typedef enum SymbolKind { SYM_VAR, SYM_FUNC } SymbolKind;

/**
 * @brief states of function analysis
 *
 * a function without an explicit return type gets it's return type from it's
 * body, but a function can be called before it's definition.
 */
typedef enum AnalysisState {
  ANALYSIS_PENDING = 0,
  ANALYSIS_IN_PROGRESS,
  ANALYSIS_DONE
} AnalysisState;

/**
 *
 */
typedef struct VarInfo {
  DataType type;
  bool is_mutable;
  bool is_param;
  int id;
} var_info_t;

typedef struct FuncInfo {
  size_t param_count;
  DataType* param_types;
  char** param_names;

  DataType return_type;
  bool return_type_explicit;

  AnalysisState state;  //???

  bool is_builtin;
  bool is_main;

  void* decl;  //????
} func_info_t;

typedef struct Symbol {
  char* name;
  SymbolKind kind;
  union {
    var_info_t var;
    func_info_t func;
  };
} symbol_t;

// --- symtable interface ---
typedef struct SymTable symtable_t;

/**
 * @brief initializes a new symtable
 *
 * @param[in] init_capacity initial capacity of the symtable
 * @return pointer to the initialited symtable
 */
symtable_t* symtable_create(size_t init_capacity);

/**
 * @brief cleans up the table and any internally allocated resources
 *
 * @param[in] table pointer to the table to be destroyed
 */
void symtable_destroy(symtable_t* table);

/**
 * @brief inserts a new key to the symtable
 *
 * @param[in] table pointer to the table
 * @param[in] key key to be inserted
 */
symbol_t* symtable_insert(symtable_t* table, const char* key);

/**
 * @brief performs a symtable lookup
 *
 * @param[in] table pointer to the table
 * @param[in] key key to be searched for
 */
symbol_t* symtable_lookup(symtable_t* table, const char* key);

/**
 * @brief deletes the specified key from the symtable
 *
 * @param[in] table pointer to the table
 * @param[in] key key to be deleted
 */
bool symtable_delete(symtable_t* table, const char* key);

/**
 * @brief returns the size of the symtable
 *
 * @param[in] table pointer to the table
 */
size_t symtable_size(const symtable_t* table);

/**
 * @brief dumps all symbols into a stream (for debugging)
 *
 * @param[in] table pointer to the table
 */
void symtable_dump(const symtable_t* table);

#endif