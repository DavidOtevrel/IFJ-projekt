#ifndef CODEGEN_H
#define CODEGEN_H
#include "ast.h"

void codegen_init_concat_vars(void);

void codegen_init_discarded_expr_value(void);

void codegen_generate_expression(ExprNode* node);

void codegen_generate_statement(StmtNode* node);

void codegen_generate_block(Block* block);

void codegen_generate_function(FuncDef* func);

void codegen_generate_program(Program* program);

#endif