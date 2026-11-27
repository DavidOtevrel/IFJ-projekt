/**
 * IFJ26
 * @file codegen.h
 * @brief Public interface of the IFJcode26 code generator.
 * @author Jana Vacková (xvackoj00)
 */

/* Comments generated with ChatGPT (GPT-6.2).
 * Prompt: "Podíváš se prosím na můj kód, ve kterém mám teď jen pár českých komentářů a předěláš je / přidáš komentáře  v angličtině stylem Javadoc jak je popsáno v README? Neměň můj kód, pouze doplň komentáře."
 */

#ifndef CODEGEN_H
#define CODEGEN_H
#include "ast.h"
#include "error.h"

/**
 * @brief Generates IFJcode26 for an expression and leaves its result on the stack.
 * @param[in] node Semantically analysed expression node.
 * @return ERR_OK on success, or an error code on failure.
 */
ErrorCode codegen_generate_expression(ExprNode* node);

/**
 * @brief Generates IFJcode26 for a statement.
 * @param[in] node Semantically analysed statement node.
 * @return ERR_OK on success, or an error code on failure.
 */
ErrorCode codegen_generate_statement(StmtNode* node);

/**
 * @brief Generates statements in a block in source order.
 * @param[in] block Block to generate, or NULL for an absent block.
 * @return ERR_OK on success, or an error code on failure.
 */
ErrorCode codegen_generate_block(Block* block);

/**
 * @brief Generates a function label, frame, parameters, body and return.
 * @param[in] func Semantically analysed function definition.
 * @return ERR_OK on success, or an error code on failure.
 */
ErrorCode codegen_generate_function(FuncDef* func);

/**
 * @brief Generates the complete IFJcode26 program to standard output.
 * @param[in] program Semantically analysed program.
 * @return ERR_OK on success, or an error code on failure.
 */
ErrorCode codegen_generate_program(Program* program);

#endif