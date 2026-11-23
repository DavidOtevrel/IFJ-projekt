/**
 * IFJ26
 * @file LL_parser.c
 *
 * @brief recursive descent (LL) parser, one static function per nonterminal of the LL grammar
 * @author Johana Zatloukalova (xzatloj00)
 *
 * Rule numbers in the comments refer to LL_gramatika_IFJ26.
 * The mark after a terminal (^B, ^O, ^R) says how the NEXT token is read:
 *  ^B = EOL_OPTIONAL + check that a body on the next line is indented (check_body_start),
 *  ^O = EOL_OPTIONAL, ^R = EOL_REQUIRED, no mark = EOL_EXPR.
 */

#include "ll_parser.h"
 
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
 
#include "ast.h"
#include "scanner.h"
