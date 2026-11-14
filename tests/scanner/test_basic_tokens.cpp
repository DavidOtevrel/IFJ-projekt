/**
 * IFJ26
 * @file test_basic_tokens.cpp
 * @brief Unit tests for Step 1: basic tokens, whitespace, EOF, and lexical errors.
 */

#include "test_helpers.h"

TEST(BasicTokens, EmptyInput) {
    EXPECT_EQ(types(""), (std::vector<TokenType>{TOKEN_EOF}));
}

TEST(BasicTokens, WhitespaceAndEmptyLines) {
    EXPECT_EQ(types("   \n\n\t  \n   "), (std::vector<TokenType>{TOKEN_EOF}));
}

TEST(BasicTokens, SingleCharacters) {
    EXPECT_EQ(types("+"), (std::vector<TokenType>{TOKEN_PLUS, TOKEN_EOF}));
    EXPECT_EQ(types("-"), (std::vector<TokenType>{TOKEN_MINUS, TOKEN_EOF}));
    EXPECT_EQ(types("*"), (std::vector<TokenType>{TOKEN_MUL, TOKEN_EOF}));
    EXPECT_EQ(types("/"), (std::vector<TokenType>{TOKEN_DIV, TOKEN_EOF}));
    EXPECT_EQ(types(":"), (std::vector<TokenType>{TOKEN_COLON, TOKEN_EOF}));
    EXPECT_EQ(types(";"), (std::vector<TokenType>{TOKEN_SEMICOLON, TOKEN_EOF}));
    EXPECT_EQ(types(","), (std::vector<TokenType>{TOKEN_COMMA, TOKEN_EOF}));
    EXPECT_EQ(types("."), (std::vector<TokenType>{TOKEN_DOT, TOKEN_EOF}));
    // Závorky testujeme v páru kvůli počítání hloubky závorek ve scanneru
    EXPECT_EQ(types("()"), (std::vector<TokenType>{TOKEN_LPAR, TOKEN_RPAR, TOKEN_EOF}));
}

TEST(BasicTokens, MultipleTokensSpacing) {
    auto expected = std::vector<TokenType>{
        TOKEN_PLUS, TOKEN_MINUS, TOKEN_MUL, TOKEN_DIV, TOKEN_EOF
    };
    EXPECT_EQ(types("+-*/"), expected);
    EXPECT_EQ(types("+ - * /"), expected);
}

TEST(BasicTokens, LineNumbers) {
    auto tokens = lex("\n+\n\n*");

    ASSERT_EQ(tokens.size(), 3u);  
    EXPECT_EQ(tokens[0].type, TOKEN_PLUS);
    EXPECT_EQ(tokens[0].line, 2);

    EXPECT_EQ(tokens[1].type, TOKEN_MUL);
    EXPECT_EQ(tokens[1].line, 4);
}

TEST(BasicTokens, UnknownCharacterDeathTest) {
    EXPECT_LEX_ERROR("#", ERR_LEXICAL);
    EXPECT_LEX_ERROR("`", ERR_LEXICAL);
}

TEST(BasicTokens, LeadingTabError) {
    EXPECT_LEX_ERROR("\t+", ERR_LEXICAL);
}

TEST(BasicTokens, TabInsideLineIsFine) {
    EXPECT_EQ(types("+\t+"), (std::vector<TokenType>{TOKEN_PLUS, TOKEN_PLUS, TOKEN_EOF}));
}
TEST(BasicTokens, CrLfLineEnds) {
    using V = std::vector<TokenType>;
    EXPECT_EQ(types("a\r\nb"), (V{TOKEN_IDENTIFIER, TOKEN_IDENTIFIER, TOKEN_EOF}));
    EXPECT_EQ(types("a\r\n  b\r\n"), (V{TOKEN_IDENTIFIER, TOKEN_INDENT, TOKEN_IDENTIFIER, TOKEN_DEDENT, TOKEN_EOF}));
    EXPECT_EQ(types("a // c\r\nb"), (V{TOKEN_IDENTIFIER, TOKEN_IDENTIFIER, TOKEN_EOF}));
    EXPECT_EQ(types("a /* \r\n */\r\nb"), (V{TOKEN_IDENTIFIER, TOKEN_IDENTIFIER, TOKEN_EOF}));
    EXPECT_EQ(types("f(a,\r\n  b)"), (V{TOKEN_IDENTIFIER, TOKEN_LPAR, TOKEN_IDENTIFIER, TOKEN_COMMA, TOKEN_IDENTIFIER, TOKEN_RPAR, TOKEN_EOF}));

    auto tokens = lex("a\r\n\r\nb");
    ASSERT_EQ(tokens.size(), 3u);
    EXPECT_EQ(tokens[0].line, 1);
    EXPECT_EQ(tokens[1].line, 3);
}

TEST(BasicTokens, LoneCarriageReturnError) {
    EXPECT_LEX_ERROR("\r", ERR_LEXICAL);
    EXPECT_LEX_ERROR("a\rb", ERR_LEXICAL);
    EXPECT_LEX_ERROR("a\r", ERR_LEXICAL);
}
