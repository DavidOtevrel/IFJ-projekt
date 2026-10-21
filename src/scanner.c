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
 *   krok 3: identifikatory, klicova slova, @main - DONE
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
#include <string.h>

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

/** @brief Prints an out-of-memory error to stderr and exits with ERR_INTERNAL (99). */
static void internal_error(void)
{
    fprintf(stderr, "Internal compiler error: Out of memory\n");
    exit(ERR_INTERNAL);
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

/* CHARACTER CLASSIFICATION (ASCII, locale independent) */

/** @brief Checks if c is a decimal digit. */
static int is_digit(int c)
{
    return c >= '0' && c <= '9';
}

/** @brief Checks if c can start an identifier (letter or '_') */
static int is_id_start(int c)
{
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_';
}

/** @brief Checks if c can be part of an identifier (letter, digit or '_') */
static int is_id_char(int c)
{
    return is_id_start(c) || is_digit(c);
}

/* GROWING BUFFER FOR LEXEME TEXT (IDENTIFIER, STRING) */

/** @brief Growing text buffer for lexemes. */
typedef struct 
{
    char *data; /**< text, always null-terminated */
    size_t len; /**< current length */
    size_t cap; /**< allocated size */
} Buffer;

/** @brief Initializes the buffer with a capacity of 16 */
static void buf_init(Buffer *b)
{
    b->cap = 16;
    b->len = 0;
    b->data = malloc(b->cap);
    if (b->data == NULL)
    {
        internal_error();
    }
    b->data[0] = '\0';
}

/** @brief Appends a character to the buffer, growing it when needed */
static void buf_push(Buffer *b, char c)
{
    if (b->len + 1 >= b->cap) // space for the character and the null terminator
    {
        size_t new_cap = b->cap * 2;
        char *tmp = realloc(b->data, new_cap);
        if (tmp == NULL)
        {
            free(b->data);
            internal_error();
        }
        b->data = tmp;
        b->cap = new_cap;
    }
    b->data[b->len++] = c;
    b->data[b->len] = '\0';
}

/* IDENTIFIERS, KEYWORDS, @main */

static const struct 
{
    const char *name;
    TokenType type;
} keywords[] = {
    {"def", TOKEN_KW_DEF},
    {"do", TOKEN_KW_DO},
    {"else", TOKEN_KW_ELSE},
    {"if", TOKEN_KW_IF},
    {"import", TOKEN_KW_IMPORT},
    {"return", TOKEN_KW_RETURN},
    {"then", TOKEN_KW_THEN},
    {"val", TOKEN_KW_VAL},
    {"var", TOKEN_KW_VAR},
    {"while", TOKEN_KW_WHILE},
    {"Int", TOKEN_KW_INT},
    {"Double", TOKEN_KW_DOUBLE},
    {"String", TOKEN_KW_STRING},
    {"Unit", TOKEN_KW_UNIT},
};

/**
 * @brief Reads an identifier or a keyword (case-sensitive)
 * 
 * The character that ends the word is pushed back.
 * 
 * @param[in] in source file
 * @param[in] first first character, already read
 * 
 * @return keyword token, or TOKEN_IDENTIFIER (name in str, freed by free_token)
 */
static Token read_word(FILE *in, int first)
{
    Buffer b;
    buf_init(&b);
    buf_push(&b, (char)first);

    int c = next_char(in);
    while (c != EOF && is_id_char(c))
    {
        buf_push(&b,(char)c);
        c = next_char(in);
    }
    unget_char(c, in);

    // standalone '_' is not an identifier (used only in extensions)
    if (b.len == 1 && b.data[0] == '_')
    {
        free(b.data);
        lex_error("standalone '_' is not a valid identifier");
    }

    // is it a keyword
    size_t count = sizeof(keywords) / sizeof(keywords[0]);
    for (size_t i = 0; i < count; i++)
    {
    
        if (strcmp(b.data, keywords[i].name) == 0)
        {
            free(b.data);
            return make_token(keywords[i].type);
        }
        
    }
    Token t = make_token(TOKEN_IDENTIFIER);
    t.str = b.data; // memory ownership is transferred to the token; freed by free_token
    return t;
}

/**
 * @brief Reads the rest of the '\@main' annotation ('@' is already read)
 * 
 * 'main' must follow immediately and no identifier character may follow it ('@mainx' is an error)
 * 
 * @param[in] in source file
 * 
 * @return TOKEN_AT_MAIN
 */
static Token read_at_main(FILE *in)
{
    const char *expected = "main";
    for (const char *p = expected; *p != '\0'; p++)
    {
        int c = next_char(in);
        if (c != *p)
        {
            lex_error("'@' must be immediately followed by 'main'");
        }
    }

    int c = next_char(in);
    if (c != EOF && is_id_char(c))
    {
        lex_error("identifier cannot continue after '@main'");
    }
    unget_char(c, in);
    return make_token(TOKEN_AT_MAIN);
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

    if (is_id_start(c))
    {
        return read_word(input, c);
    }

    switch (c)
    {
        case EOF: return make_token(TOKEN_EOF);

        case '@': return read_at_main(input);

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