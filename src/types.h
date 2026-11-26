/**
 * IFJ26
 * @file types.h
 *
 * @brief definitions of types shared between multiple compiler modules
 * @author David Otevřel(xotevrd00)
 */
#ifndef TYPES_H
#define TYPES_H

#include <stddef.h>

#include "error.h"

/** @brief all data types of IFJ26 */
typedef enum DataType {
  TYPE_UNKNOWN = 0,  // implicit types to be evaluated by semantics
  TYPE_INT,
  TYPE_DOUBLE,
  TYPE_STRING,
  TYPE_UNIT,  // = void
  TYPE_BOOLEAN,
  TYPE_ANY  // parameters of built-in functions
} DataType;

/** @brief a single parameter (owns name) */
typedef struct Param {
  char* name;
  DataType type;
} Param;

/** @brief a single parameter list [a: Int, b: String, ...] */
typedef struct ParamList {
  Param* params;
  size_t param_capacity;
  size_t param_count;
} ParamList;

/** @brief full array of a function's parameter lists [(a: Int), (b: String), (), ...]*/
typedef struct ParamLists {
  ParamList* lists;
  size_t list_count;
  size_t list_capacity;
} ParamLists;

/**
 * @brief creates and adds a new Param to a ParamList
 * @param[in,out] list ParamList to add to
 * @param[in] name Param name
 * @param[in] type Param type
 * @return ERR_OK on success, ERR_INTERNAL on alloc failure or invalid args
 */
ErrorCode paramlist_add_param(ParamList* list, const char* name, DataType type);

/**
 * @brief frees each Param and the array itself
 * - the result is an empty ParamList: '()'
 * @param[in,out] list single ParamList, passes it back zeroed
 */
void paramlist_destroy(ParamList* list);

/**
 * @brief appends an empty ParamList: '()'
 * @param[in] lists ParamLists to add to
 * @param[out] out_list returned empty ParamList (to fill with add_param), may be NULL 
 * @return ERR_OK on success, ERR_INTERNAL on alloc failure or invalid args
 */
ErrorCode paramlists_add_empty(ParamLists* lists, ParamList** out_list);

/**
 * @brief adds an already built ParamList to ParamLists
 * @param[in] lists ParamLists to add to
 * @param[in] list built ParamList to be added
 * @return ERR_OK on success, ERR_INTERNAL on alloc failure or invalid args
 * (list ownership transfers on ERR_OK, the caller does paramlist_destroy() on error)
 */
ErrorCode paramlists_add_list(ParamLists* lists, ParamList list);

/**
 * @brief frees each ParamList and the array itself, zeroes the struct
 * @param[in] lists ParamLists to destroy
 */
void paramlists_destroy(ParamLists* lists);

#endif