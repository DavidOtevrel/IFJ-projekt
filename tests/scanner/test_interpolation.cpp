/**
 * IFJ26
 * @file test_interpolation.cpp
 * @brief Unit tests for Step 10: interpolated string literals (`s"..."`, `s"""..."""`), escape sequences, nesting depth, and errors.
 */

#include "test_helpers.h"

namespace {

struct Tk {
    TokenType type;
    std::string str;
    Tk(TokenType t, const std::string& s = "") : type(t), str(s) {}
};

const Tk BEGIN(TOKEN_INTERP_BEGIN);
const Tk END(TOKEN_INTERP_END);
const Tk EXPR_BEGIN(TOKEN_INTERP_EXPR_BEGIN);
const Tk EXPR_END(TOKEN_INTERP_EXPR_END);

Tk TEXT(const std::string& s) { return Tk(TOKEN_INTERP_TEXT, s); }
Tk VAR(const std::string& s)  { return Tk(TOKEN_INTERP_VAR, s); }
Tk ID(const std::string& s)   { return Tk(TOKEN_IDENTIFIER, s); }
Tk STR(const std::string& s)  { return Tk(TOKEN_STRING_LITERAL, s); }

void expect_tokens(const std::string& src, const std::vector<Tk>& expected) {
    SCOPED_TRACE(src);
    auto tokens = lex(src);
    ASSERT_EQ(tokens.size(), expected.size() + 1);
    for (size_t i = 0; i < expected.size(); ++i) {
        SCOPED_TRACE(i);
        EXPECT_EQ(tokens[i].type, expected[i].type);
        EXPECT_EQ(tokens[i].str, expected[i].str);
    }
    EXPECT_EQ(tokens.back().type, TOKEN_EOF);
}

std::string nested(int depth) {
    std::string s;
    for (int i = 0; i < depth; ++i) {
        s += "s\"${";
    }
    s += "1";
    for (int i = 0; i < depth; ++i) {
        s += "}\"";
    }
    return s;
}

}  // namespace

TEST(Interpolation, BasicAndVariables) {
    expect_tokens(R"(s"")",              {BEGIN, END});
    expect_tokens(R"(s"abc")",           {BEGIN, TEXT("abc"), END});
    expect_tokens(R"STR(s"""abc""")STR", {BEGIN, TEXT("abc"), END});
    expect_tokens(R"STR(s"""""")STR",    {BEGIN, END});
    expect_tokens(R"(s"$x")",            {BEGIN, VAR("x"), END});
    expect_tokens(R"(s"a$x")",           {BEGIN, TEXT("a"), VAR("x"), END});
    expect_tokens(R"(s"$x.")",           {BEGIN, VAR("x"), TEXT("."), END});
    expect_tokens(R"(s"$a$b")",          {BEGIN, VAR("a"), VAR("b"), END});
    expect_tokens(R"(s"$a_b1 z")",       {BEGIN, VAR("a_b1"), TEXT(" z"), END});
}

TEST(Interpolation, DollarEscape) {
    expect_tokens(R"(s"$$")",              {BEGIN, TEXT("$"), END});
    expect_tokens(R"(s"a$$b")",            {BEGIN, TEXT("a$b"), END});
    expect_tokens(R"(s"$$$x")",            {BEGIN, TEXT("$"), VAR("x"), END});
    expect_tokens(R"(s"$$x")",             {BEGIN, TEXT("$x"), END});
    expect_tokens(R"STR(s"""$$$x""")STR",  {BEGIN, TEXT("$"), VAR("x"), END});
    expect_tokens(R"STR(s"""$$x""")STR",   {BEGIN, TEXT("$x"), END});
}

TEST(Interpolation, Expressions) {
    expect_tokens(R"(s"${n + 1}")", {
        BEGIN, EXPR_BEGIN, ID("n"), TOKEN_PLUS, TOKEN_INT_LITERAL, EXPR_END, END
    });
    expect_tokens(R"(s"${f(1)}")", {
        BEGIN, EXPR_BEGIN, ID("f"), TOKEN_LPAR, TOKEN_INT_LITERAL, TOKEN_RPAR, EXPR_END, END
    });
    expect_tokens(R"(s"${}")", {
        BEGIN, EXPR_BEGIN, EXPR_END, END
    });
    expect_tokens(R"(s"${"x"}")", {
        BEGIN, EXPR_BEGIN, STR("x"), EXPR_END, END
    });
    expect_tokens(R"(s"${s"x"}")", {
        BEGIN, EXPR_BEGIN, BEGIN, TEXT("x"), END, EXPR_END, END
    });
    expect_tokens(R"(s"a${s"b$c"}d")", {
        BEGIN, TEXT("a"), EXPR_BEGIN, BEGIN, TEXT("b"), VAR("c"), END, EXPR_END, TEXT("d"), END
    });
    expect_tokens(R"(s"$name${n + 1} costs $$0")", {
        BEGIN, VAR("name"), EXPR_BEGIN, ID("n"), TOKEN_PLUS, TOKEN_INT_LITERAL, EXPR_END, TEXT(" costs $0"), END
    });
    expect_tokens("s\"${\n    x\n    + 1}\"", {
        BEGIN, EXPR_BEGIN, ID("x"), TOKEN_PLUS, TOKEN_INT_LITERAL, EXPR_END, END
    });
}

TEST(Interpolation, EscapesAndBrackets) {
    expect_tokens(R"(s"a\"b\n\t\\")", {BEGIN, TEXT("a\"b\n\t\\"), END});
    expect_tokens(R"(s"a}b")",        {BEGIN, TEXT("a}b"), END});
    expect_tokens(R"(s"a{b")",        {BEGIN, TEXT("a{b"), END});
}

TEST(Interpolation, MultiLineInterpolated) {
    expect_tokens(R"STR(s"""a "q" b ""c""")STR", {BEGIN, TEXT("a \"q\" b \"\"c"), END});
    expect_tokens(R"STR(s"""a\tb""")STR",        {BEGIN, TEXT(R"(a\tb)"), END});
    expect_tokens(R"STR(s"""$$ ${x} $y""")STR", {
        BEGIN, TEXT("$ "), EXPR_BEGIN, ID("x"), EXPR_END, TEXT(" "), VAR("y"), END
    });
    expect_tokens("s\"\"\"l1\nl2\"\"\"",        {BEGIN, TEXT("l1\nl2"), END});
    expect_tokens("s\"\"\"l1\n$x\nl3\"\"\"",    {BEGIN, TEXT("l1\n"), VAR("x"), TEXT("\nl3"), END});
}

TEST(Interpolation, MultiLineExtraQuotes) {
    expect_tokens(R"STR(s"""a"""")STR",  {BEGIN, TEXT("a\""), END});
    expect_tokens(R"STR(s"""""""")STR",  {BEGIN, TEXT("\"\""), END});
    expect_tokens(R"STR(s"""a""" + b)STR", {BEGIN, TEXT("a"), END, TOKEN_PLUS, ID("b")});
}

TEST(Interpolation, NotInterpolated) {
    expect_tokens(R"(xs"a")",  {ID("xs"), STR("a")});
    expect_tokens(R"(s1"a")",  {ID("s1"), STR("a")});
    expect_tokens(R"(s "a")",  {ID("s"), STR("a")});
    expect_tokens(R"(S"a")",   {ID("S"), STR("a")});
    expect_tokens(R"(sum"a")", {ID("sum"), STR("a")});
    expect_tokens("s",         {ID("s")});
    expect_tokens("s + 1",     {ID("s"), TOKEN_PLUS, TOKEN_INT_LITERAL});
}

TEST(Interpolation, CombinationsAndRules) {
    expect_tokens(R"(s"a" + s"b")", {
        BEGIN, TEXT("a"), END, TOKEN_PLUS, BEGIN, TEXT("b"), END
    });
    expect_tokens(R"(f(s"a", 1))", {
        ID("f"), TOKEN_LPAR, BEGIN, TEXT("a"), END, TOKEN_COMMA, TOKEN_INT_LITERAL, TOKEN_RPAR
    });

    EXPECT_EQ(types_rules("x = s\"a\"\ny", "OOOOOROO"), (std::vector<TokenType>{
        TOKEN_IDENTIFIER, TOKEN_ASSIGN, TOKEN_INTERP_BEGIN, TOKEN_INTERP_TEXT, TOKEN_INTERP_END,
        TOKEN_EOL, TOKEN_IDENTIFIER, TOKEN_EOF
    }));
    EXPECT_EQ(types_rules("s\"\"\"a\nb\"\"\"", "FFFO"), (std::vector<TokenType>{
        TOKEN_INTERP_BEGIN, TOKEN_INTERP_TEXT, TOKEN_INTERP_END, TOKEN_EOF
    }));
}

TEST(Interpolation, ErrorsLexical) {
    EXPECT_LEX_ERROR(R"(s"a)",        ERR_LEXICAL);
    EXPECT_LEX_ERROR("s\"a\nb\"",     ERR_LEXICAL);
    EXPECT_LEX_ERROR(R"(s"\q")",      ERR_LEXICAL);
    EXPECT_LEX_ERROR(R"(s"$")",       ERR_LEXICAL);
    EXPECT_LEX_ERROR(R"(s"a$")",      ERR_LEXICAL);
    EXPECT_LEX_ERROR(R"(s"$1")",      ERR_LEXICAL);
    EXPECT_LEX_ERROR(R"(s"$_")",      ERR_LEXICAL);
    EXPECT_LEX_ERROR(R"(s"${)",       ERR_LEXICAL);
    EXPECT_LEX_ERROR(R"(s"${x)",      ERR_LEXICAL);
    EXPECT_LEX_ERROR(R"(s"${x")",     ERR_LEXICAL);
    EXPECT_LEX_ERROR(R"(s"${{}}")",   ERR_LEXICAL);
    EXPECT_LEX_ERROR("s\"${\nx}\"",   ERR_LEXICAL);
    EXPECT_LEX_ERROR("s\"\"\"abc",    ERR_LEXICAL);
    EXPECT_LEX_ERROR("s\"\"\"abc\n$", ERR_LEXICAL);
    EXPECT_LEX_ERROR("$",             ERR_LEXICAL);
    EXPECT_LEX_ERROR("}",             ERR_LEXICAL);
    EXPECT_LEX_ERROR("${",            ERR_LEXICAL);
}

TEST(Interpolation, NestingDepthValid) {
    auto tokens = lex(nested(16));
    EXPECT_EQ(tokens.size(), 4u * 16 + 2);
    EXPECT_EQ(tokens.back().type, TOKEN_EOF);
}

TEST(Interpolation, NestingDepthError) {
    EXPECT_LEX_ERROR(nested(17), ERR_LEXICAL);
}

TEST(Interpolation, LineNumbers) {
    auto tokens = lex("x\ns\"a\"\ny");
    ASSERT_EQ(tokens.size(), 6u);
    EXPECT_EQ(tokens[0].type, TOKEN_IDENTIFIER);
    EXPECT_EQ(tokens[0].line, 1);
    EXPECT_EQ(tokens[1].type, TOKEN_INTERP_BEGIN);
    EXPECT_EQ(tokens[1].line, 2);
    EXPECT_EQ(tokens[2].type, TOKEN_INTERP_TEXT);
    EXPECT_EQ(tokens[2].line, 2);
    EXPECT_EQ(tokens[3].type, TOKEN_INTERP_END);
    EXPECT_EQ(tokens[3].line, 2);
    EXPECT_EQ(tokens[4].type, TOKEN_IDENTIFIER);
    EXPECT_EQ(tokens[4].line, 3);
}

TEST(Interpolation, LineNumbersMultiLine) {
    auto tokens = lex("x\ns\"\"\"a\nb$c\nd\"\"\"\ny");
    ASSERT_EQ(tokens.size(), 8u);
    EXPECT_EQ(tokens[1].type, TOKEN_INTERP_BEGIN);
    EXPECT_EQ(tokens[1].line, 2);
    EXPECT_EQ(tokens[3].type, TOKEN_INTERP_VAR);
    EXPECT_EQ(tokens[3].line, 3);
    EXPECT_EQ(tokens[5].type, TOKEN_INTERP_END);
    EXPECT_EQ(tokens[5].line, 4);
    EXPECT_EQ(tokens[6].type, TOKEN_IDENTIFIER);
    EXPECT_EQ(tokens[6].line, 5);
}

TEST(Interpolation, MultiLineInterpTextKeepsStartLine)
{
    auto tokens1 = lex("s\"\"\"line1\nline2\"\"\"");
    ASSERT_GE(tokens1.size(), 3u);
    EXPECT_EQ(tokens1[1].type, TOKEN_INTERP_TEXT);
    EXPECT_EQ(tokens1[1].line, 1);

    auto tokens2 = lex("s\"\"\"line1\nline2\n$x\"\"\"");
    ASSERT_GE(tokens2.size(), 4u);
    EXPECT_EQ(tokens2[1].type, TOKEN_INTERP_TEXT);
    EXPECT_EQ(tokens2[1].line, 1);
    EXPECT_EQ(tokens2[2].type, TOKEN_INTERP_VAR);
    EXPECT_EQ(tokens2[2].line, 3);
}

TEST(Interpolation, InvalidDollarBeforeNewlineReportsCorrectLine)
{
    EXPECT_EXIT(lex("s\"\"\"$\n\"\"\""), ::testing::ExitedWithCode(ERR_LEXICAL), "line 1");
}

TEST(Interpolation, KeywordAsInterpolatedVarError) {
    EXPECT_LEX_ERROR(R"(s"$if")",         ERR_LEXICAL);
    EXPECT_LEX_ERROR(R"(s"$val")",        ERR_LEXICAL);
    EXPECT_LEX_ERROR(R"(s"$def")",        ERR_LEXICAL);
    EXPECT_LEX_ERROR(R"(s"$true")",       ERR_LEXICAL);
    EXPECT_LEX_ERROR(R"(s"$Int")",        ERR_LEXICAL);
    EXPECT_LEX_ERROR(R"STR(s"""$while""")STR", ERR_LEXICAL);

    // names that only start with a keyword (or differ in case) are normal variables
    expect_tokens(R"(s"$ifx")",     {BEGIN, VAR("ifx"), END});
    expect_tokens(R"(s"$If")",      {BEGIN, VAR("If"), END});
    expect_tokens(R"(s"$Boolean1")", {BEGIN, VAR("Boolean1"), END});
}
