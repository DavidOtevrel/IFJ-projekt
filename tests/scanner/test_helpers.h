#pragma once

#include <gtest/gtest.h>
#include <cstdio>
#include <string>
#include <vector>

extern "C" {
#include "scanner.h"
#include "error.h"

void scanner_reset(void);
}

struct TestToken {
    TokenType type = TOKEN_EOF;
    int line = 0;
    long long i = 0;
    double d = 0.0;
    std::string str;
};

inline std::vector<TestToken> lex(const std::string& src,
                                  EOLRule rule = EOL_OPTIONAL) {
    scanner_reset();

    std::string buf = src;
    FILE* f = nullptr;
    if (buf.empty()) {
        f = tmpfile();
    } else {
        f = fmemopen(&buf[0], buf.size(), "r");
    }
    if (!f) {
        ADD_FAILURE() << "Nepodarilo se otevrit vstupni stream v lex()";
        return {};
    }

    std::vector<TestToken> result;
    while (true) {
        Token tok = get_token(f, rule);

        TestToken tt;
        tt.type = tok.type;
        tt.line = tok.line;

        switch (tok.type) {
            case TOKEN_INT_LITERAL:
                tt.i = tok.value.i;
                break;
            case TOKEN_DOUBLE_LITERAL:
                tt.d = tok.value.d;
                break;
            default:
                break;
        }
        if (tok.str != nullptr) {
            tt.str = tok.str;
        }

        result.push_back(tt);
        bool is_eof = (tok.type == TOKEN_EOF);
        free_token(&tok);

        if (is_eof) {
            break;
        }
    }

    fclose(f);
    return result;
}

inline std::vector<TokenType> types(const std::string& src,
                                    EOLRule rule = EOL_OPTIONAL) {
    std::vector<TestToken> tokens = lex(src, rule);
    std::vector<TokenType> out;
    out.reserve(tokens.size());
    for (const auto& t : tokens) {
        out.push_back(t.type);
    }
    return out;
}

#define EXPECT_LEX_ERROR(src, code) \
    EXPECT_EXIT(lex(src), ::testing::ExitedWithCode(code), "")

inline std::vector<TestToken> lex_rules(const std::string& src,
                                        const std::string& rules) {
    scanner_reset();

    std::string buf = src;
    FILE* f = nullptr;
    if (buf.empty()) {
        f = tmpfile();
    } else {
        f = fmemopen(&buf[0], buf.size(), "r");
    }
    if (!f) {
        ADD_FAILURE() << "Nepodarilo se otevrit vstupni stream v lex_rules()";
        return {};
    }

    std::vector<TestToken> result;
    for (char r : rules) {
        EOLRule rule = EOL_OPTIONAL;
        if (r == 'R') {
            rule = EOL_REQUIRED;
        } else if (r == 'F') {
            rule = EOL_FORBIDDEN;
        }

        Token tok = get_token(f, rule);

        TestToken tt;
        tt.type = tok.type;
        tt.line = tok.line;
        switch (tok.type) {
            case TOKEN_INT_LITERAL:
                tt.i = tok.value.i;
                break;
            case TOKEN_DOUBLE_LITERAL:
                tt.d = tok.value.d;
                break;
            default:
                break;
        }
        if (tok.str != nullptr) {
            tt.str = tok.str;
        }
        result.push_back(tt);

        bool is_eof = (tok.type == TOKEN_EOF);
        free_token(&tok);

        if (is_eof) {
            break;
        }
    }

    fclose(f);
    return result;
}

inline std::vector<TokenType> types_rules(const std::string& src,
                                          const std::string& rules) {
    std::vector<TestToken> tokens = lex_rules(src, rules);
    std::vector<TokenType> out;
    out.reserve(tokens.size());
    for (const auto& t : tokens) {
        out.push_back(t.type);
    }
    return out;
}

#define EXPECT_LEX_ERROR_RULES(src, rules, code) \
    EXPECT_EXIT(lex_rules(src, rules), ::testing::ExitedWithCode(code), "")
    