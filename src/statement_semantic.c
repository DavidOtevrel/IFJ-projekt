/**
 * IFJ26
 * @file statement_semantic.c
 *
 * @brief implementation of the statement semantic parser module
 * @author David Otevřel(xotevrd00)
 */
#include "statement_semantic.h"

#include <stdbool.h>
#include <stddef.h>
#include <string.h>

static ErrorCode validate_main_signature(const FuncDef* func_node, bool* main_found) {
  if (!func_node || !main_found) return ERR_INTERNAL;

  // there must exactly only one @main
  if (*main_found == true)
    return ERR_REDEF;
  else
    *main_found = true;

  // @main cannot be an extension method
  if (func_node->has_receiver) return ERR_ARGS;

  // @main cannot have any params
  for (int i = 0; i < func_node->param_list_count; i++) {
    if (func_node->param_lists[i].param_count > 0) return ERR_ARGS;
  }

  // if @main has explicit return, it must be Unit
  if (func_node->return_type != TYPE_UNKNOWN && func_node->return_type != TYPE_UNIT)
    return ERR_TYPE;

  return ERR_OK;
}

static ErrorCode pass_register_functions(Program* program, SymTable* table) {
  if (!program || !table) return ERR_INTERNAL;
  bool main_found = false;

  for (int i = 0; i < program->function_count; i++) {
    FuncDef* func_node = program->functions[i];
    if (!func_node || !func_node->name) {
      return ERR_INTERNAL;
    }

    // insert to symtable (either extension method, or normal function)
    Symbol* func_sym = NULL;
    ErrorCode err;
    if (func_node->has_receiver) {
      err = symtable_add_ext(table, func_node->receiver.name, func_node->receiver.type,
                             func_node->name, func_node->return_type, &func_sym);
    } else {
      err = symtable_insert_func(table, func_node->name, func_node->return_type, func_node->is_main,
                                 &func_sym);
    }
    if (err != ERR_OK) return err;

    // link returned symbol to AST node
    func_node->sym = func_sym;

    if (func_node->is_main) {
      err = validate_main_signature(func_node, &main_found);
      if (err != ERR_OK) return err;
    }

    // add every paramlist and param to function's symtable entry
    for (int l = 0; l < func_node->param_list_count; l++) {
      err = symtable_func_add_param_list(func_sym);
      if (err != ERR_OK) return err;

      const ParamList* list = &func_node->param_lists[l];
      for (size_t p = 0; p < list->param_count; p++) {
        const Param* param = &list->params[p];
        err = symtable_func_add_param(func_sym, param->name, param->type);
        if (err != ERR_OK) return err;
      }
    }
  }

  if (!main_found) return ERR_UNDEF;
  return ERR_OK;
}

ErrorCode statement_semantic(Program* program, SymTable** out_symtable) {
  if (!program || !out_symtable) return ERR_INTERNAL;
  *out_symtable = NULL;

  SymTable* symtable = NULL;
  ErrorCode err = symtable_create(&symtable);
  if (err != ERR_OK) return err;

  // AST pass 1: validate and collect function and ext method signatures, validate @main
  err = pass_register_functions(program, symtable);
  if (err != ERR_OK) {
    symtable_destroy(symtable);
    return err;
  }

  // AST Pass 2: recursive on-demand function body analysis
  // TODO :)

  *out_symtable = symtable;
  return ERR_OK;
}