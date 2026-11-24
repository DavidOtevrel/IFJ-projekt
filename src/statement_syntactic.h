/**
 * IFJ26
 * @file statement_syntactic.h
 *
 * @brief public entry point of the recursive descent (LL) parser
 * @author Johana Zatloukalova (xzatloj00)
 */
#ifndef STATEMENT_SYNTACTIC_H
#define STATEMENT_SYNTACTIC_H

#include <stdio.h>

#include "ast.h"
#include "error.h"

/**
 * @brief parses the whole program (rule 1: program -> prolog top_list EOF)
 *
 * the other nonterminals are static functions in statement_syntactic.c;
 * expressions are parsed by expression_syntactic() from expression_syntactic.h
 *
 * @param[in] input source file opened for reading
 * @param[out] program new program, free it with ast_program_destroy();
 *                     set only if ERR_OK, otherwise NULL (a partly built AST is freed by the parser)
 * @return ERR_OK on success,
 *         ERR_SYNTAX on a syntax error,
 *         ERR_INTERNAL on alloc failure
 *         (lexical errors and EOL-rule violations are reported by the scanner, which exits)
 */
ErrorCode llparser_parse(FILE* input, Program** program);

#endif  // STATEMENT_SYNTACTIC_H
