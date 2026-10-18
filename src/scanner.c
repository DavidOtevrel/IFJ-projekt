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
 *   krok 2: dvouznakove operatory (== != <= >=) - DONE
 *   krok 3: identifikatory, klicova slova, @main
 *   krok 4: cisla (Int, Double); '.' za cislem bez cislice neni chyba (VALMEM: 5.toString)
 *   krok 5: retezce (jednoradkove i viceradkove)
 *   krok 6: komentare (radkove a vnorene bloky)
 *   krok 7: konce radku a odsazeni (EOL / INDENT / DEDENT)
 */

#include "scanner.h"
#include "error.h"

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>

/* HELPER FUNCTIONS */

static int line_no = 1; // current line number

#define PUSHBACK_MAX 2
static int pushback[PUSHBACK_MAX];  // pushed-back characters (stack)
static int pushback_count = 0;

/**
 * @brief Reads a character (pushed-back ones first) and counts lines.
 * 
 * @param[in] in source file
 * 
 * @return the character, or EOF
 */
static int next_char(FILE *in)
{
    int c;
    if (pushback_count > 0)
    {
        c = pushback[--pushback_count];
    }
    else
    {
        c = getc(in);
    }

    if (c == '\n')
    {
        line_no++;
    }
    return c;
}

/**
 * @brief Pushes a character back to the input (the last pushed is read first)
 * 
 * EOF is ignored. A pushed-back newline decrements the line number,
 * because next_char() counts it again.
 * 
 * @param[in] c character to push back
 * @param[in] in source file (unused, the pushback has its own stack)
 */
static void unget_char(int c, FILE *in)
{
    (void)in;   // kept for a stable signature; the pushback is stored in our own stack
    if (c == EOF)
    {
        return; // EOF doesn't need to be pushed back; subsequent reads will return EOF anyway
    }

    if (c == '\n')
    {
        line_no--;
    }
    assert(pushback_count < PUSHBACK_MAX);
    pushback[pushback_count++] = c;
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

/**
 * @brief Reads an operator that may be followed by '=' (e.g. '<' or '<=')
 * 
 * @param[in] in source file
 * @param[in] single token type without '='
 * @param[in] with_eq token type with '='
 * 
 * @return the matching token
 */
static Token read_op_with_optional_eq(FILE *in, TokenType single, TokenType with_eq)
{
    // check next character for '='
    int c = next_char(in);
    if (c == '=')
    {
        return make_token(with_eq);
    }
    // not '=', push back
    unget_char(c, in);
    return make_token(single);
}

/* PUBLIC INTERFACE */

/**
 * @brief Returns the next token from the source file
 * 
 * White space (space, tab, newline) is skipped, line ends are not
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

        // operators that can be followed by '='
        case '=': return read_op_with_optional_eq(input, TOKEN_ASSIGN, TOKEN_EQ);
        case '<': return read_op_with_optional_eq(input, TOKEN_LT, TOKEN_LE);
        case '>': return read_op_with_optional_eq(input, TOKEN_GT, TOKEN_GE);

        // standalone '!' is not valid in the basic specification; only '!=' is valid
        case '!':
        {
            if (next_char(input) == '=')
            {
                return make_token(TOKEN_NEQ);
            }
            lex_error("standalone '!' is not valid in the basic specification");
            break;
        }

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