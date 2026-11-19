/**
 * IFJ26
 * @file test_strings.cpp
 * @brief Unit tests for Step 5: string literals (single-line and multi-line), escape sequences, and errors.
 */

#include "test_helpers.h"

static void expect_string(const std::string& src, const std::string& expected) {
    SCOPED_TRACE(src);
    auto tokens = lex(src);
    ASSERT_EQ(tokens.size(), 2u);
    EXPECT_EQ(tokens[0].type, TOKEN_STRING_LITERAL);
    EXPECT_EQ(tokens[0].str, expected);
}

TEST(Strings, SimpleAndEmpty) {
    expect_string(R"("")", "");
    expect_string(R"("abc")", "abc");
    expect_string(R"("a b")", "a b");
}

TEST(Strings, EscapeSequences) {
    expect_string(R"("\n\t\r\\\"")", "\n\t\r\\\"");
    expect_string(R"("\n\n")", "\n\n");
}

TEST(Strings, InvalidEscapesError) {
    EXPECT_LEX_ERROR(R"("a\xb")", ERR_LEXICAL);
    EXPECT_LEX_ERROR(R"("a\0b")", ERR_LEXICAL);
    EXPECT_LEX_ERROR(R"("a\$b")", ERR_LEXICAL);
    EXPECT_LEX_ERROR(R"("a\'b")", ERR_LEXICAL);
}

TEST(Strings, UnterminatedAndNewlinesError) {
    EXPECT_LEX_ERROR(R"("abc)", ERR_LEXICAL);
    EXPECT_LEX_ERROR(R"("abc\)", ERR_LEXICAL);
    EXPECT_LEX_ERROR("\"abc\ndef\"", ERR_LEXICAL);
    EXPECT_LEX_ERROR(" \"abc\\\ndef\" ", ERR_LEXICAL);
}

TEST(Strings, ContentLikeOtherTokens) {
    expect_string(R"("a // b")", "a // b");
    expect_string(R"("/* x */")", "/* x */");
    expect_string(R"("$x ${y}")", "$x ${y}");
}

TEST(Strings, StringsInContext) {
    EXPECT_EQ(types(R"("a" "b")"), (std::vector<TokenType>{
        TOKEN_STRING_LITERAL, TOKEN_STRING_LITERAL, TOKEN_EOF
    }));

    EXPECT_EQ(types(R"("a"+"b")"), (std::vector<TokenType>{
        TOKEN_STRING_LITERAL, TOKEN_PLUS, TOKEN_STRING_LITERAL, TOKEN_EOF
    }));

    EXPECT_EQ(types(R"(print("hi"))"), (std::vector<TokenType>{
        TOKEN_IDENTIFIER, TOKEN_LPAR, TOKEN_STRING_LITERAL, TOKEN_RPAR, TOKEN_EOF
    }));
}

TEST(Strings, MultiLineStrings) {
    expect_string(R"("""abc""")", "abc");
    expect_string(R"("""""")", "");
    expect_string(R"("""line1)" "\n" R"(line2""")", "line1\nline2");
    expect_string(R"("""a"b""")", "a\"b");
    expect_string(R"("""a""b""")", "a\"\"b");
    expect_string(R"("""a\tb""")", "a\\tb");
}

TEST(Strings, MultiLineExtraQuotes) {
    expect_string(R"STR("""a"""")STR", "a\"");
    expect_string(R"STR("""a""""")STR", "a\"\"");
    expect_string(R"STR(""""a""")STR", "\"a");
    expect_string(R"STR("""""""")STR", "\"\"");
    expect_string(R"STR("""abc\""")STR", "abc\\");
}

TEST(Strings, SingleLineEscapedBackslashBeforeQuote) {
    expect_string(R"("abc\\")", "abc\\");
}

TEST(Strings, MultiLineUnterminatedError) {
    EXPECT_LEX_ERROR(R"("""abc)", ERR_LEXICAL);
    EXPECT_LEX_ERROR(R"("""abc"")", ERR_LEXICAL);
}

TEST(Strings, LineNumbers) {
    auto tokens1 = lex("\"a\"\n\"b\"");
    ASSERT_EQ(tokens1.size(), 3u);
    EXPECT_EQ(tokens1[0].type, TOKEN_STRING_LITERAL);
    EXPECT_EQ(tokens1[0].line, 1);
    EXPECT_EQ(tokens1[1].type, TOKEN_STRING_LITERAL);
    EXPECT_EQ(tokens1[1].line, 2);

    auto tokens2 = lex("\"\"\"a\nb\"\"\"\n+");
    ASSERT_EQ(tokens2.size(), 3u);
    EXPECT_EQ(tokens2[0].type, TOKEN_STRING_LITERAL);
    EXPECT_EQ(tokens2[0].line, 1);
    EXPECT_EQ(tokens2[1].type, TOKEN_PLUS);
    EXPECT_EQ(tokens2[1].line, 3);
}
TEST(Strings, TabInsideStringIsKept) {
    expect_string("\"a\tb\"", "a\tb");
}

TEST(Strings, MultiLineContentLikeOtherTokens) {
    expect_string(R"STR("""a // b /* c""")STR", "a // b /* c");
    expect_string(R"STR("""$x ${y}""")STR", "$x ${y}");
    expect_string("\"\"\"a\n\t  b\n\"\"\"", "a\n\t  b\n");
}

TEST(Strings, MultiLineCrLfIsLf) {
    expect_string("\"\"\"a\r\nb\"\"\"", "a\nb");
}

TEST(Strings, MultiLineSevenQuotes) {
    expect_string(R"STR(""""""")STR", "\"");
    expect_string(R"STR("""""" )STR", "");
}
