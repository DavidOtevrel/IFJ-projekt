/**
 * IFJ26
 * @file test_reduce.cpp
 *
 * @brief GoogleTest unit tests of reduce() from expression_syntactic.c
 *
 * AI-generated (Claude), prompt: "prosim napis GoogleTest unit test pro redukcni funkci"
 */
#include <gtest/gtest.h>

#include <cstdlib>
#include <cstring>

#define expression_syntactic expression_syntactic_in_test_reduction

extern "C" {
#include "expression_syntactic.c"
}

class ReduceTest : public ::testing::Test {
 protected:
  void SetUp() override {
    stack_init(&stack);
    push_terminal(TCLASS_EXPR_END, TOKEN_EOF, nullptr);  // '$'
  }
  void TearDown() override { stack_clear(&stack); }

  /** @brief pushes a terminal, str is copied because stack_pop frees it */
  void push_terminal(TableTerminalClass cls, TokenType type, const char* str) {
    StackElem elem;
    std::memset(&elem, 0, sizeof(elem));
    elem.kind = ELEM_TERMINAL;
    elem.data.elem_terminal.terminal_class = cls;
    elem.data.elem_terminal.token.type = type;
    elem.data.elem_terminal.token.line = 7;
    if (str != nullptr) {
      elem.data.elem_terminal.token.str = static_cast<char*>(std::malloc(std::strlen(str) + 1));
      std::strcpy(elem.data.elem_terminal.token.str, str);
    }
    ASSERT_EQ(stack_push(&stack, elem), ERR_OK);
  }

  void push_int_literal(long long value) {
    push_terminal(TCLASS_ID, TOKEN_INT_LITERAL, nullptr);
    stack.top->data.elem_terminal.token.value.i = value;
  }

  void push_double_literal(double value) {
    push_terminal(TCLASS_ID, TOKEN_DOUBLE_LITERAL, nullptr);
    stack.top->data.elem_terminal.token.value.d = value;
  }

  void push_handle() {
    StackElem elem;
    std::memset(&elem, 0, sizeof(elem));
    elem.kind = ELEM_HANDLE;
    ASSERT_EQ(stack_push(&stack, elem), ERR_OK);
  }

  /** @brief pushes an int expression node, the stack owns it */
  ExprNode* push_expr(long long value) {
    ExprNode* node = nullptr;
    EXPECT_EQ(ast_expr_create_int(value, 7, &node), ERR_OK);
    StackElem elem;
    std::memset(&elem, 0, sizeof(elem));
    elem.kind = ELEM_EXPR_NODE;
    elem.data.elem_expr_node.expr_node = node;
    EXPECT_EQ(stack_push(&stack, elem), ERR_OK);
    return node;
  }

  int size() const {
    int count = 0;
    for (const StackElem* e = stack.top; e != nullptr; e = e->next) {
      count++;
    }
    return count;
  }

  /** @brief the stack must be exactly "$ E", returns E (or nullptr) */
  ExprNode* result() const {
    if (stack.top == nullptr || stack.top->kind != ELEM_EXPR_NODE) {
      return nullptr;
    }
    const StackElem* below = stack.top->next;
    if (below == nullptr || below->kind != ELEM_TERMINAL || below->next != nullptr) {
      return nullptr;
    }
    return stack.top->data.elem_expr_node.expr_node;
  }

  Stack stack;
};

// One element

TEST_F(ReduceTest, IntLiteral) {
  push_handle();
  push_int_literal(42);
  ASSERT_EQ(reduce(&stack), ERR_OK);
  ExprNode* e = result();
  ASSERT_NE(e, nullptr);
  EXPECT_EQ(e->kind, KIND_INT);
  EXPECT_EQ(e->data.kind_int.value, 42);
  EXPECT_EQ(e->line, 7);
}

TEST_F(ReduceTest, DoubleLiteral) {
  push_handle();
  push_double_literal(2.5);
  ASSERT_EQ(reduce(&stack), ERR_OK);
  ExprNode* e = result();
  ASSERT_NE(e, nullptr);
  EXPECT_EQ(e->kind, KIND_DOUBLE);
  EXPECT_DOUBLE_EQ(e->data.kind_double.value, 2.5);
}

TEST_F(ReduceTest, StringLiteral) {
  push_handle();
  push_terminal(TCLASS_ID, TOKEN_STRING_LITERAL, "abc");
  ASSERT_EQ(reduce(&stack), ERR_OK);
  ExprNode* e = result();
  ASSERT_NE(e, nullptr);
  EXPECT_EQ(e->kind, KIND_STRING);
  EXPECT_STREQ(e->data.kind_string.string_start, "abc");
}

TEST_F(ReduceTest, Variable) {
  push_handle();
  push_terminal(TCLASS_ID, TOKEN_IDENTIFIER, "x");
  ASSERT_EQ(reduce(&stack), ERR_OK);
  ExprNode* e = result();
  ASSERT_NE(e, nullptr);
  EXPECT_EQ(e->kind, KIND_VARIABLE);
  EXPECT_STREQ(e->data.kind_variable.name, "x");
}

// Two elements

TEST_F(ReduceTest, UnaryMinus) {
  push_handle();
  push_terminal(TCLASS_NEG, TOKEN_MINUS, nullptr);
  push_expr(5);
  ASSERT_EQ(reduce(&stack), ERR_OK);
  ExprNode* e = result();
  ASSERT_NE(e, nullptr);
  EXPECT_EQ(e->kind, KIND_UNARY);
  EXPECT_EQ(e->data.kind_unary.op, OP_NEG);
  ASSERT_NE(e->data.kind_unary.operand, nullptr);
  EXPECT_EQ(e->data.kind_unary.operand->data.kind_int.value, 5);
}

TEST_F(ReduceTest, Unit) {
  push_handle();
  push_terminal(TCLASS_LPAREN, TOKEN_LPAR, nullptr);
  push_terminal(TCLASS_RPAREN, TOKEN_RPAR, nullptr);
  ASSERT_EQ(reduce(&stack), ERR_OK);
  ExprNode* e = result();
  ASSERT_NE(e, nullptr);
  EXPECT_EQ(e->kind, KIND_UNIT);
}

// Three elements

struct BinaryCase {
  TableTerminalClass terminal_class;
  TokenType token_type;
  Operator expected_op;
};

class BinaryReduceTest : public ReduceTest, public ::testing::WithParamInterface<BinaryCase> {};

TEST_P(BinaryReduceTest, BuildsBinaryNode) {
  const BinaryCase& c = GetParam();
  push_handle();
  push_expr(6);
  push_terminal(c.terminal_class, c.token_type, nullptr);
  push_expr(3);
  ASSERT_EQ(reduce(&stack), ERR_OK);
  ExprNode* e = result();
  ASSERT_NE(e, nullptr);
  EXPECT_EQ(e->kind, KIND_BINARY);
  EXPECT_EQ(e->data.kind_binary.op, c.expected_op);
  // the order of the operands matters for - and /
  EXPECT_EQ(e->data.kind_binary.left_operand->data.kind_int.value, 6);
  EXPECT_EQ(e->data.kind_binary.right_operand->data.kind_int.value, 3);
}

INSTANTIATE_TEST_SUITE_P(AllOperators, BinaryReduceTest,
                         ::testing::Values(BinaryCase{TCLASS_ADD_SUB, TOKEN_PLUS, OP_ADD},
                                           BinaryCase{TCLASS_ADD_SUB, TOKEN_MINUS,
                                                      OP_SUB},  // binary minus, not OP_NEG
                                           BinaryCase{TCLASS_MUL_DIV, TOKEN_MUL, OP_MUL},
                                           BinaryCase{TCLASS_MUL_DIV, TOKEN_DIV, OP_DIV},
                                           BinaryCase{TCLASS_ORDERING, TOKEN_LT, OP_LT},
                                           BinaryCase{TCLASS_ORDERING, TOKEN_LE, OP_LE},
                                           BinaryCase{TCLASS_ORDERING, TOKEN_GT, OP_GT},
                                           BinaryCase{TCLASS_ORDERING, TOKEN_GE, OP_GE},
                                           BinaryCase{TCLASS_EQUALITY, TOKEN_EQ, OP_EQ},
                                           BinaryCase{TCLASS_EQUALITY, TOKEN_NEQ, OP_NE}));

TEST_F(ReduceTest, Parentheses) {
  push_handle();
  push_terminal(TCLASS_LPAREN, TOKEN_LPAR, nullptr);
  ExprNode* inner = push_expr(9);
  push_terminal(TCLASS_RPAREN, TOKEN_RPAR, nullptr);
  ASSERT_EQ(reduce(&stack), ERR_OK);
  EXPECT_EQ(result(), inner);  // the subtree is taken over unchanged
}

TEST_F(ReduceTest, ReducedResultCanBeOperandAgain) {
  // E + E, then ( E )
  push_handle();
  push_expr(1);
  push_terminal(TCLASS_ADD_SUB, TOKEN_PLUS, nullptr);
  push_expr(2);
  ASSERT_EQ(reduce(&stack), ERR_OK);

  ExprNode* sum = result();
  ASSERT_NE(sum, nullptr);
  StackElem sum_elem = *stack.top;
  stack_pop(&stack);  // does not destroy the tree
  push_handle();
  push_terminal(TCLASS_LPAREN, TOKEN_LPAR, nullptr);
  ASSERT_EQ(stack_push(&stack, sum_elem), ERR_OK);
  push_terminal(TCLASS_RPAREN, TOKEN_RPAR, nullptr);
  ASSERT_EQ(reduce(&stack), ERR_OK);
  EXPECT_EQ(result(), sum);
}

// Errors: the stack stays untouched, the caller cleans it up

TEST_F(ReduceTest, MissingHandleIsInternalError) {
  push_int_literal(1);
  EXPECT_EQ(reduce(&stack), ERR_INTERNAL);
}

TEST_F(ReduceTest, EmptyHandleIsSyntaxError) {
  push_handle();
  int before = size();
  EXPECT_EQ(reduce(&stack), ERR_SYNTAX);
  EXPECT_EQ(size(), before);
}

TEST_F(ReduceTest, TooManyElements) {
  push_handle();
  push_expr(1);
  push_terminal(TCLASS_ADD_SUB, TOKEN_PLUS, nullptr);
  push_expr(2);
  push_terminal(TCLASS_ADD_SUB, TOKEN_PLUS, nullptr);
  int before = size();
  EXPECT_EQ(reduce(&stack), ERR_SYNTAX);
  EXPECT_EQ(size(), before);
}

TEST_F(ReduceTest, ThreeExpressionsWithoutOperator) {
  push_handle();
  push_expr(1);
  push_expr(2);
  push_expr(3);
  int before = size();
  EXPECT_EQ(reduce(&stack), ERR_SYNTAX);
  EXPECT_EQ(size(), before);
}

TEST_F(ReduceTest, TwoExpressionsWithoutOperator) {
  push_handle();
  push_expr(1);
  push_expr(2);
  EXPECT_EQ(reduce(&stack), ERR_SYNTAX);
}

TEST_F(ReduceTest, MissingRightParenthesis) {
  push_handle();
  push_terminal(TCLASS_LPAREN, TOKEN_LPAR, nullptr);
  push_expr(1);
  EXPECT_EQ(reduce(&stack), ERR_SYNTAX);
}

TEST_F(ReduceTest, IdWithNonOperandToken) {
  push_handle();
  push_terminal(TCLASS_ID, TOKEN_PLUS, nullptr);
  EXPECT_EQ(reduce(&stack), ERR_SYNTAX);
}

// depends on token_to_operator rejecting a class that is not a binary operator
TEST_F(ReduceTest, ParenthesisInsteadOfBinaryOperator) {
  push_handle();
  push_expr(1);
  push_terminal(TCLASS_LPAREN, TOKEN_LPAR, nullptr);
  push_expr(2);
  EXPECT_EQ(reduce(&stack), ERR_SYNTAX);
}