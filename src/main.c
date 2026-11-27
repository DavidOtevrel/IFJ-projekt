/**
 * IFJ26
 * @file main.c
 * @brief entry point of our IFJ26 compiler
 * @author David Otevřel(xotevrd00)
 */
#include <stdio.h>
#include <stdlib.h>

#include "ast.h"
#include "codegen.h"
#include "error.h"
#include "statement_semantic.h"
#include "statement_syntactic.h"
#include "symtable.h"

int main(void) {
  Program* program = NULL;
  SymTable* symtable = NULL;
  ErrorCode err = ERR_OK;

  // 1) Syntactic analysis
  err = llparser_parse(stdin, &program);
  if (err != ERR_OK) {
    goto cleanup;
  }

  // 2) Semantic analysis
  err = statement_semantic(program, &symtable);
  if (err != ERR_OK) {
    goto cleanup;
  }

  // 3) Code generation
  err = codegen_generate_program(program);

cleanup:
  if (symtable != NULL) {
    symtable_destroy(symtable);
  }
  ast_program_destroy(program);

  return (err == ERR_OK) ? EXIT_SUCCESS : (int)err;
}