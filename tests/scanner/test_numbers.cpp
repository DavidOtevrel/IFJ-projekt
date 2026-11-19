/**
 * IFJ26
 * @file test_numbers.cpp
 * @brief Unit tests for Step 4: integer and double literals, exponents, underscores, and lexical errors.
 */
 
#include "test_helpers.h"
 
static void expect_int(const std::string& src, long long value) {
    SCOPED_TRACE(src);
    auto tokens = lex(src);
    ASSERT_EQ(tokens.size(), 2u);
    EXPECT_EQ(tokens[0].type, TOKEN_INT_LITERAL);
    EXPECT_EQ(tokens[0].i, value);
}
 
static void expect_double(const std::string& src, double value) {
    SCOPED_TRACE(src);
    auto tokens = lex(src);
    ASSERT_EQ(tokens.size(), 2u);
    EXPECT_EQ(tokens[0].type, TOKEN_DOUBLE_LITERAL);
    EXPECT_DOUBLE_EQ(tokens[0].d, value);
}
 
TEST(Numbers, IntLiterals) {
    expect_int("0", 0);
    expect_int("7", 7);
    expect_int("42", 42);
    expect_int("9223372036854775807", 9223372036854775807LL);
}
 
TEST(Numbers, IntUnderscores) {
    expect_int("1_000_000", 1000000);
    expect_int("1___2", 12);
}
 
TEST(Numbers, DoubleBasic) {
    expect_double("0.5", 0.5);
    expect_double("3.14", 3.14);
    expect_double(".5", 0.5);
    expect_double("0.0", 0.0);
}
 
TEST(Numbers, Exponents) {
    expect_double("1e3", 1000.0);
    expect_double("1E3", 1000.0);
    expect_double("1e+3", 1000.0);
    expect_double("1e-3", 0.001);
    expect_double("2.5e10", 2.5e10);
    expect_double(".5e2", 50.0);
}
 
TEST(Numbers, ExponentLeadingZeros) {
    expect_double("2e001", 20.0);
    expect_double("2e-001", 0.2);
}
 
TEST(Numbers, DoubleUnderscores) {
    expect_double("1.2__3", 1.23);
    expect_double("1e1__2", 1e12);
    expect_double("1_000.5_5", 1000.55);
}
 
TEST(Numbers, DoubleSuffix) {
    expect_double("1.5d", 1.5);
    expect_double("1e3d", 1000.0);
}
 
TEST(Numbers, DotAfterNumber) {
    EXPECT_EQ(types("5."), (std::vector<TokenType>{TOKEN_INT_LITERAL, TOKEN_DOT, TOKEN_EOF}));
    EXPECT_EQ(types("5.toString"), (std::vector<TokenType>{TOKEN_INT_LITERAL, TOKEN_DOT, TOKEN_IDENTIFIER, TOKEN_EOF}));
    EXPECT_EQ(types("3.14."), (std::vector<TokenType>{TOKEN_DOUBLE_LITERAL, TOKEN_DOT, TOKEN_EOF}));
}
 
TEST(Numbers, ConsecutiveNumericLiterals) {
    EXPECT_EQ(types("2e0.01"), (std::vector<TokenType>{TOKEN_DOUBLE_LITERAL, TOKEN_DOUBLE_LITERAL, TOKEN_EOF}));
}
 
TEST(Numbers, NoNegativeLiterals) {
    EXPECT_EQ(types("-5"), (std::vector<TokenType>{TOKEN_MINUS, TOKEN_INT_LITERAL, TOKEN_EOF}));
    EXPECT_EQ(types("1+2"), (std::vector<TokenType>{TOKEN_INT_LITERAL, TOKEN_PLUS, TOKEN_INT_LITERAL, TOKEN_EOF}));
    EXPECT_EQ(types("1.5+2.5"), (std::vector<TokenType>{TOKEN_DOUBLE_LITERAL, TOKEN_PLUS, TOKEN_DOUBLE_LITERAL, TOKEN_EOF}));
}
 
TEST(Numbers, NumberVsIdentifier) {
    EXPECT_EQ(types("_1"), (std::vector<TokenType>{TOKEN_IDENTIFIER, TOKEN_EOF}));
    EXPECT_EQ(types("a1"), (std::vector<TokenType>{TOKEN_IDENTIFIER, TOKEN_EOF}));
}
 
TEST(Numbers, LexicalErrors) {
    EXPECT_LEX_ERROR("00", ERR_LEXICAL);
    EXPECT_LEX_ERROR("007", ERR_LEXICAL);
    EXPECT_LEX_ERROR("01", ERR_LEXICAL);
    EXPECT_LEX_ERROR("0_1", ERR_LEXICAL);
 
    EXPECT_LEX_ERROR("1_", ERR_LEXICAL);
    EXPECT_LEX_ERROR("1_a", ERR_LEXICAL);
    EXPECT_LEX_ERROR("1.5_", ERR_LEXICAL);
    EXPECT_LEX_ERROR("1_e5", ERR_LEXICAL);
    EXPECT_LEX_ERROR("1_.5", ERR_LEXICAL);
 
    EXPECT_LEX_ERROR("1e", ERR_LEXICAL);
    EXPECT_LEX_ERROR("1e+", ERR_LEXICAL);
    EXPECT_LEX_ERROR("1e_1", ERR_LEXICAL);
 
    EXPECT_LEX_ERROR("1a", ERR_LEXICAL);
    EXPECT_LEX_ERROR("123abc", ERR_LEXICAL);
    EXPECT_LEX_ERROR("1.5dd", ERR_LEXICAL);
 
    EXPECT_LEX_ERROR("1L", ERR_LEXICAL);
    EXPECT_LEX_ERROR("1f", ERR_LEXICAL);
    EXPECT_LEX_ERROR("1.5f", ERR_LEXICAL);
    EXPECT_LEX_ERROR("0x10", ERR_LEXICAL);
}
 
TEST(Numbers, LineNumbers) {
    auto tokens = lex("12\n3.5");
    ASSERT_EQ(tokens.size(), 3u);
    EXPECT_EQ(tokens[0].type, TOKEN_INT_LITERAL);
    EXPECT_EQ(tokens[0].line, 1);
    EXPECT_EQ(tokens[1].type, TOKEN_DOUBLE_LITERAL);
    EXPECT_EQ(tokens[1].line, 2);
}

TEST(Numbers, DoubleSuffixAllForms) {
    expect_double("1.5D", 1.5);
    expect_double(".5d", 0.5);
    expect_double(".5D", 0.5);
    expect_double("1e3D", 1000.0);
    expect_double("1E3d", 1000.0);
    expect_double("2.5e-1D", 0.25);
    expect_double("1_0.5_0d", 10.5);
}

TEST(Numbers, MinusZero) {
    EXPECT_EQ(types("-0"), (std::vector<TokenType>{TOKEN_MINUS, TOKEN_INT_LITERAL, TOKEN_EOF}));
}

TEST(Numbers, DoubleLeadingZerosAllowed) {
    expect_double("01.5", 1.5);
    expect_double("00.5", 0.5);
    expect_double("00e5", 0.0);
    expect_double("0_1.5", 1.5);
    expect_double("007.5", 7.5);
}

TEST(Numbers, DoubleSuffixOnlyAfterFractionOrExponent) {
    EXPECT_EQ(types("1.d"), (std::vector<TokenType>{TOKEN_INT_LITERAL, TOKEN_DOT, TOKEN_IDENTIFIER, TOKEN_EOF}));
    EXPECT_LEX_ERROR("1d", ERR_LEXICAL);
    EXPECT_LEX_ERROR("1D", ERR_LEXICAL);
    EXPECT_LEX_ERROR("1_000d", ERR_LEXICAL);
    EXPECT_LEX_ERROR("1dd", ERR_LEXICAL);
    EXPECT_LEX_ERROR("1.5d1", ERR_LEXICAL);
}

TEST(Numbers, DoubleOverflowError)
{
    EXPECT_LEX_ERROR("1e309", ERR_LEXICAL);
    EXPECT_LEX_ERROR("1e999", ERR_LEXICAL);
}
