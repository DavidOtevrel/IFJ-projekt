#ifndef CODEGEN_H
#define CODEGEN_H
#include "ast.h"
#include "error.h"

ErrorCode codegen_generate_expression(ExprNode* node);

ErrorCode codegen_generate_statement(StmtNode* node);

ErrorCode codegen_generate_block(Block* block);

ErrorCode codegen_generate_function(FuncDef* func);

ErrorCode codegen_generate_program(Program* program);

#endif