/**
 * IFJ26
 * @file test_words.cpp
 * @brief Unit tests for Step 3: keywords, identifiers, case sensitivity, @main, and pushback.
 */

#include "test_helpers.h"

static void expect_identifier(const std::string& name) {
    SCOPED_TRACE(name);
    auto tokens = lex(name);
    ASSERT_EQ(tokens.size(), 2u);
    EXPECT_EQ(tokens[0].type, TOKEN_IDENTIFIER);
    EXPECT_EQ(tokens[0].str, name);
    EXPECT_EQ(tokens[1].type, TOKEN_EOF);
}

TEST(Words, BasicKeywords) {
    EXPECT_EQ(types("def"),    (std::vector<TokenType>{TOKEN_KW_DEF, TOKEN_EOF}));
    EXPECT_EQ(types("do"),     (std::vector<TokenType>{TOKEN_KW_DO, TOKEN_EOF}));
    EXPECT_EQ(types("else"),   (std::vector<TokenType>{TOKEN_KW_ELSE, TOKEN_EOF}));
    EXPECT_EQ(types("if"),     (std::vector<TokenType>{TOKEN_KW_IF, TOKEN_EOF}));
    EXPECT_EQ(types("import"), (std::vector<TokenType>{TOKEN_KW_IMPORT, TOKEN_EOF}));
    EXPECT_EQ(types("return"), (std::vector<TokenType>{TOKEN_KW_RETURN, TOKEN_EOF}));
    EXPECT_EQ(types("then"),   (std::vector<TokenType>{TOKEN_KW_THEN, TOKEN_EOF}));
    EXPECT_EQ(types("val"),    (std::vector<TokenType>{TOKEN_KW_VAL, TOKEN_EOF}));
    EXPECT_EQ(types("var"),    (std::vector<TokenType>{TOKEN_KW_VAR, TOKEN_EOF}));
    EXPECT_EQ(types("while"),  (std::vector<TokenType>{TOKEN_KW_WHILE, TOKEN_EOF}));
    EXPECT_EQ(types("Int"),    (std::vector<TokenType>{TOKEN_KW_INT, TOKEN_EOF}));
    EXPECT_EQ(types("Double"), (std::vector<TokenType>{TOKEN_KW_DOUBLE, TOKEN_EOF}));
    EXPECT_EQ(types("String"), (std::vector<TokenType>{TOKEN_KW_STRING, TOKEN_EOF}));
    EXPECT_EQ(types("Unit"),   (std::vector<TokenType>{TOKEN_KW_UNIT, TOKEN_EOF}));
}

TEST(Words, CaseSensitivity) {
    EXPECT_EQ(types("int"),    (std::vector<TokenType>{TOKEN_IDENTIFIER, TOKEN_EOF}));
    EXPECT_EQ(types("INT"),    (std::vector<TokenType>{TOKEN_IDENTIFIER, TOKEN_EOF}));
    EXPECT_EQ(types("If"),     (std::vector<TokenType>{TOKEN_IDENTIFIER, TOKEN_EOF}));
    EXPECT_EQ(types("DEF"),    (std::vector<TokenType>{TOKEN_IDENTIFIER, TOKEN_EOF}));
    EXPECT_EQ(types("double"), (std::vector<TokenType>{TOKEN_IDENTIFIER, TOKEN_EOF}));
    EXPECT_EQ(types("string"), (std::vector<TokenType>{TOKEN_IDENTIFIER, TOKEN_EOF}));
    EXPECT_EQ(types("unit"),   (std::vector<TokenType>{TOKEN_IDENTIFIER, TOKEN_EOF}));
}

TEST(Words, KeywordAsPrefixOrSuffix) {
    EXPECT_EQ(types("ifx"),        (std::vector<TokenType>{TOKEN_IDENTIFIER, TOKEN_EOF}));
    EXPECT_EQ(types("xif"),        (std::vector<TokenType>{TOKEN_IDENTIFIER, TOKEN_EOF}));
    EXPECT_EQ(types("iff"),        (std::vector<TokenType>{TOKEN_IDENTIFIER, TOKEN_EOF}));
    EXPECT_EQ(types("define"),     (std::vector<TokenType>{TOKEN_IDENTIFIER, TOKEN_EOF}));
    EXPECT_EQ(types("do1"),        (std::vector<TokenType>{TOKEN_IDENTIFIER, TOKEN_EOF}));
    EXPECT_EQ(types("Int2"),       (std::vector<TokenType>{TOKEN_IDENTIFIER, TOKEN_EOF}));
    EXPECT_EQ(types("val_"),       (std::vector<TokenType>{TOKEN_IDENTIFIER, TOKEN_EOF}));
    EXPECT_EQ(types("while_loop"), (std::vector<TokenType>{TOKEN_IDENTIFIER, TOKEN_EOF}));
}

TEST(Words, ValidIdentifiersAndStr) {
    expect_identifier("abc");
    expect_identifier("a1");
    expect_identifier("x_1");
    expect_identifier("Foo");
    expect_identifier("_x");
    expect_identifier("_1");
    expect_identifier("__");
}

TEST(Words, StandaloneUnderscoreError) {
    EXPECT_LEX_ERROR("_", ERR_LEXICAL);
}

TEST(Words, WordTerminatorsAndPushback) {
    EXPECT_EQ(types("a+b"),   (std::vector<TokenType>{TOKEN_IDENTIFIER, TOKEN_PLUS, TOKEN_IDENTIFIER, TOKEN_EOF}));
    EXPECT_EQ(types("a(b)"),  (std::vector<TokenType>{TOKEN_IDENTIFIER, TOKEN_LPAR, TOKEN_IDENTIFIER, TOKEN_RPAR, TOKEN_EOF}));
    EXPECT_EQ(types("a,b"),   (std::vector<TokenType>{TOKEN_IDENTIFIER, TOKEN_COMMA, TOKEN_IDENTIFIER, TOKEN_EOF}));
    EXPECT_EQ(types("a:Int"), (std::vector<TokenType>{TOKEN_IDENTIFIER, TOKEN_COLON, TOKEN_KW_INT, TOKEN_EOF}));
    EXPECT_EQ(types("a=b"),   (std::vector<TokenType>{TOKEN_IDENTIFIER, TOKEN_ASSIGN, TOKEN_IDENTIFIER, TOKEN_EOF}));
    EXPECT_EQ(types("a.b"),   (std::vector<TokenType>{TOKEN_IDENTIFIER, TOKEN_DOT, TOKEN_IDENTIFIER, TOKEN_EOF}));
    EXPECT_EQ(types("a<=b"),  (std::vector<TokenType>{TOKEN_IDENTIFIER, TOKEN_LE, TOKEN_IDENTIFIER, TOKEN_EOF}));
    EXPECT_EQ(types("abc"),   (std::vector<TokenType>{TOKEN_IDENTIFIER, TOKEN_EOF}));
}

TEST(Words, LongIdentifiersRealloc) {
    expect_identifier(std::string(100, 'x'));
    expect_identifier(std::string(1000, 'y'));
}

TEST(Words, AtMainValid) {
    EXPECT_EQ(types("@main"),     (std::vector<TokenType>{TOKEN_AT_MAIN, TOKEN_EOF}));
    EXPECT_EQ(types("@main def"), (std::vector<TokenType>{TOKEN_AT_MAIN, TOKEN_KW_DEF, TOKEN_EOF}));
}

TEST(Words, AtMainErrors) {
    EXPECT_LEX_ERROR("@", ERR_LEXICAL);
    EXPECT_LEX_ERROR("@ main", ERR_LEXICAL);
    EXPECT_LEX_ERROR("@Main", ERR_LEXICAL);
    EXPECT_LEX_ERROR("@mai", ERR_LEXICAL);
    EXPECT_LEX_ERROR("@mainx", ERR_LEXICAL);
    EXPECT_LEX_ERROR("@main1", ERR_LEXICAL);
    EXPECT_LEX_ERROR("@main_", ERR_LEXICAL);
}

TEST(Words, LineNumbers) {
    auto tokens = lex("def\nfoo\nbar");
    ASSERT_EQ(tokens.size(), 4u);
    EXPECT_EQ(tokens[0].type, TOKEN_KW_DEF);
    EXPECT_EQ(tokens[0].line, 1);
    EXPECT_EQ(tokens[1].type, TOKEN_IDENTIFIER);
    EXPECT_EQ(tokens[1].line, 2);
    EXPECT_EQ(tokens[2].type, TOKEN_IDENTIFIER);
    EXPECT_EQ(tokens[2].line, 3);
}

TEST(Words, RealisticSequence) {
    EXPECT_EQ(types("def foo(x: Int): Int"), (std::vector<TokenType>{
        TOKEN_KW_DEF,
        TOKEN_IDENTIFIER,
        TOKEN_LPAR,
        TOKEN_IDENTIFIER,
        TOKEN_COLON,
        TOKEN_KW_INT,
        TOKEN_RPAR,
        TOKEN_COLON,
        TOKEN_KW_INT,
        TOKEN_EOF
    }));
}

TEST(Words, StandaloneAtBeforeNewlineReportsCorrectLine)
{
    EXPECT_EXIT(lex("@\n"), ::testing::ExitedWithCode(ERR_LEXICAL), "line 1");
}
