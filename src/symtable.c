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

typedef enum BucketState { BUCKET_EMPTY = 0, BUCKET_OCCUPIED, BUCKET_DELETED } BucketState;

// bucket = indexes of the array + metadata (the where and in what state)
// symbol = the actual data inside a bucket (the what)
typedef struct Bucket {
  Symbol* symbol;  // name (=key) accessible by 'bucket->symbol->name'
  // TODO: store hash after it is (re)calculated, compare instead of strcmp
  BucketState state;
} Bucket;

struct SymTable {
  Bucket* buckets;        // 1D array of buckets
  size_t capacity;        // buckets currently allocated
  size_t num_occupied;    // only occupied buckets
  size_t num_tombstones;  // leftover tombstones after deletion
};

// TODO: move to structure holding scoped symtables
static int var_unique_id_counter = 1; /**< incrementing counter for variable unique_id */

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

    for (int i = 0; i < function->list_count; i++) {
      ParamList* list = &function->lists[i];

      for (int j = 0; j < list->count; j++) {
        free(list->params[j].name);
      }

      free(list->params);
    }

    free(function->lists);
    free(function->receiver.name);
    free(function->locals);  // locals themselves are not deleted (only the references)
  }
  free(symbol);
}

ErrorCode symtable_create(SymTable** out_table) {
  if (out_table == NULL) return ERR_INTERNAL;

  *out_table = NULL;
  SymTable* table = calloc(1, sizeof(SymTable));
  if (table == NULL) return ERR_INTERNAL;

  table->capacity = INIT_TABLE_SIZE;
  table->buckets = calloc(table->capacity, sizeof(Bucket));
  if (table->buckets == NULL) {
    free(table);
    return ERR_INTERNAL;
  }

  *out_table = table;
  return ERR_OK;
  // TODO: insert builtin functions
}

void symtable_destroy(SymTable* table) {
  if (table == NULL) return;

  for (size_t i = 0; i < table->capacity; i++) {
    if (table->buckets[i].state == BUCKET_OCCUPIED) {
      symbol_destroy(table->buckets[i].symbol);
    }
  }

  free(table->buckets);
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
 * - for insert-like:
 *    - OCCUPIED bucket with matching name => redefinition
 *    - EMPTY/(first)DELETED => insertion location
 * - for lookup-like:
 *    - OCCUPIED bucket with matching name => found
 *    - EMPTY/(first)DELETED => not found
 * - NULL only on incorrect args or memory errors
 *    - (a situation of matching OCCUPIED not found && no EMPTY/DELETED buckets present cannot happen due to resize/rehash)
 * 
 * @param[in] table pointer to the table
 * @param[in] name name of the symbol
 * @return pointer to a bucket (OCCUPIED if match found, EMPTY/(first)DELETED otherwise), NULL on errors
 */
static Bucket* perform_linear_probing(const SymTable* table, const char* name) {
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
 * @param[in] table pointer to table to be resized
 * @return true on success, false on alloc failure (=>ERR_INTERNAL by caller)
 */
static bool symtable_resize(SymTable* table) {
  size_t old_capacity = table->capacity;
  Bucket* old_buckets = table->buckets;

  size_t new_capacity = old_capacity * 2;
  Bucket* new_buckets = calloc(new_capacity, sizeof(Bucket));
  if (!new_buckets) return false;

  table->buckets = new_buckets;
  table->capacity = new_capacity;
  table->num_occupied = 0;
  table->num_tombstones = 0;

  for (size_t i = 0; i < old_capacity; i++) {
    if (old_buckets[i].state == BUCKET_OCCUPIED) {
      size_t start_idx;
      if (!get_probe_start_idx(table->capacity, old_buckets[i].symbol->name, &start_idx))
        return false;

      for (size_t j = 0; j < table->capacity; j++) {
        // <=> %capacity (must be 2ˆn)
        size_t current_idx = (start_idx + j) & (table->capacity - 1);

        if (table->buckets[current_idx].state == BUCKET_EMPTY) {
          table->buckets[current_idx] = old_buckets[i];
          table->num_occupied++;
          break;
        }
      }
    }
  }

  free(old_buckets);
  return true;
}

/**
 * @brief helper function, which inserts a generic symbol to the symtable
 * 
 * @param[in,out] table pointer to symtable
 * @param[in] kind if symbol is a variable or a function (SYM_VAR/SYM_FUNC)
 * @param[in] name name of the symbol
 * @param[out] out_symbol pointer to inserted symbol
 * @return ERR_OK on success, ERR_REDEF if symbol already exists, ERR_INTERNAL on alloc failure
 */
static ErrorCode symtable_insert(SymTable* table, SymbolKind kind, const char* name,
                                 Symbol** out_symbol) {
  if (!table || !name || !out_symbol) {
    return ERR_INTERNAL;
  }
  *out_symbol = NULL;

  // resize if inserted symbol would cross 2/3 load factor
  // TODO: check only num_occupied here, check num_tombstones inside symtable_delete()
  if ((table->num_occupied + table->num_tombstones + 1) * 3 > table->capacity * 2) {
    if (!symtable_resize(table)) return ERR_INTERNAL;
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
  if (!table || !name) return ERR_INTERNAL;
  Symbol* new_var = NULL;

  ErrorCode err = symtable_insert(table, SYM_VAR, name, &new_var);
  if (err != ERR_OK) return err;

  new_var->data.var.type = type;
  new_var->data.var.is_mutable = is_mutable;
  new_var->data.var.unique_id = var_unique_id_counter++;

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
  if (!table || !name) return ERR_INTERNAL;
  Symbol* new_func = NULL;

  char* label = generate_func_label(name, is_main);
  if (!label) return ERR_INTERNAL;

  ErrorCode err = symtable_insert(table, SYM_FUNC, name, &new_func);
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

ErrorCode symtable_lookup(const SymTable* table, const char* name, Symbol** out_symbol) {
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

/* ==== functions (+helpers) for printing the symbol table (debug only) ==== */
/* 
for transparency: this function was made with the help of llm, because it does not add any functionality to the symbol table
(only reading and printing Bucket states and Symbol fields to stderr, using trivial traversal and disgusting string syntax)
it will only ever run during development
*/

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
  }
  return "<INVALID_BUILTIN_ID>";
}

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
          "     ├─ flags    : state=%s, builtin_id=%s, is_main=%d, is_ext=%d\n"
          "     ├─ receiver : %s : %s\n"
          "     ├─ params   : %d list(s)\n",
          name, convert_data_type_enum(f->return_type), f->return_explicit,
          f->label ? f->label : "(null)", convert_analysis_state_enum(f->analysis_state),
          convert_builtin_id_enum(f->builtin), f->is_main, f->is_extension,
          f->receiver.name ? f->receiver.name : "(null)", convert_data_type_enum(f->receiver.type),
          f->list_count);

  for (int l = 0; l < f->list_count; l++) {
    const ParamList* list = &f->lists[l];
    fprintf(stderr, "     │    [%d] (%d): (", l, list->count);
    for (int p = 0; p < list->count; p++) {
      fprintf(stderr, "%s%s: %s", p ? ", " : "",
              list->params[p].name ? list->params[p].name : "(null)",
              convert_data_type_enum(list->params[p].type));
    }
    fprintf(stderr, ")\n");
  }

  fprintf(stderr, "     └─ locals   : %d/%d [%p] [", f->local_count, f->local_capacity,
          (void*)f->locals);
  for (int l = 0; l < f->local_count; l++) {
    fprintf(stderr, "%s%p", l ? ", " : "", (void*)f->locals[l]);
  }
  fprintf(stderr, "]\n");
}

/**
 * @brief prints all contents of a single SymTable to stderr
 * @param[in] table table to print
 */
void single_table_dump(const SymTable* table) {
  if (!table) return;

  fprintf(stderr, "==== SymTable dump (capacity: %zu, occupied: %zu, tombstones: %zu) ====\n",
          table->capacity, table->num_occupied, table->num_tombstones);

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
  single_table_dump(table);
  // TODO once scopes are implemented, traverse scope list and print each table
}