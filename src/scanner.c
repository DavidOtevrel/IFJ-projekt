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
 *   krok 4: cisla (Int, Double); '.' za cislem bez cislice neni chyba (VALMEM: 5.toString) - DONE
 *   krok 5: retezce (jednoradkove i viceradkove) - DONE
 *   krok 6: komentare (radkove a vnorene bloky) - DONE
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

/** @brief Returns the next character without consuming it */
static int peek_char(FILE *in)
{
    int c = next_char(in);
    unget_char(c, in);
    return c;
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
 * @brief Reads a sequence of digits into the buffer (underscores between digits are skipped)
 * 
 * @param[in] in source file 
 * @param[in,out] b buffer the digits are appended to
 * 
 * @return number of digits read
 */
static size_t read_digits(FILE *in, Buffer *b)
{
    size_t count = 0;
    int c = next_char(in);
    while (1)
    {
        if (is_digit(c))
        {
            buf_push(b, (char)c);
            count++;
            c = next_char(in);
        }
        else if (c == '_' && count > 0) // handle underscores between digits
        {
            while (c == '_')
            {
                c = next_char(in);
            }

            if (!is_digit(c))          // must be followed by a digit
            {
                free(b->data);
                lex_error("underscore in a number must be followed by a digit");
            }
        }
        else
        {
            break;
        }
    }
    unget_char(c, in);
    return count;
}

/**
 * @brief Reads an Int or Double literal (fraction, exponent, optional 'd' suffix)
 * 
 * @param[in] in source file
 * 
 * @return TOKEN_INT_LITERAL or TOKEN_DOUBLE_LITERAL
 */
static Token read_number(FILE *in)
{
    Buffer b;
    buf_init(&b);
    int is_double = 0;

    // read integer part
    size_t int_digits = read_digits(in, &b);
    int leading_zero = (int_digits > 1 && b.data [0] == '0');

    int c = next_char(in); // next character after integer

    // read fractional part if '.' followed by a digit
    if (c == '.' && is_digit(peek_char(in)))
    {
        buf_push(&b, '.');
        read_digits(in, &b);
        is_double = 1;
        c = next_char(in);
    }

    // read exponent part (e/E)
    if (c == 'e' || c == 'E')
    {
        buf_push(&b, 'e');
        c = next_char(in);
        if (c == '+' || c == '-')
        {
            buf_push(&b, (char)c);
        }
        else
        {
            unget_char(c, in);
        }

        if (read_digits(in, &b) == 0)
        {
            free(b.data);
            lex_error("exponent must contain at least one digit");
        }
        is_double = 1;
        c = next_char(in);
    }

    // optional double suffix (d/D)
    if (is_double && (c == 'd' || c == 'D'))
    {
        c = next_char(in);
    }

    // checks for invalid trailing characters
    if (c != EOF && is_id_char(c))
    {
        free(b.data);
        lex_error("invalid character in a numeric literal");
    }
    unget_char(c, in);

    Token t;
    if (is_double)
    {
        t = make_token(TOKEN_DOUBLE_LITERAL);
        t.value.d = strtod(b.data, NULL);
    }
    else
    {
        if (leading_zero) // disallow leading zero for int
        {
            free(b.data);
            lex_error("non-zero Int literal cannot start with 0");
        }
        t = make_token(TOKEN_INT_LITERAL);
        t.value.i = strtoll(b.data, NULL, 10);
    }
    free(b.data);
    return t;
}

/* STRING LITERALS: single and multi-line lexing */

/**
 * @brief Wraps the buffer into a string token (the token takes over the buffer memory)
 * 
 * @param[in] b buffer with the string content
 * @param[in] start_line line where the literal starts
 * 
 * @return TOKEN_STRING_LITERAL
 */
static Token make_string_token(Buffer *b, int start_line)
{
    Token t = make_token(TOKEN_STRING_LITERAL); // base token
    t.line = start_line;                        // start line
    t.str = b->data;                            // move buffer data
    return t;
}

/**
 * @brief Reads a single-line string literal (opening quote already read)
 * 
 * Escape sequences are processed, a newline inside the string is an error
 * 
 * @param[in] in source file
 * @param[in] start_line line where the literal starts
 * 
 * @return TOKEN_STRING_LITERAL
 */
static Token read_single_line_string(FILE *in, int start_line)
{
    Buffer b;
    buf_init(&b);       // Init char buffer

    while (1)
    {
        int c = next_char(in);

        if (c == '"')   // end of string
            {
                break;
            }

        if(c == EOF)    //unexpected EOF
        {
            free(b.data);
            lex_error("unterminated string literal");
        } 

        if (c == '\n')  // newlines not allowed here
        {
            unget_char(c,in);
            free(b.data);
            lex_error("newline inside a single-line string literal");
        }

        if (c == '\\')  // handle escape sequences
        {
            int e = next_char(in);
            switch (e)
            {
            case '\\': buf_push(&b, '\\'); break;
            case '"':  buf_push(&b, '"');  break;
            case 'n':  buf_push(&b, '\n'); break;
            case 'r':  buf_push(&b, '\r'); break;
            case 't':  buf_push(&b, '\t'); break;
            default:
                if (e == '\n') unget_char(e,in);
                free(b.data);
                lex_error("invalid escape sequence in a string literal");
            }
        }
        else // regular character
        {
            buf_push(&b, (char)c);
        }
    }
    return make_string_token(&b, start_line);
}

/**
 * @brief Reads a multi-line string literal (opening triple quote already read)
 * 
 * The content is taken literally up to the closing triple quote
 * 
 * @param[in] in source file
 * @param[in] start_line line where the literal starts
 * 
 * @return TOKEN_STRING_LITERAL
 */
static Token read_multi_line_string(FILE *in, int start_line)
{
    Buffer b;
    buf_init(&b);           // init char buffer

    while(1)
    {
        int c = next_char(in);

        if (c == EOF)       // unterminated multi-line literal
        {
            free(b.data);
            lex_error("unterminated multi-line string literal");
        }
        if (c == '"')       // potential quote sequence
        {
            int c2 = next_char(in);
            if(c2 == '"')
            {
                int c3 = next_char(in);
                if (c3 == '"')
                {
                    break; // closing triple quote found
                }
                // only two quotes inside text 
                buf_push(&b, '"');
                buf_push(&b, '"');
                unget_char(c3, in);
                continue;
            }
            // only one quote inside text
            buf_push(&b, '"');
            unget_char(c2, in);
            continue;
        }
        buf_push(&b, (char)c); // regular character
    }
    return make_string_token(&b, start_line);
}

/* COMMENTS */
/** @brief Skips a line comment up to the newline (left for the caller) or EOF */
static void skip_line_comment(FILE *in)
{
    int  c = next_char(in);
    while (c != '\n' && c != EOF)   //read until EOF
    {
        c = next_char(in);
    }
    unget_char(c,in); // leave new line for caller
}

/**
 * @brief Skips a (possibly nested) block comment, the opening mark is already read 
 * 
 * @param[in] in source file
 * 
 * @return 1 if the comment contains a newline, otherwise 0 
 */
static int skip_block_comment(FILE *in)
{
    int depth = 1;          // nesting level tracker
    int had_newline = 0;    // newline flag
    int c = next_char(in);

    while (depth > 0)
    {
        if (c == EOF )      // unterminated block comment error
        {
           lex_error("unterminated block comment"); 
        }

        if (c == '\n')      // track newline inside comment
        {
            had_newline = 1;
        }

        if (c == '/')       // check for nested comment star '/*'
        {
            int n = next_char(in);
            if (n == '*')
            {
                depth++;    // increment depth
                c = next_char(in);
            }
            else
            {
                c = n;      // not nested, keep char
            }
            continue;
        }

        if (c == '*')       // check for close '*/'
        {
            int n = next_char(in);
            if (n == '/')
            {
                depth--;    // decrement depth
                if (depth == 0)
                {
                    break;  // fully closed
                }
                c = next_char(in);
            }
            else
            {
                c = n;
            }
            continue;
        }
        c = next_char(in);  // read next char
    }
    return had_newline;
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
 * White space (space, tab, newline) and comments are skipped, line ends are not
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

    int c;  // int, not char: must also fit EOF (-1)

    // skip white space and comments
    while (1)
    {
        c = next_char(input);

        if (c == ' ' || c == '\t' || c == '\n')
        {
            continue;
        }

        if (c == '/')
        {
            int n = peek_char(input);
            if (n == '/')   // line comment, the newline after it is skipped as white space
            {
                next_char(input);
                skip_line_comment(input);
                continue;
            }

            if (n == '*')   // block comment (may be nested)
            {
                next_char(input);
                skip_block_comment(input);
                continue;
            }
        }
        break;
    }

    if (is_id_start(c))
    {
        return read_word(input, c);
    }

    // number starting with a digit: give the digit back, read_number reads the whole lexeme
    if (is_digit(c))
    {
        unget_char(c, input);
        return read_number(input);
    }

    switch (c)
    {
        case EOF: return make_token(TOKEN_EOF);

        case '@': return read_at_main(input);

        // string literals dispatch: "", "...", or """..."""
        case '"':
        {
            int start_line = line_no;
            int c1 = next_char(input);
            if (c1 == '"') // potential multi-line or empty string
            {
                int c2 = next_char(input);
                if (c2 == '"') // triple quote: """..."""
                {
                    return read_multi_line_string(input, start_line);
                }
                // two quotes only: "" (empty string)
                unget_char(c2, input);
                Buffer b; 
                buf_init(&b);
                return make_string_token(&b, start_line);
            }
            // single quote followed by something else "..."
            unget_char(c1, input);
            return read_single_line_string(input, start_line);
        }

        // single-character tokens
        case '(': return make_token(TOKEN_LPAR);
        case ')': return make_token(TOKEN_RPAR);
        case ',': return make_token(TOKEN_COMMA);
        case ':': return make_token(TOKEN_COLON);
        case ';': return make_token(TOKEN_SEMICOLON);
        // '.' is either the start of a number (.5) or TOKEN_DOT
        case '.':
            if (is_digit(peek_char(input)))
            {
                unget_char('.', input);
                return read_number(input);
            }
            return make_token(TOKEN_DOT);
        case '+': return make_token(TOKEN_PLUS);
        case '-': return make_token(TOKEN_MINUS);
        case '*': return make_token(TOKEN_MUL);
        // comments are skipped above, a '/' that gets here is division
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