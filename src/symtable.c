/**
 * IFJ26
 * @file symtable.c
 *
 * @brief symbol table implementation - hash table with open addressing, stack scoping
 * @author David Otevřel(xotevrd00)
 */

#include "symtable.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define INIT_TABLE_SIZE 8  // 2ˆ3

//TODO: DELETED state shouldn't(?) be necessary because of scopes
typedef enum BucketState { BUCKET_EMPTY = 0, BUCKET_OCCUPIED, BUCKET_DELETED } BucketState;

// bucket = indexes of the hash table array + metadata (the where and in what state)
// symbol = actual data the bucket holds (the what)
typedef struct Bucket {
  Symbol* symbol;  // name (=key) accessible by 'bucket->symbol->name'
  // TODO: store hash after it is (re)calculated, compare instead of strcmp
  BucketState state;
} Bucket;

/**
 * @brief hash table with open addressing, which holds symbols of one scope
 */
typedef struct ScopeTable ScopeTable;
struct ScopeTable {
  Bucket* buckets;         /**< 1D array of buckets */
  size_t capacity;         /**< buckets currently allocated */
  size_t num_occupied;     /**< buckets that hold a symbol */
  size_t num_tombstones;   /**< tombstones after deletion */
  ScopeTable* prev;        /**< parent scope (SLL) */
  ScopeTable* saved_scope; /**< last active scope before enter_func() */
  Symbol* saved_func;      /**< last active function before enter_func() */
};

/** scopes implemented via SLL stack of ScopeTable* */
struct SymTable {
  ScopeTable* global_table;  /**< =first */
  ScopeTable* current_table; /**< =active */
  Symbol* current_function;  /**< NULL in global, or symbol of function being analyzed */
  int count;                 /**< number of scopes */
  int var_id_counter;        /**< incrementing counter for variable unique_id */
};

/**
 * @brief frees any allocated resources of a symbol
 * 
 * @param[in] symbol symbol to be destroyed
 */
static void symbol_destroy(Symbol* symbol) {
  if (!symbol) return;

  free(symbol->name);

  if (symbol->kind == SYM_FUNC) {
    FuncData* function = &symbol->data.func;
    free(function->label);

    paramlists_destroy(&function->param_lists);

    for (size_t i = 0; i < function->local_count; i++) {
      symbol_destroy(function->locals[i]);
    }
    free(function->locals);

    free(function->receiver.name);
  }
  free(symbol);
}

/**
 * @brief initializes a single scope hash table
 */
static ScopeTable* scopetable_create(void) {
  ScopeTable* table = calloc(1, sizeof(ScopeTable));
  if (table == NULL) return NULL;

  table->capacity = INIT_TABLE_SIZE;
  table->buckets = calloc(table->capacity, sizeof(Bucket));
  if (table->buckets == NULL) {
    free(table);
    return NULL;
  }

  return table;
}

/**
 * @brief frees allocated resources of a single scope hash table
 */
static void scopetable_destroy(ScopeTable* table) {
  if (!table) return;

  if (table->prev == NULL) {
    // Symbols are free'd only when destroying global scope (global_table->prev == NULL)
    for (size_t i = 0; i < table->capacity; i++) {
      if (table->buckets[i].state == BUCKET_OCCUPIED) {
        symbol_destroy(table->buckets[i].symbol);
      }
    }
  }

  free(table->buckets);
  free(table);
}

/**
 * @brief helper which inserts bultin functions to the symtable
 * @param[in,out] table symtable which must be at the global scope
 * @return ERR_OK on success
 */
static ErrorCode insert_builtins(SymTable* table) {
  if (!table || !table->global_table || table->current_table != table->global_table ||
      table->current_function)
    return ERR_INTERNAL;

  static const struct {
    const char* name;
    BuiltinId id;
    DataType ret;
    Param params[4];
  } builtins[] = {
      {"print", BI_PRINT, TYPE_UNIT, {{"value", TYPE_ANY}}},
      {"readLine", BI_READLINE, TYPE_STRING, {{NULL, TYPE_UNKNOWN}}},
      {"readInt", BI_READINT, TYPE_INT, {{NULL, TYPE_UNKNOWN}}},
      {"readDouble", BI_READDOUBLE, TYPE_DOUBLE, {{NULL, TYPE_UNKNOWN}}},
      {"readBoolean", BI_READBOOLEAN, TYPE_BOOLEAN, {{NULL, TYPE_UNKNOWN}}},
      {"toStr", BI_TOSTR, TYPE_STRING, {{"value", TYPE_ANY}}},
      {"toInt", BI_TOINT, TYPE_INT, {{"value", TYPE_DOUBLE}}},
      {"strLength", BI_STRLENGTH, TYPE_INT, {{"value", TYPE_STRING}}},
      {"subStr",
       BI_SUBSTR,
       TYPE_STRING,
       {{"value", TYPE_STRING}, {"start", TYPE_INT}, {"end", TYPE_INT}}},
      {"ord", BI_ORD, TYPE_INT, {{"value", TYPE_STRING}, {"index", TYPE_INT}}},
      {"chr", BI_CHR, TYPE_STRING, {{"code", TYPE_INT}}},
  };

  // go through each element of builtins[] and insert a symbol from it's data
  for (size_t i = 0; i < sizeof(builtins) / sizeof(builtins[0]); i++) {
    Symbol* func_sym = NULL;
    ErrorCode err =
        symtable_insert_func(table, builtins[i].name, builtins[i].ret, false, &func_sym);
    if (err != ERR_OK) return err;

    // each builtin has only one paramlist
    ParamList* list = NULL;
    err = paramlists_add_empty(&func_sym->data.func.param_lists, &list);
    if (err != ERR_OK) return err;

    // add each param
    for (size_t j = 0; builtins[i].params[j].name != NULL; j++) {
      err = paramlist_add_param(list, builtins[i].params[j].name, builtins[i].params[j].type);
      if (err != ERR_OK) return err;
    }

    // set builtin flags
    func_sym->data.func.builtin = builtins[i].id;
    func_sym->data.func.analysis_state = ANALYSIS_DONE;
  }

  // insert members (Valmem)
  static const struct {
    DataType recv_type;
    const char* name;
    DataType ret;
    BuiltinId id;
  } valmems[] = {
      {TYPE_INT, "toString", TYPE_STRING, BI_TOSTR},
      {TYPE_DOUBLE, "toString", TYPE_STRING, BI_TOSTR},
      {TYPE_STRING, "toString", TYPE_STRING, BI_TOSTR},
      {TYPE_BOOLEAN, "toString", TYPE_STRING, BI_TOSTR},
      {TYPE_UNIT, "toString", TYPE_STRING, BI_TOSTR},
      {TYPE_DOUBLE, "toInt", TYPE_INT, BI_TOINT},
      {TYPE_DOUBLE, "floor", TYPE_DOUBLE, BI_FLOOR},
      {TYPE_STRING, "length", TYPE_INT, BI_STRLENGTH},
  };

  // insert members (Valmem)
  for (size_t i = 0; i < sizeof(valmems) / sizeof(valmems[0]); i++) {
    Symbol* mem_sym = NULL;
    ErrorCode err = symtable_add_ext(table, "value", valmems[i].recv_type, valmems[i].name,
                                     valmems[i].ret, &mem_sym);
    if (err != ERR_OK) return err;

    mem_sym->data.func.builtin = valmems[i].id;
    mem_sym->data.func.analysis_state = ANALYSIS_DONE;
  }

  return ERR_OK;
}

ErrorCode symtable_create(SymTable** out_table) {
  if (!out_table) return ERR_INTERNAL;

  *out_table = NULL;
  SymTable* table = calloc(1, sizeof(SymTable));
  if (table == NULL) return ERR_INTERNAL;

  ScopeTable* global_table = scopetable_create();
  if (global_table == NULL) {
    free(table);
    return ERR_INTERNAL;
  }

  table->global_table = global_table;
  table->current_table = global_table;
  table->count = 1;
  table->var_id_counter = 1;

  ErrorCode bi_err = insert_builtins(table);
  if (bi_err != ERR_OK) {
    symtable_destroy(table);
    return bi_err;
  }

  *out_table = table;
  return ERR_OK;
}

void symtable_destroy(SymTable* table) {
  if (!table) return;

  while (table->current_table != NULL) {
    ScopeTable* deleted_table = table->current_table;
    table->current_table =
        deleted_table->saved_scope ? deleted_table->saved_scope : deleted_table->prev;
    scopetable_destroy(deleted_table);
  }

  table->global_table = NULL;
  table->current_table = NULL;
  free(table);
}

/**
 * @brief implementation of the FNV-1a hash function
 * 
 * @param[in] name string to be hashed
 * @return calculated hash
 */
static uint64_t fnv1a_hash(const char* name) {
  static const uint64_t FNV_offset_basis = 0xcbf29ce484222325ULL;
  static const uint64_t FNV_prime = 0x100000001b3ULL;

  uint64_t hash = FNV_offset_basis;
  const unsigned char* byte = (const unsigned char*)name;  // signed chars would corrupt the hash

  for (; *byte; byte++) {
    hash = hash ^ *byte;
    hash = hash * FNV_prime;
  }

  return hash;
}

/**
 * @brief wrapper for the hash function, which converts it's output to the table's index range
 * 
 * @param[in] capacity current allocated capacity of the hash table
 * @param[in] name string to be hashed and used to index the table
 * @param[out] out_idx table index return
 * @return true on success, false on invalid args
 */
static bool get_probe_start_idx(size_t capacity, const char* name, size_t* out_idx) {
  if (capacity == 0 || name == NULL) {
    return false;
  }
  uint64_t hash = fnv1a_hash(name);

  // <=> %capacity (must be 2ˆn)
  *out_idx = (size_t)(hash & (capacity - 1));
  return true;
}

/**
 * @brief performs linear probing lookup for a matching symbol, or the best insertion-ready bucket
 * 
 * semantics of the returned bucket based on it's state:
 * - for insert:
 *    - OCCUPIED bucket with matching name => redefinition
 *    - EMPTY/(first)DELETED => insertion location
 * - for lookup:
 *    - OCCUPIED bucket with matching name => found
 *    - EMPTY/(first)DELETED => not found
 * - NULL only on incorrect args or memory errors
 *    - (a situation of matching OCCUPIED not found && no EMPTY/DELETED buckets present cannot happen due to resize/rehash)
 * 
 * @param[in] table single scope table
 * @param[in] name name of the symbol
 * @return pointer to a bucket (OCCUPIED if match found, EMPTY/(first)DELETED otherwise), NULL on errors
 */
static Bucket* perform_linear_probing(const ScopeTable* table, const char* name) {
  if (!table || table->capacity == 0 || !name) {
    return NULL;
  }

  Bucket* first_tombstone_bucket = NULL;
  size_t start_idx;
  if (!get_probe_start_idx(table->capacity, name, &start_idx)) return NULL;

  for (size_t i = 0; i < table->capacity; i++) {
    // <=> %capacity (must be 2ˆn)
    size_t current_idx = (start_idx + i) & (table->capacity - 1);
    Bucket* current_bucket = &(table->buckets[current_idx]);

    if (current_bucket->state == BUCKET_EMPTY) {
      return (first_tombstone_bucket) ? first_tombstone_bucket : current_bucket;
    }

    if (current_bucket->state == BUCKET_DELETED) {
      if (!first_tombstone_bucket) {
        first_tombstone_bucket = current_bucket;
      }
      continue;
    }

    if (current_bucket->state == BUCKET_OCCUPIED &&
        strcmp(current_bucket->symbol->name, name) == 0) {
      return current_bucket;
    }
  }

  // fallback if no empty bucket is found (should never happen due to resize)
  return first_tombstone_bucket;
}

/**
 * @brief resizes the table to 2x it's previous capacity
 * 
 * @param[in] table scope to be resized
 * @return true on success, false on alloc failure (=>ERR_INTERNAL by caller)
 */
static bool scopetable_resize(ScopeTable* table) {
  size_t old_capacity = table->capacity;
  Bucket* old_buckets = table->buckets;

  size_t new_num_occupied = 0;
  size_t new_capacity = old_capacity * 2;
  Bucket* new_buckets = calloc(new_capacity, sizeof(Bucket));
  if (!new_buckets) return false;

  for (size_t i = 0; i < old_capacity; i++) {
    if (old_buckets[i].state == BUCKET_OCCUPIED) {
      size_t start_idx;
      if (!get_probe_start_idx(new_capacity, old_buckets[i].symbol->name, &start_idx)) {
        free(new_buckets);
        return false;
      }

      for (size_t j = 0; j < new_capacity; j++) {
        // <=> %capacity (must be 2ˆn)
        size_t current_idx = (start_idx + j) & (new_capacity - 1);

        if (new_buckets[current_idx].state == BUCKET_EMPTY) {
          new_buckets[current_idx] = old_buckets[i];
          new_num_occupied++;
          break;
        }
      }
    }
  }
  table->buckets = new_buckets;
  table->capacity = new_capacity;
  table->num_occupied = new_num_occupied;
  table->num_tombstones = 0;

  free(old_buckets);
  return true;
}

/**
 * @brief inserts a generic symbol into the given scope
 * 
 * @param[in,out] table scope to be inserted into
 * @param[in] kind if symbol is a variable or a function (SYM_VAR/SYM_FUNC)
 * @param[in] name name of the symbol
 * @param[out] out_symbol pointer to inserted symbol
 * @return ERR_OK on success, ERR_REDEF if symbol already exists, ERR_INTERNAL on alloc failure
 */
static ErrorCode scopetable_insert(ScopeTable* table, SymbolKind kind, const char* name,
                                   Symbol** out_symbol) {
  if (!table || !name || !out_symbol) {
    return ERR_INTERNAL;
  }
  *out_symbol = NULL;

  // resize if inserted symbol would cross 2/3 load factor
  if ((table->num_occupied + table->num_tombstones + 1) * 3 > table->capacity * 2) {
    if (!scopetable_resize(table)) return ERR_INTERNAL;
  }

  Bucket* probing_result_bucket = perform_linear_probing(table, name);
  if (!probing_result_bucket) return ERR_INTERNAL;

  if (probing_result_bucket->state == BUCKET_OCCUPIED) {
    // probing returned OCCUPIED bucket with matching name => redefinition
    return ERR_REDEF;
  }

  // probing returned EMPTY/(first)DELETED bucket => insert there
  // allocate generic symbol (set only name+kind)
  Symbol* new_symbol = calloc(1, sizeof(Symbol));
  if (!new_symbol) return ERR_INTERNAL;
  new_symbol->kind = kind;
  new_symbol->name = malloc(strlen(name) + 1);
  if (!new_symbol->name) {
    free(new_symbol);
    return ERR_INTERNAL;
  }
  strcpy(new_symbol->name, name);

  if (probing_result_bucket->state == BUCKET_DELETED) {
    table->num_tombstones--;
  }
  table->num_occupied++;

  probing_result_bucket->symbol = new_symbol;
  probing_result_bucket->state = BUCKET_OCCUPIED;

  *out_symbol = new_symbol;

  return ERR_OK;
}

ErrorCode symtable_insert_var(SymTable* table, const char* name, DataType type, bool is_mutable,
                              Symbol** out_symbol) {
  if (out_symbol) *out_symbol = NULL;
  if (!table || !name || table->current_table == table->global_table || !table->current_function)
    return ERR_INTERNAL;

  FuncData* current_fdata = &table->current_function->data.func;
  // grow current function's Symbol** locals if needed
  if (current_fdata->local_count >= current_fdata->local_capacity) {
    size_t new_cap = current_fdata->local_capacity == 0 ? 4 : current_fdata->local_capacity * 2;
    Symbol** tmp = realloc(current_fdata->locals, new_cap * sizeof(Symbol*));
    if (!tmp) return ERR_INTERNAL;
    current_fdata->locals = tmp;
    current_fdata->local_capacity = new_cap;
  }

  // insert new variable into current scope + initialize
  Symbol* new_var = NULL;
  ErrorCode err = scopetable_insert(table->current_table, SYM_VAR, name, &new_var);
  if (err != ERR_OK) return err;

  new_var->data.var.type = type;
  new_var->data.var.is_mutable = is_mutable;
  new_var->data.var.unique_id = table->var_id_counter++;

  // append new variable to current_function's list of locals
  current_fdata->locals[current_fdata->local_count++] = new_var;

  if (out_symbol) *out_symbol = new_var;
  return ERR_OK;
}

/**
 * @brief helper LABEL generation for function symbols
 * @param[in] name the function's name
 * @param[in] is_main true if function @main
 * @return LABEL string, NULL on allocation error
 */
static char* generate_func_label(const char* name, bool is_main) {
  // TODO: ask codegen if this label format is correct
  const char* fn_prefix = is_main ? "" : "fn";
  const char* fn_name = is_main ? "main" : name;

  char* label = malloc(strlen(fn_prefix) + strlen("$") + strlen(fn_name) + 1);
  if (!label) return NULL;
  sprintf(label, "%s$%s", fn_prefix, fn_name);
  return label;
}

ErrorCode symtable_insert_func(SymTable* table, const char* name, DataType return_type,
                               bool is_main, Symbol** out_symbol) {
  if (out_symbol) *out_symbol = NULL;
  if (!table || !name || table->current_table != table->global_table) return ERR_INTERNAL;

  char* label = generate_func_label(name, is_main);
  if (!label) return ERR_INTERNAL;

  Symbol* new_func = NULL;
  ErrorCode err = scopetable_insert(table->current_table, SYM_FUNC, name, &new_func);
  if (err != ERR_OK) {
    free(label);
    return err;
  }

  new_func->data.func.return_type = return_type;
  new_func->data.func.is_main = is_main;
  new_func->data.func.return_explicit = (return_type != TYPE_UNKNOWN);
  new_func->data.func.label = label;

  if (out_symbol) *out_symbol = new_func;
  return ERR_OK;
}

/**
 * @brief performs lookup for a symbol with matching name inside a single scope
 *
 * @param[in] table scope table to be searched in
 * @param[in] name name of symbol to find
 * @param[out] out_symbol passes found symbol through pointer
 * @return ERR_OK on success, ERR_UNDEF if not found
 */
static ErrorCode scopetable_lookup(const ScopeTable* table, const char* name, Symbol** out_symbol) {
  if (!table || table->capacity == 0 || !name || !out_symbol) {
    return ERR_INTERNAL;
  }
  *out_symbol = NULL;

  Bucket* probing_result_bucket = perform_linear_probing(table, name);
  if (!probing_result_bucket) return ERR_INTERNAL;

  if (probing_result_bucket->state == BUCKET_OCCUPIED) {
    // probing returned OCCUPIED bucket with matching name => return it
    *out_symbol = probing_result_bucket->symbol;
    return ERR_OK;
  }
  // probing returned EMPTY/(first)DELETED bucket => symbol undefined
  return ERR_UNDEF;
}

ErrorCode symtable_lookup_var(const SymTable* table, const char* name, Symbol** out_symbol) {
  if (out_symbol) *out_symbol = NULL;
  if (!table || !name) return ERR_INTERNAL;

  Symbol* found_var = NULL;

  for (ScopeTable* scope = table->current_table; scope->prev != NULL; scope = scope->prev) {
    ErrorCode err = scopetable_lookup(scope, name, &found_var);
    if (err != ERR_UNDEF) {
      if (out_symbol) *out_symbol = found_var;
      return err;
    }
  }
  return ERR_UNDEF;
}

ErrorCode symtable_lookup_func(const SymTable* table, const char* name, Symbol** out_symbol) {
  if (out_symbol) *out_symbol = NULL;
  if (!table || !name) return ERR_INTERNAL;

  Symbol* found_func = NULL;

  ErrorCode err = scopetable_lookup(table->global_table, name, &found_func);
  if (out_symbol) *out_symbol = found_func;
  return err;
}

ErrorCode symtable_scope_push(SymTable* table) {
  if (!table) return ERR_INTERNAL;

  ScopeTable* new_scope = scopetable_create();
  if (new_scope == NULL) return ERR_INTERNAL;

  new_scope->prev = table->current_table;
  table->current_table = new_scope;
  table->count++;
  return ERR_OK;
}

ErrorCode symtable_scope_pop(SymTable* table) {
  if (!table || !table->current_table || table->current_table == table->global_table ||
      table->current_table->saved_scope != NULL) {
    return ERR_INTERNAL;
  }

  ScopeTable* deleted_scope = table->current_table;
  table->current_table = deleted_scope->prev;
  table->count--;
  scopetable_destroy(deleted_scope);
  return ERR_OK;
}

ErrorCode symtable_func_take_params(Symbol* func_symbol, ParamLists* src_lists) {
  if (!func_symbol || func_symbol->kind != SYM_FUNC || !src_lists) return ERR_INTERNAL;

  FuncData* fdata = &func_symbol->data.func;
  if (fdata->param_lists.lists != NULL || fdata->param_lists.list_count != 0) return ERR_INTERNAL;

  // go through each Param across lists
  for (size_t a_idx = 0; a_idx < src_lists->list_count; a_idx++) {
    const ParamList* list_a = &src_lists->lists[a_idx];
    for (size_t a_param_idx = 0; a_param_idx < list_a->param_count; a_param_idx++) {
      const char* a_param_name = list_a->params[a_param_idx].name;
      if (!a_param_name) return ERR_INTERNAL;

      // check if name collides with existing extension reciever (EXTKW)
      if (fdata->is_extension) {
        if (strcmp(fdata->receiver.name, a_param_name) == 0) return ERR_REDEF;
      }

      // check if currently checked Param collides with any preceding Params (across previous+current lists)
      for (size_t b_idx = 0; b_idx <= a_idx; b_idx++) {
        const ParamList* list_b = &src_lists->lists[b_idx];
        size_t b_end = (a_idx == b_idx) ? a_param_idx : list_b->param_count;
        for (size_t b_param_idx = 0; b_param_idx < b_end; b_param_idx++) {
          const char* b_param_name = list_b->params[b_param_idx].name;
          if (strcmp(b_param_name, a_param_name) == 0) return ERR_REDEF;
        }
      }
    }
  }

  // transfer ownership from AST FuncDef to SymTable FuncData
  fdata->param_lists = *src_lists;
  // zero in AST FuncDef
  *src_lists = (ParamLists){0};
  return ERR_OK;
}

ErrorCode symtable_enter_func(SymTable* table, Symbol* func_symbol) {
  if (!table || !func_symbol || func_symbol->kind != SYM_FUNC) return ERR_INTERNAL;

  // create the function's body scope
  ScopeTable* body_scope = scopetable_create();
  if (!body_scope) return ERR_INTERNAL;
  body_scope->prev = table->global_table;
  // save pre-enter table state into it
  body_scope->saved_scope = table->current_table;
  body_scope->saved_func = table->current_function;

  table->current_table = body_scope;
  table->current_function = func_symbol;
  table->count++;

  FuncData* fdata = &func_symbol->data.func;

  // insert extension reciever if the entered function is an extension method (EXTKW)
  if (fdata->is_extension) {
    const Param* recv = &fdata->receiver;
    Symbol* out_sym = NULL;
    ErrorCode err = symtable_insert_var(table, recv->name, recv->type, false, &out_sym);
    if (err != ERR_OK) {
      symtable_leave_func(table);
      return err;
    }
    out_sym->data.var.is_param = true;
  }

  // insert params
  for (size_t i = 0; i < fdata->param_lists.list_count; i++) {
    ParamList* list = &fdata->param_lists.lists[i];
    for (size_t j = 0; j < list->param_count; j++) {
      const Param* param = &list->params[j];
      Symbol* out_sym = NULL;
      ErrorCode err = symtable_insert_var(table, param->name, param->type, false, &out_sym);
      if (err != ERR_OK) {
        symtable_leave_func(table);
        return err;
      }
      out_sym->data.var.is_param = true;
    }
  }

  return ERR_OK;
}

void symtable_leave_func(SymTable* table) {
  if (!table || table->current_table == table->global_table || !table->current_function) return;

  // pop scopes until the function's outermost scope (just before global)
  while (table->current_table != table->global_table && table->current_table->saved_scope == NULL) {
    ScopeTable* inner = table->current_table;
    table->current_table = inner->prev;
    table->count--;
    scopetable_destroy(inner);
  }

  // restore table state to what it was before entering function
  if (table->current_table != table->global_table) {
    ScopeTable* body_scope = table->current_table;
    table->current_table = body_scope->saved_scope;
    table->current_function = body_scope->saved_func;
    table->count--;
    scopetable_destroy(body_scope);
  }
}

Symbol* symtable_current_func(const SymTable* table) {
  if (!table || !table->current_function) return NULL;
  return table->current_function;
}

/**
 * @brief converts receiver DataType to a lowercase string (used for extension mangling)
 * @param[in] type type to convert
 * @return lowercase type name, NULL if type cant be an extension receiver
 */
static const char* ext_receiver_type_str(DataType type) {
  switch (type) {
    case TYPE_INT:
      return "int";
    case TYPE_DOUBLE:
      return "double";
    case TYPE_STRING:
      return "string";
    case TYPE_BOOLEAN:
      return "boolean";
    case TYPE_UNIT:
      return "unit";
    case TYPE_UNKNOWN:
    case TYPE_ANY:
    default:
      return NULL;
  }
}

/**
 * @brief creates the mangled name of extension methods ('__ext$<recv_type>_<name>')
 * @param[in] recv_type type of extension receiver
 * @param[in] name name of extension method
 * @return mangled name string, or NULL on failure
 */
static char* get_mangled_ext_name(DataType recv_type, const char* name) {
  const char* recv_type_str = ext_receiver_type_str(recv_type);
  if (!recv_type_str) return NULL;

  size_t mangle_len = strlen("__ext$") + strlen(recv_type_str) + strlen("_") + strlen(name);
  char* mangled_name = malloc(mangle_len + 1);
  if (!mangled_name) return NULL;

  sprintf(mangled_name, "__ext$%s_%s", recv_type_str, name);
  return mangled_name;
}

ErrorCode symtable_add_ext(SymTable* table, const char* recv_name, DataType recv_type,
                           const char* name, DataType return_type, Symbol** out_symbol) {
  if (out_symbol) *out_symbol = NULL;
  if (!table || !recv_name || !name) return ERR_INTERNAL;
  if (recv_type == TYPE_UNKNOWN || recv_type == TYPE_ANY) return ERR_TYPE;  //unsupported types

  // generate mangled name
  char* mangled_name = get_mangled_ext_name(recv_type, name);
  if (!mangled_name) return ERR_INTERNAL;

  // copy recv_name (so it can be assigned later)
  char* recv_name_copy = malloc(strlen(recv_name) + 1);
  if (!recv_name_copy) {
    free(mangled_name);
    return ERR_INTERNAL;
  }
  strcpy(recv_name_copy, recv_name);

  // insert as normal func with the mangled name
  Symbol* out_ext = NULL;
  ErrorCode err = symtable_insert_func(table, mangled_name, return_type, false, &out_ext);
  free(mangled_name);
  if (err != ERR_OK) {
    free(recv_name_copy);
    return err;
  }

  // assign remaining extension data
  out_ext->data.func.is_extension = true;
  out_ext->data.func.receiver.name = recv_name_copy;
  out_ext->data.func.receiver.type = recv_type;

  if (out_symbol) *out_symbol = out_ext;
  return ERR_OK;
}

ErrorCode symtable_find_ext(const SymTable* table, DataType recv_type, const char* name,
                            Symbol** out_symbol) {
  if (out_symbol) *out_symbol = NULL;
  if (!table || !name) return ERR_INTERNAL;
  if (recv_type == TYPE_ANY) return ERR_TYPE;       // unsupported type
  if (recv_type == TYPE_UNKNOWN) return ERR_UNDEF;  // type not yet resolved

  // generate mangled name
  char* mangled_name = get_mangled_ext_name(recv_type, name);
  if (!mangled_name) return ERR_INTERNAL;

  // lookup as regular func with the mangled name
  Symbol* found_ext = NULL;
  ErrorCode err = symtable_lookup_func(table, mangled_name, &found_ext);

  free(mangled_name);
  if (out_symbol) *out_symbol = found_ext;
  return err;
}

/* ==== functions (+helpers) for printing the symbol table (debug only) ==== */

static const char* convert_data_type_enum(DataType type) {
  switch (type) {
    case TYPE_UNKNOWN:
      return "TYPE_UNKNOWN";
    case TYPE_INT:
      return "TYPE_INT";
    case TYPE_DOUBLE:
      return "TYPE_DOUBLE";
    case TYPE_STRING:
      return "TYPE_STRING";
    case TYPE_UNIT:
      return "TYPE_UNIT";
    case TYPE_BOOLEAN:
      return "TYPE_BOOLEAN";
    case TYPE_ANY:
      return "TYPE_ANY";
  }
  return "<INVALID_DATA_TYPE>";
}

static const char* convert_analysis_state_enum(AnalysisState state) {
  switch (state) {
    case ANALYSIS_NONE:
      return "ANALYSIS_NONE";
    case ANALYSIS_IN_PROGRESS:
      return "ANALYSIS_IN_PROGRESS";
    case ANALYSIS_DONE:
      return "ANALYSIS_DONE";
  }
  return "<INVALID_ANALYSIS_STATE>";
}

static const char* convert_builtin_id_enum(BuiltinId builtin) {
  switch (builtin) {
    case BI_NONE:
      return "BI_NONE";
    case BI_PRINT:
      return "BI_PRINT";
    case BI_READLINE:
      return "BI_READLINE";
    case BI_READINT:
      return "BI_READINT";
    case BI_READDOUBLE:
      return "BI_READDOUBLE";
    case BI_READBOOLEAN:
      return "BI_READBOOLEAN";
    case BI_TOSTR:
      return "BI_TOSTR";
    case BI_TOINT:
      return "BI_TOINT";
    case BI_STRLENGTH:
      return "BI_STRLENGTH";
    case BI_SUBSTR:
      return "BI_SUBSTR";
    case BI_ORD:
      return "BI_ORD";
    case BI_CHR:
      return "BI_CHR";
    case BI_FLOOR:
      return "BI_FLOOR";
  }
  return "<INVALID_BUILTIN_ID>";
}

/* 
for transparency, print_symbol_data() was made with the help of llm (mainly for the formatting of print statements)
prompt: "<Symbol struct from symtable.h> make a function that nicely prints all data of the Symbol struct to stderr"
it (and the other dump functions) will only run in development, and never during the compiler's regular data pipeline (may be removed before submission)
*/
/**
 * @brief prints data of given symbol to stderr
 * @param[in] s symbol to print
 */
static void print_symbol_data(const Symbol* s) {
  const char* name = s->name ? s->name : "(null)";

  if (s->kind == SYM_VAR) {
    const VarData* v = &s->data.var;
    fprintf(stderr, "SYM_VAR  %s : %s (id: %d, is_mutable: %d, is_param: %d)\n", name,
            convert_data_type_enum(v->type), v->unique_id, v->is_mutable, v->is_param);
    return;
  }

  const FuncData* f = &s->data.func;
  fprintf(stderr,
          "SYM_FUNC %s -> %s (return_explicit: %d, label: %s)\n"
          "     ├─ flags        : state=%s, builtin_id=%s, is_main=%d, is_ext=%d\n"
          "     ├─ receiver     : %s : %s\n"
          "     ├─ paramlist(s) : %zu\n",
          name, convert_data_type_enum(f->return_type), f->return_explicit,
          f->label ? f->label : "(null)", convert_analysis_state_enum(f->analysis_state),
          convert_builtin_id_enum(f->builtin), f->is_main, f->is_extension,
          f->receiver.name ? f->receiver.name : "(null)", convert_data_type_enum(f->receiver.type),
          f->param_lists.list_count);

  for (size_t l = 0; l < f->param_lists.list_count; l++) {
    const ParamList* list = &f->param_lists.lists[l];
    fprintf(stderr, "     │    [%zu] (%zu param(s)): (", l, list->param_count);
    for (size_t p = 0; p < list->param_count; p++) {
      fprintf(stderr, "%s%s: %s", p ? ", " : "",
              list->params[p].name ? list->params[p].name : "(null)",
              convert_data_type_enum(list->params[p].type));
    }
    fprintf(stderr, ")\n");
  }

  fprintf(stderr, "     └─ locals   : %zu/%zu [", f->local_count, f->local_capacity);
  for (size_t l = 0; l < f->local_count; l++) {
    fprintf(stderr, "%s%p", l ? ", " : "", (void*)f->locals[l]);
  }
  fprintf(stderr, "]\n");
}

/**
 * @brief prints contents of given scope to stderr
 *
 * @param[in] table scope to print
 * @param[in] depth nesting level of the scope (global = 0)
 * @param[in] is_current true if this is the active scope
 */
static void scopetable_dump(const ScopeTable* table, int depth, bool is_current) {
  if (!table) return;

  const char* kind_tag;
  if (table->prev == NULL) {
    kind_tag = "GLOBAL";
  } else if (table->saved_scope != NULL) {
    kind_tag = "BODY";
  } else {
    kind_tag = "LOCAL";
  }
  const char* curr_tag = is_current ? ", CURRENT" : "";

  fprintf(stderr, "==== Scope [%d] (%s%s) (capacity: %zu, occupied: %zu, tombstones: %zu) ====\n",
          depth, kind_tag, curr_tag, table->capacity, table->num_occupied, table->num_tombstones);

  for (size_t i = 0; i < table->capacity; i++) {
    const Bucket* b = &table->buckets[i];
    fprintf(stderr, "[%zu] ", i);

    if (b->state == BUCKET_EMPTY) {
      fprintf(stderr, "<EMPTY>\n");
      continue;
    }
    if (b->state == BUCKET_DELETED) {
      fprintf(stderr, "<DELETED>\n");
      continue;
    }

    const Symbol* s = b->symbol;
    print_symbol_data(s);
  }
}

void symtable_dump(const SymTable* table) {
  if (!table || !table->current_table) return;

  const char* func_name = table->current_function ? table->current_function->name : "<global>";
  fprintf(stderr,
          "\n================ SymTable Dump (func: %s, total scopes: %d, var_id_counter: %d) "
          "================\n",
          func_name, table->count, table->var_id_counter);

  // compute depth along the active prev chain so GLOBAL is always [0],
  // even when another function's scopes are paused on-demand
  int depth = 0;
  for (const ScopeTable* s = table->current_table; s->prev != NULL; s = s->prev) {
    depth++;
  }

  const ScopeTable* scope = table->current_table;
  while (scope != NULL) {
    bool is_current = (scope == table->current_table);
    scopetable_dump(scope, depth, is_current);

    scope = scope->prev;
    depth--;
    if (scope != NULL) {
      fprintf(stderr, "\n");
    }
  }

  fprintf(stderr,
          "===============================================================================\n");
}