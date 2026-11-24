#ifndef CODEGEN_H
#define CODEGEN_H

typedef struct ExprNode ExprNode;

void codegen_init_concat_vars(void);

void codegen_generate_expression(ExprNode *node);

#endif