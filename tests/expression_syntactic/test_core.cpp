/**
 * IFJ26
 * @file test_syntax.cpp
 *
 * @brief GoogleTest tests of the whole expression analysis expression_syntactic() (basic assignment)
 *
 * AI-generated (Claude), prompt: "prosim napis GoogleTest unit test precedencni syntakticke analyzy vyrazu"
 */
#include <gtest/gtest.h>

#include <cstdio>  // fmemopen
#include <cstdlib>
#include <sstream>
#include <string>

// the function gets its own name in this test, so it does not clash with expression_syntactic.o
// and with the other tests that include the same .c file
#define expression_syntactic expression_syntactic_in_test_syntax
extern "C" {
#include "expression_syntactic.c"
}

extern "C" void scanner_reset(void);  // resets the static state of the scanner between the tests

// Helpers

/** @brief text of an operator in the tree dump */
static const char* operator_text(Operator op) {
  switch (op) {
    case OP_NEG:
      return "neg";
    case OP_MUL:
      return "*";
    case OP_DIV:
      return "/";
    case OP_ADD:
      return "+";
    case OP_SUB:
      return "-";
    case OP_LT:
      return "<";
    case OP_LE:
      return "<=";
    case OP_GT:
      return ">";
    case OP_GE:
      return ">=";
    case OP_EQ:
      return "==";
    case OP_NE:
      return "!=";
    case OP_NOT:
      return "!";
    case OP_AND:
      return "&&";
    case OP_OR:
      return "||";
  }
  return "?";
}

/** @brief the tree as a string in the prefix form, e.g. "(+ 1 (* 2 3))" */
static std::string to_str(const ExprNode* node) {
  if (node == nullptr) {
    return "NULL";
  }
  std::ostringstream out;
  switch (node->kind) {
    case KIND_INT:
      out << node->data.kind_int.value;
      break;
    case KIND_DOUBLE:
      out << node->data.kind_double.value;
      break;
    case KIND_STRING:
      out << '"' << node->data.kind_string.string_start << '"';
      break;
    case KIND_VARIABLE:
      out << node->data.kind_variable.name;
      break;
    case KIND_UNIT:
      out << "()";
      break;
    case KIND_UNARY:
      out << '(' << operator_text(node->data.kind_unary.op) << ' '
          << to_str(node->data.kind_unary.operand) << ')';
      break;
    case KIND_BINARY:
      out << '(' << operator_text(node->data.kind_binary.op) << ' '
          << to_str(node->data.kind_binary.left_operand) << ' '
          << to_str(node->data.kind_binary.right_operand) << ')';
      break;
    default:
      out << '?';
      break;
  }
  return out.str();
}

/** @brief a test parses one text, the fixture owns the tree and the file */
class SyntaxTest : public ::testing::Test {
 protected:
  void TearDown() override {
    ast_expr_destroy(node_);
    node_ = nullptr;
    scanner_reset();  // frees the peeked token of the scanner
    if (file_ != nullptr) {
      std::fclose(file_);
      file_ = nullptr;
    }
  }

  /** @brief parses the text as the input file, call it once per test */
  ErrorCode parse(const std::string& text) {
    scanner_reset();
    text_ = text;  // fmemopen needs a buffer that lives as long as the file
    if (text_.empty()) {
      ADD_FAILURE() << "the input text must not be empty";
      return ERR_INTERNAL;
    }
    file_ = fmemopen(&text_[0], text_.size(), "r");
    EXPECT_NE(file_, nullptr);
    return expression_syntactic(file_, &node_);
  }

  ExprNode* node_ = nullptr;
  FILE* file_ = nullptr;
  std::string text_;
};

// Tree shapes: priorities, associativity, unary operators, brackets (specification section 3)

struct TreeCase {
  const char* input;
  const char* expected;
};

class TreeShapeTest : public SyntaxTest, public ::testing::WithParamInterface<TreeCase> {};

TEST_P(TreeShapeTest, BuildsExpectedTree) {
  const TreeCase& c = GetParam();
  ASSERT_EQ(parse(c.input), ERR_OK) << "input: " << c.input;
  EXPECT_EQ(to_str(node_), c.expected) << "input: " << c.input;
}

INSTANTIATE_TEST_SUITE_P(Terms, TreeShapeTest,
                         ::testing::Values(TreeCase{"42", "42"}, TreeCase{"1_000_000", "1000000"},
                                           TreeCase{"2.5", "2.5"}, TreeCase{".5", "0.5"},
                                           TreeCase{"\"abc\"", "\"abc\""}, TreeCase{"x", "x"},
                                           TreeCase{"_x1", "_x1"}, TreeCase{"()", "()"}));

INSTANTIATE_TEST_SUITE_P(Brackets, TreeShapeTest,
                         ::testing::Values(TreeCase{"(x)", "x"}, TreeCase{"((x))", "x"},
                                           TreeCase{"(())", "()"},
                                           TreeCase{"(1 + 2) * 3", "(* (+ 1 2) 3)"},
                                           TreeCase{"1 * (2 + 3)", "(* 1 (+ 2 3))"},
                                           TreeCase{"a - (b - c)", "(- a (- b c))"},
                                           TreeCase{"(a < b) < c", "(< (< a b) c)"}));

// operators, each one alone
INSTANTIATE_TEST_SUITE_P(
    Operators, TreeShapeTest,
    ::testing::Values(TreeCase{"a + b", "(+ a b)"}, TreeCase{"a - b", "(- a b)"},
                      TreeCase{"a * b", "(* a b)"}, TreeCase{"a / b", "(/ a b)"},
                      TreeCase{"a < b", "(< a b)"}, TreeCase{"a <= b", "(<= a b)"},
                      TreeCase{"a > b", "(> a b)"}, TreeCase{"a >= b", "(>= a b)"},
                      TreeCase{"a == b", "(== a b)"}, TreeCase{"a != b", "(!= a b)"}));

// priority: 1 unary, 2 * /, 3 + -, 4 < <= > >=, 5 == !=
INSTANTIATE_TEST_SUITE_P(Priority, TreeShapeTest,
                         ::testing::Values(TreeCase{"1 + 2 * 3", "(+ 1 (* 2 3))"},
                                           TreeCase{"1 * 2 + 3", "(+ (* 1 2) 3)"},
                                           TreeCase{"1 - 2 / 3", "(- 1 (/ 2 3))"},
                                           TreeCase{"1 / 2 - 3", "(- (/ 1 2) 3)"},
                                           TreeCase{"a + b < c", "(< (+ a b) c)"},
                                           TreeCase{"a < b + c", "(< a (+ b c))"},
                                           TreeCase{"a * b < c * d", "(< (* a b) (* c d))"},
                                           TreeCase{"a + b == c", "(== (+ a b) c)"},
                                           TreeCase{"a < b == c", "(== (< a b) c)"},
                                           TreeCase{"a == b < c", "(== a (< b c))"},
                                           TreeCase{"a < b == c < d", "(== (< a b) (< c d))"},
                                           TreeCase{"a >= b != c <= d", "(!= (>= a b) (<= c d))"}));

// + - * / are left associative
INSTANTIATE_TEST_SUITE_P(Associativity, TreeShapeTest,
                         ::testing::Values(TreeCase{"a - b - c", "(- (- a b) c)"},
                                           TreeCase{"a / b / c", "(/ (/ a b) c)"},
                                           TreeCase{"a + b - c", "(- (+ a b) c)"},
                                           TreeCase{"a - b + c", "(+ (- a b) c)"},
                                           TreeCase{"a * b / c", "(/ (* a b) c)"},
                                           TreeCase{"a / b * c", "(* (/ a b) c)"},
                                           TreeCase{"1 - 2 - 3 - 4", "(- (- (- 1 2) 3) 4)"}));

// unary minus has the highest priority and is right associative, there are no negative literals
INSTANTIATE_TEST_SUITE_P(
    Unary, TreeShapeTest,
    ::testing::Values(TreeCase{"-a", "(neg a)"}, TreeCase{"-1", "(neg 1)"},
                      TreeCase{"--a", "(neg (neg a))"}, TreeCase{"- - - a", "(neg (neg (neg a)))"},
                      TreeCase{"-(a)", "(neg a)"}, TreeCase{"(-a)", "(neg a)"},
                      TreeCase{"-(a + b)", "(neg (+ a b))"}, TreeCase{"-a * b", "(* (neg a) b)"},
                      TreeCase{"-a + b", "(+ (neg a) b)"}, TreeCase{"a * -b", "(* a (neg b))"},
                      TreeCase{"a - -b", "(- a (neg b))"},
                      TreeCase{"a + -b * c", "(+ a (* (neg b) c))"}));

// white space and comments between tokens
INSTANTIATE_TEST_SUITE_P(WhiteSpaceAndComments, TreeShapeTest,
                         ::testing::Values(TreeCase{"a   +\tb", "(+ a b)"},
                                           TreeCase{"a+b*c", "(+ a (* b c))"},
                                           TreeCase{"a /* comment */ + b", "(+ a b)"},
                                           TreeCase{"a + b // comment", "(+ a b)"},
                                           // a line end inside brackets is only a white space
                                           TreeCase{"(a +\n  b)", "(+ a b)"}));

// the expression ends at the first token that cannot continue it
INSTANTIATE_TEST_SUITE_P(Terminators, TreeShapeTest,
                         ::testing::Values(TreeCase{"x then", "x"}, TreeCase{"x do", "x"},
                                           TreeCase{"x else", "x"}, TreeCase{"x;", "x"},
                                           TreeCase{"x\ny", "x"}, TreeCase{"a + b then", "(+ a b)"},
                                           TreeCase{"1 < 2 do", "(< 1 2)"}));

// Syntax errors that the analysis itself finds (it returns ERR_SYNTAX)

class SyntaxErrorTest : public SyntaxTest, public ::testing::WithParamInterface<const char*> {};

TEST_P(SyntaxErrorTest, ReturnsSyntaxError) {
  EXPECT_EQ(parse(GetParam()), ERR_SYNTAX) << "input: " << GetParam();
  EXPECT_EQ(node_, nullptr);  // no tree is given to the caller on an error
}

// the empty expression: the first token already ends it
INSTANTIATE_TEST_SUITE_P(Empty, SyntaxErrorTest, ::testing::Values("then", "do", ";"));

INSTANTIATE_TEST_SUITE_P(MissingOperand, SyntaxErrorTest,
                         ::testing::Values("1 + then", "1 * then", "* 1 then", "/ 1 then",
                                           "1 + * 2 then", "1 < then", "< 1 then", "- then",
                                           "1 - - then"));

INSTANTIATE_TEST_SUITE_P(MissingOperator, SyntaxErrorTest,
                         ::testing::Values("1 2 then", "a b then", "a 1 then", "1 \"s\" then",
                                           "() a then"));

INSTANTIATE_TEST_SUITE_P(Brackets2, SyntaxErrorTest,
                         ::testing::Values("( then", "(1 then", "(1 + 2", "1) then", ") then",
                                           "(1 + 2)) then", "((1) then", ") ( then", ")( then",
                                           "(1)(2) then"));

// relational operators cannot be chained (specification section 3)
INSTANTIATE_TEST_SUITE_P(Chaining, SyntaxErrorTest,
                         ::testing::Values("a < b < c", "a <= b > c", "a > b >= c", "a >= b < c",
                                           "a == b == c", "a == b != c", "a != b == c",
                                           "a < b < c then"));

// Arguments

TEST(ExpressionSyntacticArgumentsTest, NullInputIsInternalError) {
  ExprNode* node = reinterpret_cast<ExprNode*>(0x1);  // must be set to NULL
  EXPECT_EQ(expression_syntactic(nullptr, &node), ERR_INTERNAL);
}

TEST_F(SyntaxTest, NullOutputIsInternalError) {
  std::string text = "x";
  file_ = fmemopen(&text[0], text.size(), "r");
  ASSERT_NE(file_, nullptr);
  EXPECT_EQ(expression_syntactic(file_, nullptr), ERR_INTERNAL);
}

// Data types: the literals know their type, the rest is left for the semantic analysis
// (needs the types set in the constructors in ast.c)

TEST_F(SyntaxTest, LiteralsHaveType) {
  ASSERT_EQ(parse("1"), ERR_OK);
  EXPECT_EQ(node_->type, TYPE_INT);
}

TEST_F(SyntaxTest, DoubleLiteralHasType) {
  ASSERT_EQ(parse("1.5"), ERR_OK);
  EXPECT_EQ(node_->type, TYPE_DOUBLE);
}

TEST_F(SyntaxTest, StringLiteralHasType) {
  ASSERT_EQ(parse("\"a\""), ERR_OK);
  EXPECT_EQ(node_->type, TYPE_STRING);
}

TEST_F(SyntaxTest, UnitHasType) {
  ASSERT_EQ(parse("()"), ERR_OK);
  EXPECT_EQ(node_->type, TYPE_UNIT);
}

TEST_F(SyntaxTest, VariableTypeIsUnknown) {
  ASSERT_EQ(parse("x"), ERR_OK);
  EXPECT_EQ(node_->type, TYPE_UNKNOWN);
}

TEST_F(SyntaxTest, OperatorTypeIsUnknown) {
  ASSERT_EQ(parse("1 + 2"), ERR_OK);
  EXPECT_EQ(node_->type, TYPE_UNKNOWN);  // the semantic analysis decides it
}

TEST_F(SyntaxTest, NodeHasLineOfItsToken) {
  ASSERT_EQ(parse("a + b"), ERR_OK);
  EXPECT_EQ(node_->line, 1);
}

// What stays in the scanner after the analysis (the caller reads it next)

TEST_F(SyntaxTest, TerminatorIsNotConsumed) {
  ASSERT_EQ(parse("1 + 2 then"), ERR_OK);
  Token next = get_token(file_, EOL_EXPR);
  EXPECT_EQ(next.type, TOKEN_KW_THEN);
  free_token(&next);
}

TEST_F(SyntaxTest, LineEndIsNotConsumed) {
  ASSERT_EQ(parse("x\ny"), ERR_OK);
  Token next = get_token(file_, EOL_EXPR);
  EXPECT_EQ(next.type, TOKEN_EOL);
  free_token(&next);
}

TEST_F(SyntaxTest, EndOfFileEndsTheLastLine) {
  ASSERT_EQ(parse("x"), ERR_OK);
  Token next = get_token(file_, EOL_EXPR);
  EXPECT_EQ(next.type, TOKEN_EOL);  // a file may end without a line feed
  free_token(&next);
}

// The statement parser reads the terminator with its own rule, a wrong rule ends the process
// with 99, so these two run in a child process

TEST_F(SyntaxTest, TerminatorCanBeReadWithAnotherRule) {
  EXPECT_EXIT(
      {
        if (parse("x then") != ERR_OK) {
          std::exit(3);
        }
        Token next = get_token(file_, EOL_OPTIONAL);
        std::exit(next.type == TOKEN_KW_THEN ? 0 : 1);
      },
      ::testing::ExitedWithCode(0), "");
}

TEST_F(SyntaxTest, LineEndCanBeReadAsRequired) {
  EXPECT_EXIT(
      {
        if (parse("x\ny") != ERR_OK) {
          std::exit(3);
        }
        Token next = get_token(file_, EOL_REQUIRED);
        std::exit(next.type == TOKEN_EOL ? 0 : 1);
      },
      ::testing::ExitedWithCode(0), "");
}

// Errors found by the scanner end the process (exit code 1 lexical, 2 syntax),
// so they run in a child process too

TEST_F(SyntaxTest, LexicalErrorExitsWithOne) {
  EXPECT_EXIT(parse("1 + #"), ::testing::ExitedWithCode(1), "");
}

// an unfinished expression cannot continue on the next logical line (specification 1.2)
TEST_F(SyntaxTest, LineEndAfterOperatorExitsWithTwo) {
  EXPECT_EXIT(parse("1 +\n2"), ::testing::ExitedWithCode(2), "");
}

TEST_F(SyntaxTest, EndOfFileAfterOperatorExitsWithTwo) {
  EXPECT_EXIT(parse("1 +"), ::testing::ExitedWithCode(2), "");
}