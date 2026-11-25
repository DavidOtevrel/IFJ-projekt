/**
 * IFJ26
 * @file types.c
 *
 * @brief init/destroy functions for types shared between multiple compiler modules
 * @author David Otevřel(xotevrd00)
 */

#include "types.h"

#include <stdlib.h>

#include "error.h"
#include "string.h"

ErrorCode paramlist_add_param(ParamList* list, const char* name, DataType type) {
  if (!list || !name) return ERR_INTERNAL;

  // grow paramlis if needed
  if (list->param_count >= list->param_capacity) {
    size_t new_cap = list->param_capacity == 0 ? 4 : list->param_capacity * 2;
    Param* tmp = realloc(list->params, new_cap * sizeof(Param));
    if (!tmp) return ERR_INTERNAL;
    list->params = tmp;
    list->param_capacity = new_cap;
  }

  char* new_name = malloc(strlen(name) + 1);
  if (!new_name) return ERR_INTERNAL;
  strcpy(new_name, name);

  list->params[list->param_count++] = (Param){.name = new_name, .type = type};
  return ERR_OK;
}

void paramlist_destroy(ParamList* list) {
  if (!list) return;

  for (size_t i = 0; i < list->param_count; i++) {
    free(list->params[i].name);
  }

  free(list->params);
  *list = (ParamList){0};
}

ErrorCode paramlists_add_empty(ParamLists* lists, ParamList** out_list) {
  if (out_list) *out_list = NULL;
  if (!lists) return ERR_INTERNAL;

  if (lists->list_count >= lists->list_capacity) {
    size_t new_cap = lists->list_capacity == 0 ? 4 : lists->list_capacity * 2;
    ParamList* tmp = realloc(lists->lists, new_cap * sizeof(ParamList));
    if (!tmp) return ERR_INTERNAL;
    lists->lists = tmp;
    lists->list_capacity = new_cap;
  }

  ParamList* slot = &lists->lists[lists->list_count++];
  *slot = (ParamList){0};
  if (out_list) *out_list = slot;
  return ERR_OK;
}

ErrorCode paramlists_add_list(ParamLists* lists, ParamList list) {
  if (!lists) return ERR_INTERNAL;

  ParamList* slot = NULL;
  ErrorCode err = paramlists_add_empty(lists, &slot);
  if (err != ERR_OK) return err;

  *slot = list;
  return ERR_OK;
}

void param_lists_destroy(ParamLists* lists) {
  if (!lists) return;

  for (size_t i = 0; i < lists->list_count; i++) {
    paramlist_destroy(&lists->lists[i]);
  }
  free(lists->lists);
  *lists = (ParamLists){0};
}
