/**
 * IFJ26
 * @file scanner.c
 * 
 * @brief Lexical analyzer - implementation of the scanner (finite state machine).
 * @author Johana Zatloukalova - xzatloj00
 * 
 */
 
/*
 * Stav implementace:
 *   krok 1: bile znaky, EOF, jednoznakove tokeny - DONE
 *   krok 2: dvouznakove operatory (== != <= >=)
 *   krok 3: identifikatory, klicova slova, @main
 *   krok 4: cisla (Int, Double); '.' za cislem bez cislice neni chyba (VALMEM: 5.toString)
 *   krok 5: retezce (jednoradkove i viceradkove)
 *   krok 6: komentare (radkove a vnorene bloky)
 *   krok 7: konce radku a odsazeni (EOL / INDENT / DEDENT)
 */
 
#include "scanner.h"
#include "error.h"
 
#include <stdio.h>
#include <stdlib.h>
 
/* HELPER FUNCTIONS */
 
static int line_no = 1; // current line number
 
/**
 * @brief Reads a character and counts lines.
 * 
 * @param[in] in source file
 * 
 * @return the character, or EOF
 */
static int next_char(FILE *in)
{
    int c = getc(in);
    if (c == '\n')
    {
        line_no++;
    }
    return c;
}
 
/** @brief Prints a lexical error to stderr and exits with ERR_LEXICAL (1) */
static void lex_error(const char *msg)
{
    fprintf(stderr, "Lexical error on line %d: %s\n", line_no, msg);
    exit(ERR_LEXICAL);
}
 
/** @brief Creates a token of the given type on the current line, other fields get default values */
static Token make_token(TokenType type)
{
    Token t;
    t.type = type;
    t.line = line_no;
    t.value.i = 0;
    t.str = NULL;
    return t;
}
 
/* PUBLIC INTERFACE */
 
/**
 * @brief Returns the next token from the source file
 * 
 * Step 1: white space (space, tab, newline) is skipped, line ends are not
 * tokens yet (the EOL rule is used from step 7). 
 * Exits with ERR_LEXICAL (1) on a character that is not supported yet.
 * 
 * @param[in] input source file opened for reading
 * @param[in] rule how a line end is treated (not used yet)
 * 
 * @return next token (TOKEN_EOF at the end of the file), free it with free_token()
 */
Token get_token(FILE *input, EOLRule rule)
{
    (void)rule; // line ends are handled in step 7
 
    int c = next_char(input);   // int, not char: must also fit EOF (-1)
 
    // skip white space
    while (c == ' ' || c == '\t' || c == '\n')
    {
        c = next_char(input);
    }
 
    switch (c)
    {
        case EOF: return make_token(TOKEN_EOF);
 
        // single-character tokens
        case '(': return make_token(TOKEN_LPAR);
        case ')': return make_token(TOKEN_RPAR);
        case ',': return make_token(TOKEN_COMMA);
        case ':': return make_token(TOKEN_COLON);
        case ';': return make_token(TOKEN_SEMICOLON);
        case '.': return make_token(TOKEN_DOT);
        case '+': return make_token(TOKEN_PLUS);
        case '-': return make_token(TOKEN_MINUS);
        case '*': return make_token(TOKEN_MUL);
        case '/': return make_token(TOKEN_DIV);
        case '=': return make_token(TOKEN_ASSIGN);
        case '<': return make_token(TOKEN_LT);
        case '>': return make_token(TOKEN_GT);
 
        // anything else is not yet supported -> lexical error
        default:
        {
            char msg[64];
            snprintf(msg, sizeof msg, "unknown character (ASCII code %d)", c);
            lex_error(msg);
        }
    }
    // never reached (lex_error exits), but the function must return a value
    return make_token(TOKEN_EOF);
}
 
/**
 * @brief Frees the string held by the token
 * 
 * Safe for tokens without a string and for repeated calls on the same token
 * 
 * @param[in,out] token token to be freed, its str is set to NULL
 */
void free_token(Token *token)
{
    free(token->str);
    token->str = NULL;
}
