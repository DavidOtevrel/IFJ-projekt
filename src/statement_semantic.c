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

/**
 * @brief validates if the @main function signature follows spec
 * @param[in] func_node ast node of @main
 * @return  ERR_OK if @main is semantically correct,
 *          ERR_ARGS if @main has any parameters or is an ext method,
 *          ERR_TYPE if @main explicitly returns non-Unit,
 *          ERR_INTERNAL if passed func_node is not @main
 */
static ErrorCode validate_main_signature(const FuncDef* func_node) {
  if (!func_node || !func_node->is_main) return ERR_INTERNAL;

  // @main cannot be an extension method
  if (func_node->has_receiver) return ERR_ARGS;

  // @main cannot have any params
  for (size_t i = 0; i < func_node->param_lists.list_count; i++) {
    if (func_node->param_lists.lists[i].param_count > 0) return ERR_ARGS;
  }

  // if @main has explicit return, it must be Unit
  if (func_node->return_type != TYPE_UNKNOWN && func_node->return_type != TYPE_UNIT)
    return ERR_TYPE;

  return ERR_OK;
}

/**
 * @brief validates all functions signature ast nodes, inserts them and their parameters to symtable
 * @param[in] program program, containing list of all function definition ast nodes
 * @param[in] table symbol table
 * @return  ERR_OK if all signatures are valid and get inserted
 *          ERR_REDEF on function/param/ext method redefintion, multiple @mains
 *          ERR_UNDEF if no @main found
 *          ERR_TYPE on explicit non-Unit @main return type, unsupported ext method receiver type
 *          ERR_ARGS if @main has any parameters or is an ext method
 *          ERR_INTERNAL on alloc failure, invalid args (including badly constructed AST)
 */
static ErrorCode pass_register_functions(Program* program, SymTable* table) {
  if (!program || !table) return ERR_INTERNAL;
  bool main_found = false;

  for (int i = 0; i < program->function_count; i++) {
    FuncDef* func_node = program->functions[i];
    if (!func_node || !func_node->name) {
      return ERR_INTERNAL;
    }
    ErrorCode err;

    // validate @main
    if (func_node->is_main) {
      if (main_found) return ERR_REDEF;  // there must exactly one @main
      main_found = true;

      err = validate_main_signature(func_node);
      if (err != ERR_OK) return err;
    }

    // insert to symtable (either extension method, or normal function)
    Symbol* func_sym = NULL;
    if (func_node->has_receiver) {
      err = symtable_add_ext(table, func_node->receiver.name, func_node->receiver.type,
                             func_node->name, func_node->return_type,
                             &func_sym);  // internally checks redef or unsupported recv type
    } else {
      err = symtable_insert_func(table, func_node->name, func_node->return_type, func_node->is_main,
                                 &func_sym);  // internally checks redef
    }
    if (err != ERR_OK) return err;

    // link returned symbol to AST node
    func_node->sym = func_sym;

    // add every paramlist and param to function's symtable entry
    for (size_t l = 0; l < func_node->param_lists.list_count; l++) {
      err = symtable_func_add_param_list(func_sym);
      if (err != ERR_OK) return err;

      const ParamList* list = &func_node->param_lists.lists[l];
      for (size_t p = 0; p < list->param_count; p++) {
        const Param* param = &list->params[p];
        err =
            symtable_func_add_param(func_sym, param->name, param->type);  // internally checks redef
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
  ErrorCode err = symtable_create(&symtable);  // starts at global scope with builtins inserted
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