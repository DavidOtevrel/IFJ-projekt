/**
 * IFJ26
 * @file statement_semantic.h
 *
 * @brief public entry point for the statement semantic parser
 * @author David Otevřel(xotevrd00)
 */
#ifndef STATEMENT_SEMANTIC_H
#define STATEMENT_SEMANTIC_H

#include "ast.h"
#include "symtable.h"

/**
 * @brief runs statement semantic analysis (internally calls expression semantic analysis)
 * 
 *  - checks if program is semantically valid
 *  - inserts function/ext method/variable declarations to the symbol table
 *  - sends expressions to expression_semantic, checks if result is valid in context of the statement
 *  - resolves TYPE_UNKNOWN function returns / variable types, updates AST and symbol table
 * 
 * @param[in] program list of function definition AST nodes
 * @param[out] out_symtable filled symbol table
 * @return  ERR_OK on success,
 *          ERR_UNDEF if assigned undefined variable, undefined @main function
 *          ERR_REDEF if redefined func, func param, variable, multiple @main functions
 *          ERR_ARGS if @main has any params
 *          ERR_TYPE on any type mismatch
 *          ERR_IMMUTABLE if assigned to val, func param, for control variable
 *          ERR_SEM_OTHER if for step is zero
 *          ERR_INTERNAL on memory allocation failure, invalid args passed
 */
ErrorCode statement_semantic(Program* program, SymTable** out_symtable);

/**
 * @brief starts function body analysis on-demand
 * (use when func with TYPE_UNKNOWN is called in an expression, and you need it's return type resolved)
 * 
 * @param[in] func_sym symbol of the TYPE_UNKNOWN function
 * @param[in,out] symtable symbol table, where the resolved type is also updated
 * @return  ERR_OK if body is semantically valid and type could be resolved
 *          !ERR_OK if body has semantic errors (TODO: specify!)
 *          ERR_INTERNAL on invalid args
 */
ErrorCode sem_resolve_func(Symbol* func_sym, SymTable* symtable);

#endif