/**
 * IFJ26
 * @file symtable.c
 *
 * @brief symbol table implementation - hash table with open addressing, stack scoping
 * @author David Otevřel(xotevrd00)
 */

#include "symtable.h"

#include <stdio.h>
#include <stdlib.h>

#define INIT_TABLE_SIZE 5

typedef enum EntryState { ENTRY_EMPTY = 0, ENTRY_OCCUPIED, ENTRY_DELETED } EntryState;

typedef struct Entry {
  Symbol* symbol;  // key accessible by 'entry->symbol->name'
  EntryState state;
} Entry;

struct SymTable {
  Entry* entries;
  size_t capacity;  // num of buckets currently allocated
  size_t num_occupied;
  size_t num_tombstones;
};

ErrorCode symtable_create(SymTable** out_table) {
  if (out_table == NULL) return ERR_INTERNAL;

  *out_table = NULL;
  SymTable* table = calloc(1, sizeof(SymTable));
  if (table == NULL) return ERR_INTERNAL;

  table->capacity = INIT_TABLE_SIZE;
  table->entries = calloc(table->capacity, sizeof(Entry));  // each entry set as EMPTY (=enum 0)
  if (table->entries == NULL) {
    free(table);
    return ERR_INTERNAL;
  }

  *out_table = table;
  return ERR_OK;
}

void symtable_destroy(SymTable* table) {
  if (table == NULL) return;

  for (size_t i = 0; i < table->capacity; i++) {
    if (table->entries[i].state == ENTRY_OCCUPIED) {
      // TODO symbol destructor
    }
  }

  free(table->entries);
  free(table);
}

ErrorCode symtable_insert(SymTable* table, SymbolKind kind, const char* name, Symbol** out_symbol) {
  //TODO
  return ERR_OK;
}

ErrorCode symtable_lookup(const SymTable* table, SymbolKind kind, const char* name,
                          Symbol** out_symbol) {
  //TODO
  return ERR_OK;
}

void symtable_dump(const SymTable* table) {
  //TODO
}