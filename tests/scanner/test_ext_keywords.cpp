/**
 * IFJ26
 * @file test_ext_keywords.cpp
 * @brief Unit tests for Step 9: extended keywords (`Boolean`, `true`, `false`, `for`, `extension`) and complex syntax sequences.
 */

#include "test_helpers.h"

static void expect_keyword(const std::string& src, TokenType type) {
    SCOPED_TRACE(src);
    auto tokens = lex(src);
    ASSERT_EQ(tokens.size(), 2u);
    EXPECT_EQ(tokens[0].type, type);
    EXPECT_EQ(tokens[0].str, "");
    EXPECT_EQ(tokens[1].type, TOKEN_EOF);
}

static void expect_identifier(const std::string& src) {
    SCOPED_TRACE(src);
    auto tokens = lex(src);
    ASSERT_EQ(tokens.size(), 2u);
    EXPECT_EQ(tokens[0].type, TOKEN_IDENTIFIER);
    EXPECT_EQ(tokens[0].str, src);
    EXPECT_EQ(tokens[1].type, TOKEN_EOF);
}

TEST(ExtKeywords, KeywordsRecognition) {
    expect_keyword("Boolean",   TOKEN_KW_BOOLEAN);
    expect_keyword("true",      TOKEN_KW_TRUE);
    expect_keyword("false",     TOKEN_KW_FALSE);
    expect_keyword("for",       TOKEN_KW_FOR);
    expect_keyword("extension", TOKEN_KW_EXTENSION);
}

TEST(ExtKeywords, CaseSensitivityIdentifiers) {
    expect_identifier("boolean");
    expect_identifier("True");
    expect_identifier("FALSE");
    expect_identifier("For");
    expect_identifier("Extension");
}

TEST(ExtKeywords, PrefixSuffixIdentifiers) {
    expect_identifier("Boolean1");
    expect_identifier("trueish");
    expect_identifier("forx");
    expect_identifier("for_");
    expect_identifier("extensions");
}

TEST(ExtKeywords, UnrelatedWordsIdentifiers) {
    expect_identifier("to");
    expect_identifier("until");
    expect_identifier("by");
    expect_identifier("yield");
}

TEST(ExtKeywords, ContextExpressions) {
    EXPECT_EQ(types("val b: Boolean = true"), (std::vector<TokenType>{
        TOKEN_KW_VAL, TOKEN_IDENTIFIER, TOKEN_COLON, TOKEN_KW_BOOLEAN, TOKEN_ASSIGN, TOKEN_KW_TRUE, TOKEN_EOF
    }));
    EXPECT_EQ(types("x==true"), (std::vector<TokenType>{
        TOKEN_IDENTIFIER, TOKEN_EQ, TOKEN_KW_TRUE, TOKEN_EOF
    }));
    EXPECT_EQ(types("for(x)"), (std::vector<TokenType>{
        TOKEN_KW_FOR, TOKEN_LPAR, TOKEN_IDENTIFIER, TOKEN_RPAR, TOKEN_EOF
    }));
    EXPECT_EQ(types("for i <- 1 to 10 by 2 do"), (std::vector<TokenType>{
        TOKEN_KW_FOR, TOKEN_IDENTIFIER, TOKEN_LARROW, TOKEN_INT_LITERAL, TOKEN_IDENTIFIER,
        TOKEN_INT_LITERAL, TOKEN_IDENTIFIER, TOKEN_INT_LITERAL, TOKEN_KW_DO, TOKEN_EOF
    }));
}

TEST(ExtKeywords, ForRangeWordsKeepText) {
    auto to_by = lex("for i <- 1 to 10 by 2 do");
    ASSERT_EQ(to_by.size(), 10u);
    EXPECT_EQ(to_by[1].str, "i");
    EXPECT_EQ(to_by[4].str, "to");
    EXPECT_EQ(to_by[6].str, "by");

    auto until = lex("for i <- 0 until n do");
    ASSERT_EQ(until.size(), 8u);
    EXPECT_EQ(until[1].str, "i");
    EXPECT_EQ(until[4].str, "until");
    EXPECT_EQ(until[5].str, "n");
}

TEST(ExtKeywords, ForIndentationBlocks) {
    EXPECT_EQ(types("for\n  i <- 0 until n\ndo\n  x"), (std::vector<TokenType>{
        TOKEN_KW_FOR, TOKEN_INDENT, TOKEN_IDENTIFIER, TOKEN_LARROW, TOKEN_INT_LITERAL, TOKEN_IDENTIFIER,
        TOKEN_IDENTIFIER, TOKEN_DEDENT, TOKEN_KW_DO, TOKEN_INDENT, TOKEN_IDENTIFIER, TOKEN_DEDENT, TOKEN_EOF
    }));
    EXPECT_EQ(types("for\n  i <- 0 until n\n  if i > 2\ndo\n  x"), (std::vector<TokenType>{
        TOKEN_KW_FOR, TOKEN_INDENT, TOKEN_IDENTIFIER, TOKEN_LARROW, TOKEN_INT_LITERAL, TOKEN_IDENTIFIER,
        TOKEN_IDENTIFIER, TOKEN_KW_IF, TOKEN_IDENTIFIER, TOKEN_GT, TOKEN_INT_LITERAL, TOKEN_DEDENT,
        TOKEN_KW_DO, TOKEN_INDENT, TOKEN_IDENTIFIER, TOKEN_DEDENT, TOKEN_EOF
    }));
    EXPECT_EQ(types("for i <- 1 to 3 do\n  x"), (std::vector<TokenType>{
        TOKEN_KW_FOR, TOKEN_IDENTIFIER, TOKEN_LARROW, TOKEN_INT_LITERAL, TOKEN_IDENTIFIER,
        TOKEN_INT_LITERAL, TOKEN_KW_DO, TOKEN_INDENT, TOKEN_IDENTIFIER, TOKEN_DEDENT, TOKEN_EOF
    }));
}

TEST(ExtKeywords, IfElseAndTernary) {
    EXPECT_EQ(types("if a then 1 else if b then 2 else 3"), (std::vector<TokenType>{
        TOKEN_KW_IF, TOKEN_IDENTIFIER, TOKEN_KW_THEN, TOKEN_INT_LITERAL, TOKEN_KW_ELSE, TOKEN_KW_IF,
        TOKEN_IDENTIFIER, TOKEN_KW_THEN, TOKEN_INT_LITERAL, TOKEN_KW_ELSE, TOKEN_INT_LITERAL, TOKEN_EOF
    }));
    EXPECT_EQ(types("val abs = if x < 0 then 0 - x else x"), (std::vector<TokenType>{
        TOKEN_KW_VAL, TOKEN_IDENTIFIER, TOKEN_ASSIGN, TOKEN_KW_IF, TOKEN_IDENTIFIER, TOKEN_LT, TOKEN_INT_LITERAL,
        TOKEN_KW_THEN, TOKEN_INT_LITERAL, TOKEN_MINUS, TOKEN_IDENTIFIER, TOKEN_KW_ELSE, TOKEN_IDENTIFIER, TOKEN_EOF
    }));
}

TEST(ExtKeywords, ExtensionDefinition) {
    EXPECT_EQ(types("extension (value: Int)\n  def twice: Int = value * 2"), (std::vector<TokenType>{
        TOKEN_KW_EXTENSION, TOKEN_LPAR, TOKEN_IDENTIFIER, TOKEN_COLON, TOKEN_KW_INT, TOKEN_RPAR, TOKEN_INDENT,
        TOKEN_KW_DEF, TOKEN_IDENTIFIER, TOKEN_COLON, TOKEN_KW_INT, TOKEN_ASSIGN, TOKEN_IDENTIFIER, TOKEN_MUL,
        TOKEN_INT_LITERAL, TOKEN_DEDENT, TOKEN_EOF
    }));
}

TEST(ExtKeywords, ChainedCallsAndDots) {
    EXPECT_EQ(types("f(a)(b)"), (std::vector<TokenType>{
        TOKEN_IDENTIFIER, TOKEN_LPAR, TOKEN_IDENTIFIER, TOKEN_RPAR, TOKEN_LPAR, TOKEN_IDENTIFIER, TOKEN_RPAR, TOKEN_EOF
    }));
    EXPECT_EQ(types("f() ()"), (std::vector<TokenType>{
        TOKEN_IDENTIFIER, TOKEN_LPAR, TOKEN_RPAR, TOKEN_LPAR, TOKEN_RPAR, TOKEN_EOF
    }));
    EXPECT_EQ(types("x.floor.toInt"), (std::vector<TokenType>{
        TOKEN_IDENTIFIER, TOKEN_DOT, TOKEN_IDENTIFIER, TOKEN_DOT, TOKEN_IDENTIFIER, TOKEN_EOF
    }));
    EXPECT_EQ(types("(1.2345).toString"), (std::vector<TokenType>{
        TOKEN_LPAR, TOKEN_DOUBLE_LITERAL, TOKEN_RPAR, TOKEN_DOT, TOKEN_IDENTIFIER, TOKEN_EOF
    }));
    EXPECT_EQ(types("1.5.toInt"), (std::vector<TokenType>{
        TOKEN_DOUBLE_LITERAL, TOKEN_DOT, TOKEN_IDENTIFIER, TOKEN_EOF
    }));
}

TEST(ExtKeywords, LineNumbers) {
    auto tokens = lex("for\ntrue\nfalse\nBoolean extension");
    ASSERT_EQ(tokens.size(), 6u);
    EXPECT_EQ(tokens[0].type, TOKEN_KW_FOR);
    EXPECT_EQ(tokens[0].line, 1);
    EXPECT_EQ(tokens[1].type, TOKEN_KW_TRUE);
    EXPECT_EQ(tokens[1].line, 2);
    EXPECT_EQ(tokens[2].type, TOKEN_KW_FALSE);
    EXPECT_EQ(tokens[2].line, 3);
    EXPECT_EQ(tokens[3].type, TOKEN_KW_BOOLEAN);
    EXPECT_EQ(tokens[3].line, 4);
    EXPECT_EQ(tokens[4].type, TOKEN_KW_EXTENSION);
    EXPECT_EQ(tokens[4].line, 4);
}
