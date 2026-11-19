/**
 * IFJ26
 * @file test_operators.cpp
 * @brief Unit tests for Step 2: relational and assignment operators, pushback edge cases.
 */

#include "test_helpers.h"

TEST(Operators, SingleOperatorsBeforeEOF) {
    EXPECT_EQ(types("="),  (std::vector<TokenType>{TOKEN_ASSIGN, TOKEN_EOF}));
    EXPECT_EQ(types("<"),  (std::vector<TokenType>{TOKEN_LT,     TOKEN_EOF}));
    EXPECT_EQ(types(">"),  (std::vector<TokenType>{TOKEN_GT,     TOKEN_EOF}));
    EXPECT_EQ(types("=="), (std::vector<TokenType>{TOKEN_EQ,     TOKEN_EOF}));
    EXPECT_EQ(types("!="), (std::vector<TokenType>{TOKEN_NEQ,    TOKEN_EOF}));
    EXPECT_EQ(types("<="), (std::vector<TokenType>{TOKEN_LE,     TOKEN_EOF}));
    EXPECT_EQ(types(">="), (std::vector<TokenType>{TOKEN_GE,     TOKEN_EOF}));
}

TEST(Operators, SpacingAndPushback) {
    EXPECT_EQ(types("= ="), (std::vector<TokenType>{TOKEN_ASSIGN, TOKEN_ASSIGN, TOKEN_EOF}));
    EXPECT_EQ(types("< ="), (std::vector<TokenType>{TOKEN_LT, TOKEN_ASSIGN, TOKEN_EOF}));
    EXPECT_EQ(types("> ="), (std::vector<TokenType>{TOKEN_GT, TOKEN_ASSIGN, TOKEN_EOF}));
}

TEST(Operators, ConsecutiveOperatorSequences) {
    EXPECT_EQ(types("==="), (std::vector<TokenType>{TOKEN_EQ, TOKEN_ASSIGN, TOKEN_EOF}));
    EXPECT_EQ(types("<=="), (std::vector<TokenType>{TOKEN_LE, TOKEN_ASSIGN, TOKEN_EOF}));
    EXPECT_EQ(types(">=="), (std::vector<TokenType>{TOKEN_GE, TOKEN_ASSIGN, TOKEN_EOF}));

    EXPECT_EQ(types("====="), (std::vector<TokenType>{
        TOKEN_EQ, TOKEN_EQ, TOKEN_ASSIGN, TOKEN_EOF
    }));

    EXPECT_EQ(types("==!=<=>=<>="), (std::vector<TokenType>{
        TOKEN_EQ, TOKEN_NEQ, TOKEN_LE, TOKEN_GE, TOKEN_LT, TOKEN_GE, TOKEN_EOF
    }));
}

TEST(Operators, CombinedWithBasicTokens) {
    EXPECT_EQ(types("=+-*/"), (std::vector<TokenType>{
        TOKEN_ASSIGN, TOKEN_PLUS, TOKEN_MINUS, TOKEN_MUL, TOKEN_DIV, TOKEN_EOF
    }));

    EXPECT_EQ(types("<+>-"), (std::vector<TokenType>{
        TOKEN_LT, TOKEN_PLUS, TOKEN_GT, TOKEN_MINUS, TOKEN_EOF
    }));
}

TEST(Operators, PushedBackNewlineKeepsLineNumbers) {
    auto tokens = lex("=\n=");
    ASSERT_EQ(tokens.size(), 3u);
    EXPECT_EQ(tokens[0].type, TOKEN_ASSIGN);
    EXPECT_EQ(tokens[0].line, 1);
    EXPECT_EQ(tokens[1].type, TOKEN_ASSIGN);
    EXPECT_EQ(tokens[1].line, 2);

    tokens = lex("<=\n>=");
    ASSERT_EQ(tokens.size(), 3u);
    EXPECT_EQ(tokens[0].type, TOKEN_LE);
    EXPECT_EQ(tokens[0].line, 1);
    EXPECT_EQ(tokens[1].type, TOKEN_GE);
    EXPECT_EQ(tokens[1].line, 2);
}

TEST(Operators, StandaloneExclamationIsNot) {
  EXPECT_EQ(types("!a"), (std::vector<TokenType>{TOKEN_NOT, TOKEN_IDENTIFIER, TOKEN_EOF}));
}
