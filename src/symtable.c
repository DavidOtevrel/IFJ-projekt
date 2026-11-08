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
  // TODO: store hash after it is (re)calculated, use instead of strcmp
  BucketState state;
} Bucket;

struct SymTable {
  Bucket* buckets;        // 1D array of buckets
  size_t capacity;        // buckets currently allocated
  size_t num_occupied;    // only occupied buckets
  size_t num_tombstones;  // leftover tombstones after deletion
};

ErrorCode symtable_create(SymTable** out_table) {
  if (out_table == NULL) return ERR_INTERNAL;

  *out_table = NULL;
  SymTable* table = calloc(1, sizeof(SymTable));
  if (table == NULL) return ERR_INTERNAL;

  table->capacity = INIT_TABLE_SIZE;
  table->buckets =
      calloc(table->capacity, sizeof(Bucket));  // each state set as BUCKET_EMPTY (=enum 0)
  if (table->buckets == NULL) {
    free(table);
    return ERR_INTERNAL;
  }

  *out_table = table;
  return ERR_OK;
}

void symtable_destroy(SymTable* table) {
  if (table == NULL) return;

  for (size_t i = 0; i < table->capacity; i++) {
    if (table->buckets[i].state == BUCKET_OCCUPIED) {
      // TODO symbol destructor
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
        return NULL;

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
 * @brief allocates resources for a symbol, fills in already known data
 * 
 * @param[in] kind if symbol is SYM_VAR or SYM_FUNC
 * @param[in] name name of new symbol
 * @return pointer to initialized symbol, NULL on failure (=>ERR_INTERNAL by caller)
 */
static Symbol* symbol_init(SymbolKind kind, const char* name) {
  if (name == NULL) return NULL;

  Symbol* new_symbol = calloc(1, sizeof(Symbol));
  if (!new_symbol) return NULL;

  new_symbol->kind = kind;

  new_symbol->name = malloc(strlen(name) + 1);
  if (!new_symbol->name) {
    free(new_symbol);
    return NULL;
  }
  strcpy(new_symbol->name, name);

  return new_symbol;
}

/*
 * linear probing (cache friendly)
 * hash = FNV-1a
 * 2ˆn capacity
 * max load (0.5-0.7) -> 0.66 = 2/3 capacity 
*/
ErrorCode symtable_insert(SymTable* table, SymbolKind kind, const char* name, Symbol** out_symbol) {
  if (!table || !name || !out_symbol) {
    return ERR_INTERNAL;
  }

  // resize if inserted symbol would cross 2/3 load factor
  // TODO: check only num_occupied here, check num_tombstones inside symtable_delete()
  if ((table->num_occupied + table->num_tombstones + 1) * 3 > table->capacity * 2) {
    if (!symtable_resize(table)) return ERR_INTERNAL;
  }

  *out_symbol = NULL;
  Bucket* probing_result_bucket = perform_linear_probing(table, name);
  if (!probing_result_bucket) return ERR_INTERNAL;

  if (probing_result_bucket->state == BUCKET_OCCUPIED) {
    // probing returned OCCUPIED bucket with matching name => redefinition
    return ERR_REDEF;
  }

  // probing returned EMPTY/(first)DELETED bucket => insert there
  Symbol* new_symbol = symbol_init(kind, name);
  if (!new_symbol) return ERR_INTERNAL;
  if (probing_result_bucket->state == BUCKET_DELETED) {
    table->num_tombstones--;
  }
  table->num_occupied++;

  probing_result_bucket->symbol = new_symbol;
  probing_result_bucket->state = BUCKET_OCCUPIED;

  *out_symbol = new_symbol;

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

// void symtable_dump(const SymTable* table) {
//   //TODO
// }