/**
 * IFJ26
 * @file test_peek.cpp
 * @brief Unit tests for peek_token(): peeking without consuming, ownership of the copy,
 *        EOL rules, errors reported at the peek, and scanner_reset().
 */
 
#include "test_helpers.h"
 
struct Src {
    std::string buf;
    FILE* f;
 
    explicit Src(const std::string& s) : buf(s) {
        scanner_reset();
        f = fmemopen(&buf[0], buf.size(), "r");
    }
 
    ~Src() {
        fclose(f);
    }
 
    Src(const Src&) = delete;
    Src& operator=(const Src&) = delete;
};
 
TEST(Peek, Abc) {
    Src src("abc");
    Token p = peek_token(src.f, EOL_OPTIONAL);
    EXPECT_EQ(p.type, TOKEN_IDENTIFIER);
    EXPECT_STREQ(p.str, "abc");
    EXPECT_EQ(p.line, 1);
 
    Token g1 = get_token(src.f, EOL_OPTIONAL);
    EXPECT_EQ(g1.type, TOKEN_IDENTIFIER);
    EXPECT_STREQ(g1.str, "abc");
 
    Token g2 = get_token(src.f, EOL_OPTIONAL);
    EXPECT_EQ(g2.type, TOKEN_EOF);
 
    free_token(&p);
    free_token(&g1);
    free_token(&g2);
}
 
TEST(Peek, Abc1MultiplePeek) {
    Src src("abc 1");
    Token p1 = peek_token(src.f, EOL_OPTIONAL);
    Token p2 = peek_token(src.f, EOL_OPTIONAL);
    EXPECT_EQ(p1.type, TOKEN_IDENTIFIER);
    EXPECT_STREQ(p1.str, "abc");
    EXPECT_EQ(p2.type, TOKEN_IDENTIFIER);
    EXPECT_STREQ(p2.str, "abc");
 
    Token g1 = get_token(src.f, EOL_OPTIONAL);
    EXPECT_EQ(g1.type, TOKEN_IDENTIFIER);
    EXPECT_STREQ(g1.str, "abc");
 
    Token g2 = get_token(src.f, EOL_OPTIONAL);
    EXPECT_EQ(g2.type, TOKEN_INT_LITERAL);
    EXPECT_EQ(g2.value.i, 1);
 
    free_token(&p1);
    free_token(&p2);
    free_token(&g1);
    free_token(&g2);
}
 
TEST(Peek, StringCopiesAndFree) {
    Src src("abc");
    Token p = peek_token(src.f, EOL_OPTIONAL);
    Token g = get_token(src.f, EOL_OPTIONAL);
 
    ASSERT_NE(p.str, nullptr);
    ASSERT_NE(g.str, nullptr);
    EXPECT_NE(p.str, g.str);
 
    free_token(&p);
    EXPECT_EQ(p.str, nullptr);
    EXPECT_STREQ(g.str, "abc");
 
    free_token(&g);
}
 
TEST(Peek, PlusOperator) {
    Src src("+");
    Token p = peek_token(src.f, EOL_OPTIONAL);
    Token g = get_token(src.f, EOL_OPTIONAL);
    EXPECT_EQ(p.type, TOKEN_PLUS);
    EXPECT_EQ(p.str, nullptr);
    EXPECT_EQ(g.type, TOKEN_PLUS);
    EXPECT_EQ(g.str, nullptr);
    free_token(&p);
    free_token(&g);
}
 
TEST(Peek, IntLiteral42) {
    Src src("42");
    Token p = peek_token(src.f, EOL_OPTIONAL);
    Token g = get_token(src.f, EOL_OPTIONAL);
    EXPECT_EQ(p.type, TOKEN_INT_LITERAL);
    EXPECT_EQ(p.value.i, 42);
    EXPECT_EQ(g.type, TOKEN_INT_LITERAL);
    EXPECT_EQ(g.value.i, 42);
    free_token(&p);
    free_token(&g);
}
 
TEST(Peek, ExprSequence) {
    Src src("a + 1");
    const TokenType expected[] = {TOKEN_IDENTIFIER, TOKEN_PLUS, TOKEN_INT_LITERAL, TOKEN_EOF};
    for (TokenType exp : expected) {
        Token p = peek_token(src.f, EOL_OPTIONAL);
        Token g = get_token(src.f, EOL_OPTIONAL);
        EXPECT_EQ(p.type, exp);
        EXPECT_EQ(g.type, exp);
        free_token(&p);
        free_token(&g);
    }
}
 
TEST(Peek, EofMultiple) {
    Src src("x");
    Token gx = get_token(src.f, EOL_OPTIONAL);
    EXPECT_EQ(gx.type, TOKEN_IDENTIFIER);
    free_token(&gx);
 
    Token p1 = peek_token(src.f, EOL_OPTIONAL);
    Token p2 = peek_token(src.f, EOL_OPTIONAL);
    Token p3 = peek_token(src.f, EOL_OPTIONAL);
    EXPECT_EQ(p1.type, TOKEN_EOF);
    EXPECT_EQ(p2.type, TOKEN_EOF);
    EXPECT_EQ(p3.type, TOKEN_EOF);
    free_token(&p1);
    free_token(&p2);
    free_token(&p3);
 
    Token g1 = get_token(src.f, EOL_OPTIONAL);
    Token g2 = get_token(src.f, EOL_OPTIONAL);
    EXPECT_EQ(g1.type, TOKEN_EOF);
    EXPECT_EQ(g2.type, TOKEN_EOF);
    free_token(&g1);
    free_token(&g2);
}
 
TEST(Peek, StringEscaped) {
    Src src(R"("hi\n")");
    Token p = peek_token(src.f, EOL_OPTIONAL);
    Token g = get_token(src.f, EOL_OPTIONAL);
 
    EXPECT_EQ(p.type, TOKEN_STRING_LITERAL);
    ASSERT_NE(p.str, nullptr);
    EXPECT_STREQ(p.str, "hi\n");
    EXPECT_EQ(std::string(p.str).size(), 3u);
 
    EXPECT_EQ(g.type, TOKEN_STRING_LITERAL);
    ASSERT_NE(g.str, nullptr);
    EXPECT_STREQ(g.str, "hi\n");
 
    free_token(&p);
    free_token(&g);
}
 
TEST(Peek, LineNumbers) {
    Src src("a\n\nb");
    Token ga = get_token(src.f, EOL_OPTIONAL);
    EXPECT_EQ(ga.line, 1);
    free_token(&ga);
 
    Token p = peek_token(src.f, EOL_OPTIONAL);
    EXPECT_EQ(p.type, TOKEN_IDENTIFIER);
    EXPECT_STREQ(p.str, "b");
    EXPECT_EQ(p.line, 3);
 
    Token g = get_token(src.f, EOL_OPTIONAL);
    EXPECT_EQ(g.type, TOKEN_IDENTIFIER);
    EXPECT_STREQ(g.str, "b");
    EXPECT_EQ(g.line, 3);
 
    free_token(&p);
    free_token(&g);
}
 
TEST(Peek, IndentationBlock) {
    Src src("if x then\n  y\nz");
    const TokenType expected_types[] = {
        TOKEN_KW_IF,
        TOKEN_IDENTIFIER,
        TOKEN_KW_THEN,
        TOKEN_INDENT,
        TOKEN_IDENTIFIER,
        TOKEN_DEDENT,
        TOKEN_IDENTIFIER
    };
    const int expected_lines[] = {1, 1, 1, 2, 2, 3, 3};
 
    for (size_t i = 0; i < std::size(expected_types); ++i) {
        Token p = peek_token(src.f, EOL_OPTIONAL);
        Token g = get_token(src.f, EOL_OPTIONAL);
        EXPECT_EQ(p.type, expected_types[i]);
        EXPECT_EQ(g.type, expected_types[i]);
        EXPECT_EQ(p.line, expected_lines[i]);
        EXPECT_EQ(g.line, expected_lines[i]);
        free_token(&p);
        free_token(&g);
    }
}
 
TEST(Peek, Interpolation) {
    Src src("s\"a$b\"");
    struct Expected {
        TokenType type;
        const char* str;
    };
    const Expected expected[] = {
        {TOKEN_INTERP_BEGIN, nullptr},
        {TOKEN_INTERP_TEXT, "a"},
        {TOKEN_INTERP_VAR, "b"},
        {TOKEN_INTERP_END, nullptr},
        {TOKEN_EOF, nullptr},
    };
 
    for (const Expected& exp : expected) {
        Token p = peek_token(src.f, EOL_OPTIONAL);
        Token g = get_token(src.f, EOL_OPTIONAL);
        EXPECT_EQ(p.type, exp.type);
        EXPECT_EQ(g.type, exp.type);
        if (exp.str != nullptr) {
            ASSERT_NE(p.str, nullptr);
            ASSERT_NE(g.str, nullptr);
            EXPECT_STREQ(p.str, exp.str);
            EXPECT_STREQ(g.str, exp.str);
        } else {
            EXPECT_EQ(p.str, nullptr);
            EXPECT_EQ(g.str, nullptr);
        }
        free_token(&p);
        free_token(&g);
    }
}
 
TEST(PeekEolRules, RulesCheck) {
    Src src("x\ny");
    Token gx = get_token(src.f, EOL_OPTIONAL);
    EXPECT_EQ(gx.type, TOKEN_IDENTIFIER);
    free_token(&gx);
 
    Token p_req = peek_token(src.f, EOL_REQUIRED);
    EXPECT_EQ(p_req.type, TOKEN_EOL);
    EXPECT_EQ(p_req.line, 1);
 
    Token g_req = get_token(src.f, EOL_REQUIRED);
    EXPECT_EQ(g_req.type, TOKEN_EOL);
    EXPECT_EQ(g_req.line, 1);
 
    Token g_opt = get_token(src.f, EOL_OPTIONAL);
    EXPECT_EQ(g_opt.type, TOKEN_IDENTIFIER);
    EXPECT_STREQ(g_opt.str, "y");
    EXPECT_EQ(g_opt.line, 2);
 
    free_token(&p_req);
    free_token(&g_req);
    free_token(&g_opt);
}
 
TEST(PeekEolRules, OptRulesCheck) {
    Src src("x\ny");
    Token gx = get_token(src.f, EOL_OPTIONAL);
    EXPECT_EQ(gx.type, TOKEN_IDENTIFIER);
    free_token(&gx);
 
    Token p_opt = peek_token(src.f, EOL_OPTIONAL);
    EXPECT_EQ(p_opt.type, TOKEN_IDENTIFIER);
    EXPECT_STREQ(p_opt.str, "y");
    EXPECT_EQ(p_opt.line, 2);
 
    Token g_opt = get_token(src.f, EOL_OPTIONAL);
    EXPECT_EQ(g_opt.type, TOKEN_IDENTIFIER);
    EXPECT_STREQ(g_opt.str, "y");
    EXPECT_EQ(g_opt.line, 2);
 
    free_token(&p_opt);
    free_token(&g_opt);
}
 
static void run_peek_error(const std::string& input, EOLRule rule) {
    Src src(input);
    Token gx = get_token(src.f, EOL_OPTIONAL);
    free_token(&gx);
    Token p = peek_token(src.f, rule);
    free_token(&p);
}
 
TEST(PeekErrors, LexicalErrorOnPeek) {
    EXPECT_EXIT(run_peek_error("x $", EOL_OPTIONAL), ::testing::ExitedWithCode(1), "");
}
 
TEST(PeekErrors, SyntaxErrorRequiredOnPeek) {
    EXPECT_EXIT(run_peek_error("x y", EOL_REQUIRED), ::testing::ExitedWithCode(2), "");
}
 
TEST(PeekErrors, SyntaxErrorForbiddenOnPeek) {
    EXPECT_EXIT(run_peek_error("x\ny", EOL_FORBIDDEN), ::testing::ExitedWithCode(2), "");
}
 
TEST(PeekReset, ResetDiscardPeek) {
    {
        Src a("abc");
        Token p = peek_token(a.f, EOL_OPTIONAL);
        free_token(&p);
    }
    {
        Src b("xyz");
        Token g = get_token(b.f, EOL_OPTIONAL);
        EXPECT_EQ(g.type, TOKEN_IDENTIFIER);
        EXPECT_STREQ(g.str, "xyz");
        free_token(&g);
    }
}

static void run_peek_then_get_with_rules(EOLRule peek_rule, EOLRule get_rule) {
    Src src("x\ny");
    Token gx = get_token(src.f, EOL_OPTIONAL);
    free_token(&gx);
    Token p = peek_token(src.f, peek_rule);
    free_token(&p);
    Token g = get_token(src.f, get_rule);
    free_token(&g);
}

static void run_peek_twice_with_rules(EOLRule first, EOLRule second) {
    Src src("x\ny");
    Token gx = get_token(src.f, EOL_OPTIONAL);
    free_token(&gx);
    Token p1 = peek_token(src.f, first);
    free_token(&p1);
    Token p2 = peek_token(src.f, second);
    free_token(&p2);
}

TEST(PeekErrors, DifferentRuleOnGetIsInternalError) {
    EXPECT_EXIT(run_peek_then_get_with_rules(EOL_OPTIONAL, EOL_REQUIRED), ::testing::ExitedWithCode(ERR_INTERNAL), "");
    EXPECT_EXIT(run_peek_then_get_with_rules(EOL_REQUIRED, EOL_OPTIONAL), ::testing::ExitedWithCode(ERR_INTERNAL), "");
}

TEST(PeekErrors, DifferentRuleOnSecondPeekIsInternalError) {
    EXPECT_EXIT(run_peek_twice_with_rules(EOL_OPTIONAL, EOL_FORBIDDEN), ::testing::ExitedWithCode(ERR_INTERNAL), "");
}

TEST(PeekEolRules, SameRuleRepeated) {
    Src src("x\ny");
    Token gx = get_token(src.f, EOL_OPTIONAL);
    free_token(&gx);

    Token p1 = peek_token(src.f, EOL_REQUIRED);
    Token p2 = peek_token(src.f, EOL_REQUIRED);
    Token g = get_token(src.f, EOL_REQUIRED);
    EXPECT_EQ(p1.type, TOKEN_EOL);
    EXPECT_EQ(p2.type, TOKEN_EOL);
    EXPECT_EQ(g.type, TOKEN_EOL);
    free_token(&p1);
    free_token(&p2);
    free_token(&g);
}
