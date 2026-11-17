/**
 * IFJ26
 * @file test_ext_operators.cpp
 * @brief Unit tests for Step 8: '!', '&&', '||', '<-' and their interaction with basic operators.
 */

#include "test_helpers.h"

TEST(ExtOperators, Negation) {
    EXPECT_EQ(types("!"),     (std::vector<TokenType>{TOKEN_NOT, TOKEN_EOF}));
    EXPECT_EQ(types("!!"),    (std::vector<TokenType>{TOKEN_NOT, TOKEN_NOT, TOKEN_EOF}));
    EXPECT_EQ(types("!a"),    (std::vector<TokenType>{TOKEN_NOT, TOKEN_IDENTIFIER, TOKEN_EOF}));
    EXPECT_EQ(types("!true"), (std::vector<TokenType>{TOKEN_NOT, TOKEN_KW_TRUE, TOKEN_EOF}));
    EXPECT_EQ(types("!(a)"),  (std::vector<TokenType>{TOKEN_NOT, TOKEN_LPAR, TOKEN_IDENTIFIER, TOKEN_RPAR, TOKEN_EOF}));
}

TEST(ExtOperators, NotEqualRegression) {
    EXPECT_EQ(types("!="),  (std::vector<TokenType>{TOKEN_NEQ, TOKEN_EOF}));
    EXPECT_EQ(types("!=="), (std::vector<TokenType>{TOKEN_NEQ, TOKEN_ASSIGN, TOKEN_EOF}));
    EXPECT_EQ(types("!!="), (std::vector<TokenType>{TOKEN_NOT, TOKEN_NEQ, TOKEN_EOF}));
    EXPECT_EQ(types("! ="), (std::vector<TokenType>{TOKEN_NOT, TOKEN_ASSIGN, TOKEN_EOF}));
}

TEST(ExtOperators, AndOr) {
    EXPECT_EQ(types("&&"),          (std::vector<TokenType>{TOKEN_AND, TOKEN_EOF}));
    EXPECT_EQ(types("||"),          (std::vector<TokenType>{TOKEN_OR, TOKEN_EOF}));
    EXPECT_EQ(types("a&&b"),        (std::vector<TokenType>{TOKEN_IDENTIFIER, TOKEN_AND, TOKEN_IDENTIFIER, TOKEN_EOF}));
    EXPECT_EQ(types("a||b"),        (std::vector<TokenType>{TOKEN_IDENTIFIER, TOKEN_OR, TOKEN_IDENTIFIER, TOKEN_EOF}));
    EXPECT_EQ(types("true&&false"), (std::vector<TokenType>{TOKEN_KW_TRUE, TOKEN_AND, TOKEN_KW_FALSE, TOKEN_EOF}));
    EXPECT_EQ(types("!a&&!b||c"),   (std::vector<TokenType>{TOKEN_NOT, TOKEN_IDENTIFIER, TOKEN_AND, TOKEN_NOT, TOKEN_IDENTIFIER, TOKEN_OR, TOKEN_IDENTIFIER, TOKEN_EOF}));
}

TEST(ExtOperators, LoneAmpersandOrPipeError) {
    EXPECT_LEX_ERROR("&",   ERR_LEXICAL);
    EXPECT_LEX_ERROR("|",   ERR_LEXICAL);
    EXPECT_LEX_ERROR("& &", ERR_LEXICAL);
    EXPECT_LEX_ERROR("| |", ERR_LEXICAL);
    EXPECT_LEX_ERROR("&&&", ERR_LEXICAL);
    EXPECT_LEX_ERROR("|||", ERR_LEXICAL);
    EXPECT_LEX_ERROR("a&b", ERR_LEXICAL);
}

TEST(ExtOperators, LeftArrow) {
    EXPECT_EQ(types("<-"),     (std::vector<TokenType>{TOKEN_LARROW, TOKEN_EOF}));
    EXPECT_EQ(types("x<-1"),   (std::vector<TokenType>{TOKEN_IDENTIFIER, TOKEN_LARROW, TOKEN_INT_LITERAL, TOKEN_EOF}));
    EXPECT_EQ(types("x <- 1"), (std::vector<TokenType>{TOKEN_IDENTIFIER, TOKEN_LARROW, TOKEN_INT_LITERAL, TOKEN_EOF}));
    EXPECT_EQ(types("<--"),    (std::vector<TokenType>{TOKEN_LARROW, TOKEN_MINUS, TOKEN_EOF}));
    EXPECT_EQ(types("<-="),    (std::vector<TokenType>{TOKEN_LARROW, TOKEN_ASSIGN, TOKEN_EOF}));
    EXPECT_EQ(types("<<-"),    (std::vector<TokenType>{TOKEN_LT, TOKEN_LARROW, TOKEN_EOF}));
    EXPECT_EQ(types("=<-"),    (std::vector<TokenType>{TOKEN_ASSIGN, TOKEN_LARROW, TOKEN_EOF}));
    EXPECT_EQ(types("i <- 1 to 10"), (std::vector<TokenType>{
        TOKEN_IDENTIFIER, TOKEN_LARROW, TOKEN_INT_LITERAL, TOKEN_IDENTIFIER, TOKEN_INT_LITERAL, TOKEN_EOF
    }));
}

TEST(ExtOperators, LeftArrowVsLessThanMinus) {
    EXPECT_EQ(types("< -"),    (std::vector<TokenType>{TOKEN_LT, TOKEN_MINUS, TOKEN_EOF}));
    EXPECT_EQ(types("a < -1"), (std::vector<TokenType>{TOKEN_IDENTIFIER, TOKEN_LT, TOKEN_MINUS, TOKEN_INT_LITERAL, TOKEN_EOF}));
    EXPECT_EQ(types("x<-y"),   (std::vector<TokenType>{TOKEN_IDENTIFIER, TOKEN_LARROW, TOKEN_IDENTIFIER, TOKEN_EOF}));
    EXPECT_EQ(types("<=-"),    (std::vector<TokenType>{TOKEN_LE, TOKEN_MINUS, TOKEN_EOF}));
}

TEST(ExtOperators, LineNumbers) {
    {
        auto tokens = lex("<\n-");
        ASSERT_EQ(tokens.size(), 3u);
        EXPECT_EQ(tokens[0].type, TOKEN_LT);
        EXPECT_EQ(tokens[0].line, 1);
        EXPECT_EQ(tokens[1].type, TOKEN_MINUS);
        EXPECT_EQ(tokens[1].line, 2);
    }
    {
        auto tokens = lex("!\n=");
        ASSERT_EQ(tokens.size(), 3u);
        EXPECT_EQ(tokens[0].type, TOKEN_NOT);
        EXPECT_EQ(tokens[0].line, 1);
        EXPECT_EQ(tokens[1].type, TOKEN_ASSIGN);
        EXPECT_EQ(tokens[1].line, 2);
    }
    {
        auto tokens = lex("&&\n||");
        ASSERT_EQ(tokens.size(), 3u);
        EXPECT_EQ(tokens[0].type, TOKEN_AND);
        EXPECT_EQ(tokens[0].line, 1);
        EXPECT_EQ(tokens[1].type, TOKEN_OR);
        EXPECT_EQ(tokens[1].line, 2);
    }
}
