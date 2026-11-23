/**
 * IFJ26
 * @file LLparser.h
 *
 * @brief public entry point of the recursive descent (LL) parser
 * @author Johana Zatloukalova (xzatloj00)
 */
#ifndef LLPARSER_H
#define LLPARSER_H

#include <stdio.h>

#include "ast.h"
#include "error.h"

/**
 * @brief parses the whole program (rule 1: program -> prolog top_list EOF)
 *
 * the other nonterminals are static functions in LLparser.c;
 * expressions are parsed by expression_syntactic() from expression_syntactic.h
 *
 * @param[in] input source file opened for reading
 * @param[out] program new program, free it with ast_program_destroy()
 * @return ERR_OK on success,
 *         ERR_SYNTAX on a syntax error,
 *         ERR_INTERNAL on alloc failure
 *         (lexical errors are reported by the scanner, which exits)
 */
ErrorCode llparser_parse(FILE* input, Program** program);

#endif  // LLPARSER_H
