/**
 * IFJ26
 * @file test_eol_indent.cpp
 * @brief Unit tests for Step 7: line ends, INDENT / DEDENT, brackets and EOL rules.
 */

#include "test_helpers.h"

using V = std::vector<TokenType>;

constexpr TokenType ID = TOKEN_IDENTIFIER;
constexpr TokenType IND = TOKEN_INDENT;
constexpr TokenType DED = TOKEN_DEDENT;
constexpr TokenType EOL = TOKEN_EOL;
constexpr TokenType END = TOKEN_EOF;
constexpr TokenType LP = TOKEN_LPAR;
constexpr TokenType RP = TOKEN_RPAR;
constexpr TokenType CM = TOKEN_COMMA;
constexpr TokenType SC = TOKEN_SEMICOLON;

TEST(Indent, SimpleBlock) {
    EXPECT_EQ(types("a\n  b"), (V{ID, IND, ID, DED, END}));
    EXPECT_EQ(types("a\n  b\n"), (V{ID, IND, ID, DED, END}));
}

TEST(Indent, BlockThenBack) {
    EXPECT_EQ(types("a\n  b\nc"), (V{ID, IND, ID, DED, ID, END}));
}

TEST(Indent, SameIndentNoToken) {
    EXPECT_EQ(types("a\nb"), (V{ID, ID, END}));
    EXPECT_EQ(types("a\n  b\n  c"), (V{ID, IND, ID, ID, DED, END}));
}

TEST(Indent, NestedBlocksClosedAtOnce) {
    EXPECT_EQ(types("a\n  b\n    c\nd"), (V{ID, IND, ID, IND, ID, DED, DED, ID, END}));
}

TEST(Indent, PartialDedent) {
    EXPECT_EQ(types("a\n  b\n    c\n  d"), (V{ID, IND, ID, IND, ID, DED, ID, DED, END}));
    EXPECT_EQ(types("a\n  b\n    c\n  d\n    e"),
              (V{ID, IND, ID, IND, ID, DED, ID, IND, ID, DED, DED, END}));
}

TEST(Indent, OpenBlocksClosedAtEof) {
    EXPECT_EQ(types("a\n  b\n    c"), (V{ID, IND, ID, IND, ID, DED, DED, END}));
}

TEST(Indent, OneSpaceIsEnough) {
    EXPECT_EQ(types("a\n b\nc"), (V{ID, IND, ID, DED, ID, END}));
}

TEST(Indent, EmptyAndCommentLinesIgnored) {
    EXPECT_EQ(types("a\n  b\n\n  // c\n    /* d */\n  e"), (V{ID, IND, ID, ID, DED, END}));
    EXPECT_EQ(types("a\n  b\n    \n  c"), (V{ID, IND, ID, ID, DED, END}));
}

TEST(Indent, SemicolonStaysOnOneLine) {
    EXPECT_EQ(types("a; b"), (V{ID, SC, ID, END}));
    EXPECT_EQ(types("a\n  b; c\nd"), (V{ID, IND, ID, SC, ID, DED, ID, END}));
}

TEST(Indent, InconsistentDedentError) {
    EXPECT_LEX_ERROR("a\n    b\n  c", ERR_LEXICAL);
}

TEST(Indent, TabInIndentationError) {
    EXPECT_LEX_ERROR("a\n\tb", ERR_LEXICAL);
    EXPECT_LEX_ERROR("a\n  \tb", ERR_LEXICAL);
}

TEST(Indent, LineNumbers) {
    auto tokens = lex("a\n  b\nc");
    ASSERT_EQ(tokens.size(), 6u);
    EXPECT_EQ(tokens[0].line, 1);
    EXPECT_EQ(tokens[1].type, IND);
    EXPECT_EQ(tokens[1].line, 2);
    EXPECT_EQ(tokens[2].line, 2);
    EXPECT_EQ(tokens[3].type, DED);
    EXPECT_EQ(tokens[3].line, 3);
    EXPECT_EQ(tokens[4].line, 3);
}

TEST(Brackets, ContinuationLine) {
    EXPECT_EQ(types("f(a,\n  b)"), (V{ID, LP, ID, CM, ID, RP, END}));
}

TEST(Brackets, ContinuationNotIndentedError) {
    EXPECT_LEX_ERROR("f(a,\nb)", ERR_LEXICAL);
}

TEST(Brackets, ContinuationInsideBlock) {
    EXPECT_EQ(types("a\n  f(x,\n    y)"), (V{ID, IND, ID, LP, ID, CM, ID, RP, DED, END}));
    EXPECT_LEX_ERROR("  f(a,\n  b)", ERR_LEXICAL);
}

TEST(Brackets, ClosingBracketOnSameLevelError) {
    // a line with only ')' must be indented more than the logical line (IFJ26 is stricter than Scala)
    EXPECT_LEX_ERROR("f(a,\n)", ERR_LEXICAL);
    EXPECT_LEX_ERROR("f(a\n)", ERR_LEXICAL);
    EXPECT_LEX_ERROR("  f(a,\n  )", ERR_LEXICAL);
}

TEST(Brackets, ClosingBracketIndentedMore) {
    EXPECT_EQ(types("f(a,\n  )"), (V{ID, LP, ID, CM, RP, END}));
    EXPECT_EQ(types("f(a\n  )"), (V{ID, LP, ID, RP, END}));
    EXPECT_EQ(types("a\n  f(x,\n    )"), (V{ID, IND, ID, LP, ID, CM, RP, DED, END}));
}

TEST(Brackets, EmptyAndCommentLinesInside) {
    EXPECT_EQ(types("f(a,\n\n  // c\n  b)"), (V{ID, LP, ID, CM, ID, RP, END}));
}

TEST(Brackets, NestedBrackets) {
    EXPECT_EQ(types("f(g(a,\n  b),\n  c)"),
              (V{ID, LP, ID, LP, ID, CM, ID, RP, CM, ID, RP, END}));
}

TEST(Brackets, TabInContinuationError) {
    EXPECT_LEX_ERROR("f(a,\n\tb)", ERR_LEXICAL);
}

TEST(Brackets, TrailingComma) {
    EXPECT_EQ(types("f(a, // c\n  )"), (V{ID, LP, ID, CM, RP, END}));
    EXPECT_LEX_ERROR("f(a,)", ERR_SYNTAX);
    EXPECT_LEX_ERROR("f(a, )", ERR_SYNTAX);
}

TEST(Brackets, LineNumbers) {
    auto tokens = lex("f(a,\n  b)");
    ASSERT_EQ(tokens.size(), 7u);
    EXPECT_EQ(tokens[3].line, 1);
    EXPECT_EQ(tokens[4].line, 2);
    EXPECT_EQ(tokens[5].line, 2);
}

TEST(EolRules, RequiredReturnsEol) {
    auto tokens = lex_rules("a\nb", "ORO");
    ASSERT_EQ(tokens.size(), 3u);
    EXPECT_EQ(tokens[0].type, ID);
    EXPECT_EQ(tokens[1].type, EOL);
    EXPECT_EQ(tokens[1].line, 1);
    EXPECT_EQ(tokens[2].type, ID);
    EXPECT_EQ(tokens[2].line, 2);
}

TEST(EolRules, RequiredAtEofWithoutNewline) {
    EXPECT_EQ(types_rules("a", "OR"), (V{ID, EOL}));
    EXPECT_EQ(types_rules("a\n", "ORO"), (V{ID, EOL, END}));
}

TEST(EolRules, RequiredButTokenError) {
    EXPECT_LEX_ERROR_RULES("a b", "OR", ERR_SYNTAX);
    EXPECT_LEX_ERROR_RULES("", "R", ERR_SYNTAX);
}

TEST(EolRules, EmptyLinesAreNotLineEnd) {
    auto tokens = lex_rules("a\n\n\nb", "ORO");
    ASSERT_EQ(tokens.size(), 3u);
    EXPECT_EQ(tokens[1].type, EOL);
    EXPECT_EQ(tokens[2].type, ID);
    EXPECT_EQ(tokens[2].line, 4);
}

TEST(EolRules, ForbiddenWithoutLineEnd) {
    EXPECT_EQ(types_rules("a b", "OF"), (V{ID, ID}));
    EXPECT_EQ(types_rules("// c\n\n", "F"), (V{END}));
}

TEST(EolRules, ForbiddenLineEndError) {
    EXPECT_LEX_ERROR_RULES("a\nb", "OF", ERR_SYNTAX);
    EXPECT_LEX_ERROR_RULES("a", "OF", ERR_SYNTAX);
}

TEST(EolRules, ForbiddenIgnoresNewlineInBrackets) {
    EXPECT_EQ(types_rules("f(a,\n  b)", "OOOOF"), (V{ID, LP, ID, CM, ID}));
}

TEST(EolRules, RequiredWithBlocks) {
    EXPECT_EQ(types_rules("a\n  b\nc", "OROOROOO"),
              (V{ID, EOL, IND, ID, EOL, DED, ID, END}));
}

TEST(EolRules, RequiredWithBlocksAtEof) {
    EXPECT_EQ(types_rules("a\n  b\n    c", "OROOROOROOO"),
              (V{ID, EOL, IND, ID, EOL, IND, ID, EOL, DED, DED, END}));
}

TEST(EolRules, BlockCommentWithNewlineIsLineEnd) {
    EXPECT_EQ(types_rules("a /* \n */\nb", "ORO"), (V{ID, EOL, ID}));
}
TEST(Indent, FirstLineIndented) {
    EXPECT_EQ(types("  a\nb"), (V{IND, ID, DED, ID, END}));
}

TEST(Indent, TabOnEmptyOrCommentLineIsFine) {
    EXPECT_EQ(types("a\n  b\n\t\n\t// c\n\t/* d */\n  c"), (V{ID, IND, ID, ID, DED, END}));
}

TEST(EolRules, CrLfLineEnd) {
    EXPECT_EQ(types_rules("a\r\nb", "ORO"), (V{ID, EOL, ID}));
    EXPECT_EQ(types_rules("a\r\n  b\r\n", "OROOROO"), (V{ID, EOL, IND, ID, EOL, DED, END}));
}

TEST(Brackets, ClosingBracketLineNumberWithMultiLineBlockComment)
{
    auto tokens = lex("f(a,\n  ) /*\nline3\n*/\n");
    ASSERT_GE(tokens.size(), 5u);
    EXPECT_EQ(tokens[4].type, TOKEN_RPAR);
    EXPECT_EQ(tokens[4].line, 2);

    auto indented = lex("a\n  f(x,\n    ) /*\n  line4\n  */\n  b");
    ASSERT_GE(indented.size(), 8u);
    EXPECT_EQ(indented[6].type, TOKEN_RPAR);
    EXPECT_EQ(indented[6].line, 3);
}