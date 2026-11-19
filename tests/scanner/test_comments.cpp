/**
 * IFJ26
 * @file test_comments.cpp
 * @brief Unit tests for Step 6: line and block comments.
 */

#include "test_helpers.h"

TEST(Comments, LineCommentsBasic) {
    EXPECT_EQ(types("// hello"), (std::vector<TokenType>{TOKEN_EOF}));
    EXPECT_EQ(types("a // c"), (std::vector<TokenType>{TOKEN_IDENTIFIER, TOKEN_EOF}));
    EXPECT_EQ(types("a // c\nb"), (std::vector<TokenType>{TOKEN_IDENTIFIER, TOKEN_IDENTIFIER, TOKEN_EOF}));
    EXPECT_EQ(types("//"), (std::vector<TokenType>{TOKEN_EOF}));
    EXPECT_EQ(types("// /*"), (std::vector<TokenType>{TOKEN_EOF}));
    EXPECT_EQ(types("a // c /* unterminated"), (std::vector<TokenType>{TOKEN_IDENTIFIER, TOKEN_EOF}));
    EXPECT_EQ(types("// x\n// y\n"), (std::vector<TokenType>{TOKEN_EOF}));
}

TEST(Comments, NotAComment) {
    EXPECT_EQ(types("/ /"), (std::vector<TokenType>{TOKEN_DIV, TOKEN_DIV, TOKEN_EOF}));
    EXPECT_EQ(types("/ b"), (std::vector<TokenType>{TOKEN_DIV, TOKEN_IDENTIFIER, TOKEN_EOF}));
    EXPECT_EQ(types("a/b"), (std::vector<TokenType>{TOKEN_IDENTIFIER, TOKEN_DIV, TOKEN_IDENTIFIER, TOKEN_EOF}));
    EXPECT_EQ(types("*/"), (std::vector<TokenType>{TOKEN_MUL, TOKEN_DIV, TOKEN_EOF}));
}

TEST(Comments, BlockCommentWhitespace) {
    EXPECT_EQ(types("/* x */"), (std::vector<TokenType>{TOKEN_EOF}));
    EXPECT_EQ(types("a/**/b"), (std::vector<TokenType>{TOKEN_IDENTIFIER, TOKEN_IDENTIFIER, TOKEN_EOF}));
    EXPECT_EQ(types("a/* c */b"), (std::vector<TokenType>{TOKEN_IDENTIFIER, TOKEN_IDENTIFIER, TOKEN_EOF}));
    EXPECT_EQ(types("a /* c */ b"), (std::vector<TokenType>{TOKEN_IDENTIFIER, TOKEN_IDENTIFIER, TOKEN_EOF}));
    EXPECT_EQ(types("/**/"), (std::vector<TokenType>{TOKEN_EOF}));
    EXPECT_EQ(types("/***/"), (std::vector<TokenType>{TOKEN_EOF}));
}

TEST(Comments, BlockCommentIgnoredContent) {
    EXPECT_EQ(types("/* * / */"), (std::vector<TokenType>{TOKEN_EOF}));
    EXPECT_EQ(types("/* // */"), (std::vector<TokenType>{TOKEN_EOF}));
    EXPECT_EQ(types("/* \" *\\ / */"), (std::vector<TokenType>{TOKEN_EOF}));
}

TEST(Comments, NestedBlockComments) {
    EXPECT_EQ(types("/* a /* b */ c */ d"), (std::vector<TokenType>{TOKEN_IDENTIFIER, TOKEN_EOF}));
    EXPECT_EQ(types("/*/*/**/*/*/"), (std::vector<TokenType>{TOKEN_EOF}));
    EXPECT_EQ(types("/*/ x */"), (std::vector<TokenType>{TOKEN_EOF}));
    EXPECT_EQ(types("/* a */*/"), (std::vector<TokenType>{TOKEN_MUL, TOKEN_DIV, TOKEN_EOF}));
}

TEST(Comments, UnterminatedBlockCommentError) {
    EXPECT_LEX_ERROR("/*", ERR_LEXICAL);
    EXPECT_LEX_ERROR("/* /* */", ERR_LEXICAL);
    EXPECT_LEX_ERROR("/* a *", ERR_LEXICAL);
    EXPECT_LEX_ERROR("/*/", ERR_LEXICAL);
    EXPECT_LEX_ERROR("/**", ERR_LEXICAL);
}

TEST(Comments, BlockCommentWithNewlines) {
    EXPECT_EQ(types("a /* \n */\nb"), (std::vector<TokenType>{TOKEN_IDENTIFIER, TOKEN_IDENTIFIER, TOKEN_EOF}));
    EXPECT_EQ(types("/* \n */\na"), (std::vector<TokenType>{TOKEN_IDENTIFIER, TOKEN_EOF}));
    EXPECT_EQ(types("a /* \n */   \nb"), (std::vector<TokenType>{TOKEN_IDENTIFIER, TOKEN_IDENTIFIER, TOKEN_EOF}));
    EXPECT_EQ(types("/* /* \n */ */\nb"), (std::vector<TokenType>{TOKEN_IDENTIFIER, TOKEN_EOF}));
    EXPECT_EQ(types("a /* \n */\n/* \n */\nb"), (std::vector<TokenType>{TOKEN_IDENTIFIER, TOKEN_IDENTIFIER, TOKEN_EOF}));
    EXPECT_EQ(types("a /* \n */"), (std::vector<TokenType>{TOKEN_IDENTIFIER, TOKEN_EOF}));
}

TEST(Comments, NewlinesInCommentsInsideBrackets) {
    auto expected = std::vector<TokenType>{
        TOKEN_IDENTIFIER, TOKEN_LPAR, TOKEN_IDENTIFIER, TOKEN_IDENTIFIER, TOKEN_RPAR, TOKEN_EOF
    };
    EXPECT_EQ(types("f(a /* \n */\n b)"), expected);
    EXPECT_EQ(types("f(a // c\n b)"), expected);
    EXPECT_EQ(types("f(a /* x */ b)"), expected);
}

TEST(Comments, CommentsDoNotChangeIndentation) {
    auto expected = std::vector<TokenType>{TOKEN_IDENTIFIER, TOKEN_IDENTIFIER, TOKEN_EOF};
    EXPECT_EQ(types("a\n    // c\nb"), expected);
    EXPECT_EQ(types("a\n  /* c */\nb"), expected);
}

TEST(Comments, LineNumbersWithComments) {
    auto tokens1 = lex("a /* x\ny */\nb");
    ASSERT_EQ(tokens1.size(), 3u);
    EXPECT_EQ(tokens1[0].line, 1);
    EXPECT_EQ(tokens1[1].line, 3);

    auto tokens2 = lex("a\n/* x\ny */\nb");
    ASSERT_EQ(tokens2.size(), 3u);
    EXPECT_EQ(tokens2[0].line, 1);
    EXPECT_EQ(tokens2[1].line, 4);

    auto tokens3 = lex("/* x\ny */\na");
    ASSERT_EQ(tokens3.size(), 2u);
    EXPECT_EQ(tokens3[0].line, 3);

    auto tokens4 = lex("a /* x */ b\nc");
    ASSERT_EQ(tokens4.size(), 4u);
    EXPECT_EQ(tokens4[0].line, 1);
    EXPECT_EQ(tokens4[1].line, 1);
    EXPECT_EQ(tokens4[2].line, 2);

    auto tokens5 = lex("a // c\n/* d */ b");
    ASSERT_EQ(tokens5.size(), 3u);
    EXPECT_EQ(tokens5[0].line, 1);
    EXPECT_EQ(tokens5[1].line, 2);
}

TEST(Comments, TokenAfterNewlineBlockCommentError) {
    EXPECT_LEX_ERROR("a /* \n */ b", ERR_LEXICAL);
    EXPECT_LEX_ERROR("/* \n */ b", ERR_LEXICAL);
    EXPECT_LEX_ERROR("a\n  /* \n */ b", ERR_LEXICAL);
    EXPECT_LEX_ERROR("f(a /* \n */ b)", ERR_LEXICAL);
    EXPECT_LEX_ERROR("f(a, /*\n*/ b)", ERR_LEXICAL);
    EXPECT_LEX_ERROR("f(a,\n  /*\n*/ b)", ERR_LEXICAL);
}

TEST(Comments, NewlineBlockCommentInsideBracketsChecksNextLine) {
    EXPECT_LEX_ERROR("f(a /* \n */\nb)", ERR_LEXICAL);
    EXPECT_LEX_ERROR("f(a /* \n */\n\tb)", ERR_LEXICAL);
}

TEST(Comments, OnlyWhitespaceAfterNewlineBlockComment) {
    EXPECT_EQ(types("a /* \n */   "), (std::vector<TokenType>{TOKEN_IDENTIFIER, TOKEN_EOF}));
    EXPECT_EQ(types("a /* \n */ \t \nb"), (std::vector<TokenType>{TOKEN_IDENTIFIER, TOKEN_IDENTIFIER, TOKEN_EOF}));
}

TEST(Comments, SeveralBlockCommentsAfterNewlineComment) {
    using V = std::vector<TokenType>;
    EXPECT_EQ(types("a /* abc\n def */ /* something\n here */\nb"), (V{TOKEN_IDENTIFIER, TOKEN_IDENTIFIER, TOKEN_EOF}));
    EXPECT_EQ(types("a /* abc\n def */ /* x */\nb"), (V{TOKEN_IDENTIFIER, TOKEN_IDENTIFIER, TOKEN_EOF}));
    EXPECT_EQ(types("a /* \n */ /* x */ // c\nb"), (V{TOKEN_IDENTIFIER, TOKEN_IDENTIFIER, TOKEN_EOF}));
    EXPECT_EQ(types("a /* \n */ /* x */"), (V{TOKEN_IDENTIFIER, TOKEN_EOF}));
    EXPECT_LEX_ERROR("a /* \n */ /* x */ b", ERR_LEXICAL);
    EXPECT_LEX_ERROR("a /* \n */ /* x", ERR_LEXICAL);
}

TEST(Comments, CommentSeparatesTokensInImport) {
    using V = std::vector<TokenType>;
    EXPECT_EQ(types("import/* c */ifj26.*"), (V{TOKEN_KW_IMPORT, TOKEN_IDENTIFIER, TOKEN_DOT, TOKEN_MUL, TOKEN_EOF}));
    EXPECT_EQ(types("import ifj26.*"), (V{TOKEN_KW_IMPORT, TOKEN_IDENTIFIER, TOKEN_DOT, TOKEN_MUL, TOKEN_EOF}));
}

TEST(Comments, IndentationCountsOnlyLeadingSpaces) {
    using V = std::vector<TokenType>;
    EXPECT_EQ(types("a\n    /* c */ b"), (V{TOKEN_IDENTIFIER, TOKEN_INDENT, TOKEN_IDENTIFIER, TOKEN_DEDENT, TOKEN_EOF}));
    EXPECT_EQ(types("a\n/* c */    b"), (V{TOKEN_IDENTIFIER, TOKEN_IDENTIFIER, TOKEN_EOF}));
    EXPECT_EQ(types("a\n  b\n/* c */    c"), (V{TOKEN_IDENTIFIER, TOKEN_INDENT, TOKEN_IDENTIFIER, TOKEN_DEDENT, TOKEN_IDENTIFIER, TOKEN_EOF}));
}

TEST(Comments, TrailingSlashBeforeNewlineReportsCorrectLine)
{
    EXPECT_EXIT(lex("a /* \n */ /\n"), ::testing::ExitedWithCode(ERR_LEXICAL), "line 2");
}
