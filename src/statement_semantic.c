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

#include "expression_semantic.h"

/** @brief used to determine return type by propagating up through recursive analyze_block() */
typedef struct BlockResult {
  DataType type;           // type of the last statement (TYPE_UNIT if var def, assignment, loop)
  bool ends_with_return;   // all branches end with STMT_RETURN
  bool ends_with_if;       // last statement is STMT_IF
  bool all_branches_unit;  // all STMT_IF branches end with Unit (always false if !ends_with_if)
} BlockResult;

/**
 * @brief checks if expr type is compatible with expected_type, performs implicit int->double conversion if possible
 * @param[in,out] expr expression ast node
 * @param[in] expected_type type to validate against
 * @return  ERR_OK if types are compatible (exact match or converted int->double)
 *          ERR_TYPE if types are incompatible
 *          ERR_INTERNAL on AST alloc failure
*/
// TODO: static
ErrorCode check_convert_expr_type(ExprNode** expr, DataType expected_type) {
  if (!expr || !(*expr)) return ERR_INTERNAL;
  if (expected_type == TYPE_UNKNOWN || expected_type == TYPE_ANY) return ERR_INTERNAL;

  DataType expr_type = (*expr)->type;
  if (expr_type == TYPE_UNKNOWN || expr_type == TYPE_ANY) return ERR_INTERNAL;
  if (expr_type == expected_type) return ERR_OK;

  if (expr_type == TYPE_INT && expected_type == TYPE_DOUBLE) {
    ExprNode* wrapped = NULL;
    ErrorCode err = ast_expr_create_int_to_double(*expr, &wrapped);
    if (err != ERR_OK) return err;
    *expr = wrapped;
    return ERR_OK;
  }

  return ERR_TYPE;
}

/**
 * @brief validates if the @main function signature follows spec
 * @param[in] func_node @main header AST node
 * @return  ERR_OK if @main is semantically correct,
 *          ERR_ARGS if @main has any parameters or is an ext method,
 *          ERR_TYPE if @main explicitly returns non-Unit,
 *          ERR_INTERNAL if passed func_node is not @main
 */
// TODO: static
ErrorCode validate_main_signature(const FuncDef* func_node) {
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
 * @brief validates all function signature ast nodes, inserts them and their parameters to symtable
 * @param[in] program AST root node
 * @param[in] table symbol table
 * @return  ERR_OK if all signatures are valid and got inserted
 *          ERR_REDEF on function/param/ext method redefintion, multiple @mains
 *          ERR_UNDEF if no @main is found
 *          ERR_TYPE on explicit non-Unit @main, unsupported ext method receiver type
 *          ERR_ARGS if @main has any parameters or is an ext method
 *          ERR_INTERNAL on invalid args, symtable failure
 */
// TODO: static
ErrorCode pass_register_functions(Program* program, SymTable* table) {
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
      if (main_found) return ERR_REDEF;  // multiple @mains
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

    // link inserted symtable entry to AST node (both ways)
    func_node->sym = func_sym;             // ast->symtable
    func_sym->data.func.node = func_node;  // symtable->ast

    // validate and transfer ownership of ParamLists
    err = symtable_func_take_params(func_sym, &func_node->param_lists);
    if (err != ERR_OK) return err;
  }

  if (!main_found) return ERR_UNDEF;  // no @main
  return ERR_OK;
}

/**
 * @brief recursive function for analyzing blocks
 * 
 * - analyzes each statement based on it's kind
 *    - nested blocks cause this function to get called recursively
 * - evaluated return of nested blocks get propagated through BlockResult*
 * @param[in] block
 * @param[in] table
 * @param[in] block_res
 */
// (forward declaration for recursion)
// TODO: static
ErrorCode analyze_block(Block* block, SymTable* table, BlockResult* block_res);

/**
 * @brief analyzes variable definition statement: 'var/val name[: type] = init'
 * @param[in] stmt statement to be analyzed
 * @param[in] table symbol table
 * @return  ERR_OK if valid
 *          ERR_TYPE if type mismatch
 *          ERR_UNDEF if defined var is prematurely used in RHS
 *          ERR_INTERNAL on invalid args, symtable failure
 */
// TODO: static
ErrorCode analyze_stmt_var_def(StmtNode* stmt, SymTable* table) {
  if (!stmt || !table) return ERR_INTERNAL;
  if (!stmt->data.stmt_var_def.name || !stmt->data.stmt_var_def.init) return ERR_INTERNAL;

  // 1) send RHS to expression_semantic
  ErrorCode err = expression_semantic(stmt->data.stmt_var_def.init, table);
  if (err != ERR_OK) return err;

  DataType init_type = stmt->data.stmt_var_def.init->type;
  if (init_type == TYPE_UNKNOWN || init_type == TYPE_ANY) return ERR_INTERNAL;

  // 2) resolve type
  DataType var_type = stmt->data.stmt_var_def.type;
  if (var_type == TYPE_UNKNOWN) {
    // infer if implicit
    var_type = init_type;
    stmt->data.stmt_var_def.type = var_type;
  } else {
    // check compatibility if explicit
    err = check_convert_expr_type(&stmt->data.stmt_var_def.init, var_type);
    if (err != ERR_OK) return err;
  }

  // 3) insert var identifier to symtable
  // this has to be last, so 'var x = x + 5' triggers ERR_UNDEF during expr_semantic()
  Symbol* sym = NULL;
  err = symtable_insert_var(table, stmt->data.stmt_var_def.name, var_type,
                            stmt->data.stmt_var_def.is_mutable, &sym);
  if (err != ERR_OK) return err;

  // 4) link definition to identifier symtable entry
  stmt->data.stmt_var_def.sym = sym;
  return ERR_OK;
}

/**
 * @brief analyzes variable assignment statement 'name = value'
 * @param[in] stmt statement to be analyzed
 * @param[in] table symbol table
 * @return  ERR_OK if valid
 *          ERR_UNDEF if assigning to undefined var
 *          ERR_TYPE on type mismatch
 *          ERR_INTERNAL on invalid args
 */
// TODO: static
ErrorCode analyze_stmt_assign(StmtNode* stmt, SymTable* table) {
  if (!stmt || !table) return ERR_INTERNAL;
  if (!stmt->data.stmt_assign.name || !stmt->data.stmt_assign.value) return ERR_INTERNAL;

  // 1) check if name is defined
  Symbol* var_sym = NULL;
  ErrorCode err = symtable_lookup_var(table, stmt->data.stmt_assign.name, &var_sym);
  if (err != ERR_OK) return err;  // UNDEF falls here

  // 2) cant assign to immutable variable
  if (!var_sym->data.var.is_mutable) return ERR_IMMUTABLE;

  // 3) evaluate RHS expression
  err = expression_semantic(stmt->data.stmt_assign.value, table);
  if (err != ERR_OK) return err;

  // check if variable is compatible with evaluated RHS type
  err = check_convert_expr_type(&stmt->data.stmt_assign.value, var_sym->data.var.type);
  if (err != ERR_OK) return err;

  // 4) link assignment to identifier symtable entry
  stmt->data.stmt_assign.sym = var_sym;
  return ERR_OK;
}

/**
 * @brief analyzes return statement 'return value'
 * @param[in] stmt statement to be analyzed
 * @param[in] table symbol table
 * @return  ERR_OK if valid
 *          ERR_TYPE if return type is invalid for func type
 *          ERR_INTERNAL on invalid args
 */
// TODO: static
ErrorCode analyze_stmt_return(StmtNode* stmt, SymTable* table) {
  if (!stmt || !table || stmt->kind != STMT_RETURN) return ERR_INTERNAL;
  Symbol* current_func = symtable_current_func(table);
  if (!current_func) return ERR_INTERNAL;

  const FuncData* fdata = &current_func->data.func;

  // 1) return can appear only in functions that have an explicit return type
  if (!fdata->return_explicit) return ERR_TYPE;

  const ExprNode* value = stmt->data.stmt_return.value;

  // 2) standalone return can only be used in func that returns Unit
  if (value == NULL) {
    return (fdata->return_type == TYPE_UNIT) ? ERR_OK : ERR_TYPE;
  }

  // 3) evaluate return value
  ErrorCode err = expression_semantic(stmt->data.stmt_return.value, table);
  if (err != ERR_OK) return err;

  if (value->type == TYPE_UNKNOWN || value->type == TYPE_ANY) return ERR_INTERNAL;

  // return of explicit Unit func gets discarded, but is valid
  if (fdata->return_type == TYPE_UNIT) {
    return ERR_OK;
  }

  // return of explicit non-Unit must be compatible
  return check_convert_expr_type(&stmt->data.stmt_return.value, fdata->return_type);
}

/**
 * @brief helper that evaluates if a single branch of STMT_IF ends with Unit (for spec 2.3)
 * ends_with_if == false => last statement in branch must be Unit
 * ends_with_if == true => all of the nested STMT_IF's branches must end with Unit
 */
// TODO: static
bool branch_ends_with_unit(const BlockResult* branch_res) {
  if (!branch_res) return false;
  // STMT_IF itself is type Unit, so all_branches_unit must be checked instead
  return branch_res->ends_with_if ? branch_res->all_branches_unit : (branch_res->type == TYPE_UNIT);
}

/**
 * @brief analyzes if statement
 * 'if condition then
 *    then_block
 * else
 *    else_block'
 * @param[in] stmt statement to be analyzed
 * @param[in] table symbol table
 * @return  ERR_OK if valid
 *          ERR_TYPE if condition isnt Boolean
 *          ERR_INTERNAL on invalid args, symtable failure
 */
// TODO: static
ErrorCode analyze_stmt_if(StmtNode* stmt, SymTable* table, BlockResult* if_res) {
  if (!stmt || !table || !if_res) return ERR_INTERNAL;
  if (!stmt->data.stmt_if.condition || !stmt->data.stmt_if.then_block) return ERR_INTERNAL;

  // 1) condition expression must be Boolean
  ErrorCode err = expression_semantic(stmt->data.stmt_if.condition, table);
  if (err != ERR_OK) return err;
  if (stmt->data.stmt_if.condition->type != TYPE_BOOLEAN) return ERR_TYPE;

  // 2) analyze then block in it's own scope
  err = symtable_scope_push(table);
  if (err != ERR_OK) return err;

  BlockResult then_res = {0};
  err = analyze_block(stmt->data.stmt_if.then_block, table, &then_res);
  ErrorCode pop_err = symtable_scope_pop(table);
  if (err != ERR_OK) return err;
  if (pop_err != ERR_OK) return pop_err;

  // 3) analyze else block
  BlockResult else_res = {0};
  if (stmt->data.stmt_if.else_block != NULL) {
    // if else is present, analyze block in it's own scope
    err = symtable_scope_push(table);
    if (err != ERR_OK) return err;
    err = analyze_block(stmt->data.stmt_if.else_block, table, &else_res);
    pop_err = symtable_scope_pop(table);
    if (err != ERR_OK) return err;
    if (pop_err != ERR_OK) return pop_err;
  } else {
    // if else is ommited, evaluate branch as Unit (Boolthen)
    else_res.type = TYPE_UNIT;
  }

  if_res->type = TYPE_UNIT;
  if_res->ends_with_return = then_res.ends_with_return && else_res.ends_with_return;
  if_res->ends_with_if = true;
  if_res->all_branches_unit = branch_ends_with_unit(&then_res) && branch_ends_with_unit(&else_res);
  return ERR_OK;
}

/**
 * @brief analyzes while statement
 * 'while condition do
 *    body'
 * @param[in] stmt statement to be analyzed
 * @param[in] table symbol table
 * @return  ERR_OK if valid
 *          ERR_TYPE if condition isnt Boolean
 *          ERR_INTERNAL on invalid args, symtable failure
 */
// TODO: static
ErrorCode analyze_stmt_while(StmtNode* stmt, SymTable* table) {
  if (!stmt || !table) return ERR_INTERNAL;
  if (!stmt->data.stmt_while.condition || !stmt->data.stmt_while.body) return ERR_INTERNAL;

  // 1) condition expr must be Boolean
  ExprNode* cond = stmt->data.stmt_while.condition;
  ErrorCode err = expression_semantic(cond, table);
  if (err != ERR_OK) return err;
  if (cond->type != TYPE_BOOLEAN) return ERR_TYPE;

  // 2) analyze body block
  err = symtable_scope_push(table);
  if (err != ERR_OK) return err;
  BlockResult res = {0};  // doesnt propagate out, but NULL would currently cause ERR_INTERNAL
  err = analyze_block(stmt->data.stmt_while.body, table, &res);
  ErrorCode pop_err = symtable_scope_pop(table);
  if (err != ERR_OK) return err;
  return pop_err;
}

/**
 * @brief analyzes for statement (Control)
 * 'for
 *    {var_name} <- {from} {inclusive} {to}
 *    by {step}
 *    {*guards} => if ... if ... if ...
 *    do
 *      {body}'
 * @param[in] stmt statement to be analyzed
 * @param[in] table symbol table
 * @return  ERR_OK if valid
 *          ERR_TYPE if bounds arent Int, guards arent Boolean
 *          ERR_SEM_OTHER if step is 0
 *          ERR_INTERNAL on invalid args, symtable failure
 */
ErrorCode analyze_stmt_for(StmtNode* stmt, SymTable* table) {
  if (!stmt || !table) return ERR_INTERNAL;
  if (!stmt->data.stmt_for.var_name || !stmt->data.stmt_for.from || !stmt->data.stmt_for.to ||
      !stmt->data.stmt_for.body) {
    return ERR_INTERNAL;
  }
  // 1) bounds must be type Int
  ErrorCode err = expression_semantic(stmt->data.stmt_for.from, table);
  if (err != ERR_OK) return err;
  if (stmt->data.stmt_for.from->type != TYPE_INT) return ERR_TYPE;

  err = expression_semantic(stmt->data.stmt_for.to, table);
  if (err != ERR_OK) return err;
  if (stmt->data.stmt_for.to->type != TYPE_INT) return ERR_TYPE;

  // 2) if given, step must be type Int and non-zero
  ExprNode* step = stmt->data.stmt_for.step;
  if (step) {
    err = expression_semantic(step, table);
    if (err != ERR_OK) return err;
    if (step->type != TYPE_INT) return ERR_TYPE;

    if (step->kind == KIND_INT && step->data.kind_int.value == 0) return ERR_SEM_OTHER;
  }

  // 2) push seperate scope for the control variable, insert to symtable
  // this emulates Scala behavior by allowing shadowing with vars declared in loop's body
  err = symtable_scope_push(table);
  if (err != ERR_OK) return err;

  Symbol* ctrl_sym = NULL;
  err = symtable_insert_var(table, stmt->data.stmt_for.var_name, TYPE_INT, false, &ctrl_sym);
  if (err != ERR_OK) {
    symtable_scope_pop(table);
    return err;
  }
  stmt->data.stmt_for.sym = ctrl_sym;

  // 3) all guard expressions must be type Boolean
  for (int i = 0; i < stmt->data.stmt_for.guard_count; i++) {
    ExprNode* guard = stmt->data.stmt_for.guards[i];
    if (!guard) {
      symtable_scope_pop(table);
      return ERR_INTERNAL;
    }

    err = expression_semantic(guard, table);
    if (err != ERR_OK) {
      symtable_scope_pop(table);
      return err;
    }
    if (guard->type != TYPE_BOOLEAN) {
      symtable_scope_pop(table);
      return ERR_TYPE;
    }
  }

  // 4) push new scope for body
  err = symtable_scope_push(table);
  if (err != ERR_OK) {
    symtable_scope_pop(table);
    return err;
  }

  // 5) analyze body block
  BlockResult body_res = {0};
  err = analyze_block(stmt->data.stmt_for.body, table, &body_res);
  ErrorCode body_pop_err = symtable_scope_pop(table);
  ErrorCode ctrl_pop_err = symtable_scope_pop(table);

  if (err != ERR_OK) return err;
  if (body_pop_err != ERR_OK) return err;
  return ctrl_pop_err;
}

// TODO: static
ErrorCode analyze_block(Block* block, SymTable* table, BlockResult* block_res) {
  if (!block || block->statement_count <= 0 || !table || !block_res) return ERR_INTERNAL;

  BlockResult stmt_res = {0};

  // analyze each statement top to bottom
  // doesnt stop at STMT_RETURN, because even unreachable code has to be validated
  for (int i = 0; i < block->statement_count; i++) {
    StmtNode* stmt = block->statements[i];
    if (!stmt) return ERR_INTERNAL;

    ErrorCode err = ERR_OK;
    stmt_res = (BlockResult){.type = TYPE_UNIT,
                             .ends_with_return = false,
                             .ends_with_if = false,
                             .all_branches_unit = false};

    switch (stmt->kind) {
      case STMT_VAR_DEF:
        err = analyze_stmt_var_def(stmt, table);
        stmt_res.type = TYPE_UNIT;  // 'block ending with var def has result Unit'
        break;
      case STMT_ASSIGN:
        err = analyze_stmt_assign(stmt, table);
        stmt_res.type = TYPE_UNIT;  // 'block ending with assignment has result Unit'
        break;
      case STMT_EXPR:
        if (!stmt->data.stmt_expr.expr) return ERR_INTERNAL;
        err = expression_semantic(stmt->data.stmt_expr.expr, table);
        if (err == ERR_OK) {
          // 'one-line or multi-line block ending with expr has result of expr type'
          stmt_res.type = stmt->data.stmt_expr.expr->type;
          if (stmt_res.type == TYPE_UNKNOWN || stmt_res.type == TYPE_ANY) return ERR_INTERNAL;
        }
        break;
      case STMT_RETURN:
        err = analyze_stmt_return(stmt, table);
        stmt_res.type = TYPE_UNKNOWN;
        stmt_res.ends_with_return = true;
        break;
      case STMT_IF:
        err = analyze_stmt_if(stmt, table, &stmt_res);
        break;
      case STMT_WHILE:
        err = analyze_stmt_while(stmt, table);
        break;
      case STMT_FOR:
        err = analyze_stmt_for(stmt, table);
        break;
      default:
        return ERR_INTERNAL;
    }
    if (err != ERR_OK) return err;
  }

  *block_res = stmt_res;
  return ERR_OK;
}

/**
 * @brief resolves function return type based on header and body analysis result, updates AST/symtable accordingly
 * @param[in] func_node function header AST node
 * @param[in] body_res body analysis result
 * @return  ERR_OK if compatible
 *          ERR_TYPE if incompatible
 *          ERR_INTERNAL on invalid args
 */
// TODO: static
ErrorCode resolve_func_return(FuncDef* func_node, const BlockResult* body_res) {
  if (!func_node || !func_node->sym || !func_node->body || func_node->body->statement_count <= 0 ||
      !body_res) {
    return ERR_INTERNAL;
  }

  FuncData* fdata = &func_node->sym->data.func;
  if (fdata->analysis_state != ANALYSIS_IN_PROGRESS) return ERR_INTERNAL;

  // 1) explicit Unit => return value gets evaluated and discarded, returns '()'
  if (fdata->return_explicit && func_node->return_type == TYPE_UNIT) return ERR_OK;

  // 2) explicit non-Unit
  if (fdata->return_explicit) {
    if (body_res->ends_with_return) {
      // all nested returns already validated by recursive analyze_block()
      return ERR_OK;
    }
    if (body_res->ends_with_if) {
      // STMT_IF has to 'return' on all branches
      return ERR_TYPE;
    }

    // single statement -> check type compatibility + implicit convert if possible
    StmtNode* last_st = func_node->body->statements[func_node->body->statement_count - 1];
    if (!last_st || last_st->kind != STMT_EXPR) {
      // var_def, assign, and all loops resolve to Unit => incompatible
      return ERR_TYPE;
    }
    return check_convert_expr_type(&last_st->data.stmt_expr.expr, fdata->return_type);
  }

  // 3) implicit type => validate and update ast/symtable entries
  DataType inferred_type = TYPE_UNKNOWN;

  if (body_res->ends_with_if) {
    if (!body_res->all_branches_unit) {
      return ERR_TYPE;
    }
    // IF_STMT is last and all branches are Unit => function returns Unit
    inferred_type = TYPE_UNIT;
  } else {
    // function returns body_res type, if it isnt UNKNOWN or ANY
    if (body_res->type == TYPE_UNKNOWN || body_res->type == TYPE_ANY) {
      return ERR_TYPE;
    }
    inferred_type = body_res->type;
  }

  // implicit @main can only return Unit
  if (func_node->is_main && inferred_type != TYPE_UNIT) return ERR_TYPE;

  func_node->return_type = inferred_type;
  fdata->return_type = inferred_type;

  return ERR_OK;
}

/**
 * @brief analyzes function body, resolves return type
 * @param[in] func_node function header AST node
 * @param[in] table symbol table
 */
// TODO: static
ErrorCode analyze_func(FuncDef* func_node, SymTable* table) {
  if (!func_node || !table || !func_node->sym || !func_node->body) return ERR_INTERNAL;
  FuncData* fdata = &func_node->sym->data.func;

  // analysis already done on-demand
  if (fdata->analysis_state == ANALYSIS_DONE) return ERR_OK;

  fdata->analysis_state = ANALYSIS_IN_PROGRESS;
  ErrorCode err = symtable_enter_func(table, func_node->sym);
  if (err != ERR_OK) return err;

  BlockResult body_res = {.type = TYPE_UNKNOWN,
                          .ends_with_return = false,
                          .ends_with_if = false,
                          .all_branches_unit = false};
  // recursively analyze all blocks
  err = analyze_block(func_node->body, table, &body_res);
  symtable_leave_func(table);
  if (err != ERR_OK) return err;

  err = resolve_func_return(func_node, &body_res);
  if (err != ERR_OK) return err;

  fdata->analysis_state = ANALYSIS_DONE;
  return ERR_OK;
}

ErrorCode sem_resolve_func(Symbol* func_sym, SymTable* symtable) {
  if (!func_sym || !symtable || func_sym->kind != SYM_FUNC) return ERR_INTERNAL;

  FuncData* fdata = &func_sym->data.func;
  if (fdata->analysis_state == ANALYSIS_DONE || fdata->return_explicit) return ERR_OK;

  // recursive function cannot have an implicit return type
  if (fdata->analysis_state == ANALYSIS_IN_PROGRESS) return ERR_TYPE;

  if (!fdata->node) return ERR_INTERNAL;

  return analyze_func(fdata->node, symtable);
}

/**
 * @brief calls for each function body's semantic analysis
 * @param[in] program list of function ast nodes
 * @param[in] table symbol table
 * @return ERR_OK if all function bodies are semantically valid
 */
// TODO: static
ErrorCode pass_analyze_bodies(Program* program, SymTable* table) {
  if (!program || !table) return ERR_INTERNAL;
  for (int i = 0; i < program->function_count; i++) {
    ErrorCode err = analyze_func(program->functions[i], table);
    if (err != ERR_OK) return err;
  }
  return ERR_OK;
}

ErrorCode statement_semantic(Program* program, SymTable** out_symtable) {
  if (out_symtable) *out_symtable = NULL;
  if (!program || !out_symtable) return ERR_INTERNAL;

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
  err = pass_analyze_bodies(program, symtable);
  if (err != ERR_OK) {
    symtable_destroy(symtable);
    return err;
  }

  *out_symtable = symtable;
  return ERR_OK;
}