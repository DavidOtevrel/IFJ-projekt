/**
 * IFJ26
 * @file test_expression_core.cpp
 *
 * @brief GoogleTest unit tests of core expression AST functions and DataType initialization
 *
 * AI-generated (Claude), prompt: "prosim napis GoogleTest unit test pro zaklad expression ast"
 */
#include <gtest/gtest.h>

#include <memory>
#include <string>
#include <utility>

extern "C" {
#include "ast.h"
}

// Helpers

/** @brief frees an expression tree, so a test cannot leak even when an assertion fails */
struct ExprDeleter {
  void operator()(ExprNode* node) const { ast_expr_destroy(node); }
};

using ExprPtr = std::unique_ptr<ExprNode, ExprDeleter>;

/** @brief creates an int node, the creation must succeed */
static ExprPtr make_int(long long value, int line = 1) {
  ExprNode* node = nullptr;
  EXPECT_EQ(ERR_OK, ast_expr_create_int(value, line, &node));
  return ExprPtr(node);
}

/** @brief creates a variable node, the creation must succeed */
static ExprPtr make_variable(const char* name, int line = 1) {
  ExprNode* node = nullptr;
  EXPECT_EQ(ERR_OK, ast_expr_create_variable(name, line, &node));
  return ExprPtr(node);
}

/** @brief creates a unary node, the operand is taken over by the new node */
static ExprPtr make_unary(Operator op, ExprPtr operand, int line = 1) {
  ExprNode* node = nullptr;
  ErrorCode error_code = ast_expr_create_unary(op, operand.get(), line, &node);
  EXPECT_EQ(ERR_OK, error_code);
  if (error_code == ERR_OK) {
    operand.release();  // vlastnictvi prevzal uzel
  }
  return ExprPtr(node);
}

/** @brief creates a binary node, both operands are taken over by the new node */
static ExprPtr make_binary(Operator op, ExprPtr left, ExprPtr right, int line = 1) {
  ExprNode* node = nullptr;
  ErrorCode error_code = ast_expr_create_binary(op, left.get(), right.get(), line, &node);
  EXPECT_EQ(ERR_OK, error_code);
  if (error_code == ERR_OK) {
    left.release();
    right.release();
  }
  return ExprPtr(node);
}

// Literals

TEST(AstExprLiterals, IntFillsKindTypeLineAndValue) {
  ExprNode* node = nullptr;
  ASSERT_EQ(ERR_OK, ast_expr_create_int(42, 7, &node));
  ExprPtr guard(node);

  EXPECT_EQ(KIND_INT, node->kind);
  EXPECT_EQ(TYPE_INT, node->type);  // typ literalu je znamy hned
  EXPECT_EQ(7, node->line);
  EXPECT_EQ(42, node->data.kind_int.value);
}

TEST(AstExprLiterals, IntKeepsZeroAndLargeValues) {
  ExprPtr zero = make_int(0);
  ExprPtr large = make_int(2147483647LL);

  EXPECT_EQ(0, zero->data.kind_int.value);
  EXPECT_EQ(2147483647LL, large->data.kind_int.value);
}

TEST(AstExprLiterals, DoubleFillsKindTypeLineAndValue) {
  ExprNode* node = nullptr;
  ASSERT_EQ(ERR_OK, ast_expr_create_double(3.5, 4, &node));
  ExprPtr guard(node);

  EXPECT_EQ(KIND_DOUBLE, node->kind);
  EXPECT_EQ(TYPE_DOUBLE, node->type);
  EXPECT_EQ(4, node->line);
  EXPECT_DOUBLE_EQ(3.5, node->data.kind_double.value);
}

TEST(AstExprLiterals, StringFillsKindTypeLineAndText) {
  ExprNode* node = nullptr;
  ASSERT_EQ(ERR_OK, ast_expr_create_string("hello", 2, &node));
  ExprPtr guard(node);

  EXPECT_EQ(KIND_STRING, node->kind);
  EXPECT_EQ(TYPE_STRING, node->type);
  EXPECT_EQ(2, node->line);
  EXPECT_STREQ("hello", node->data.kind_string.string_start);
}

TEST(AstExprLiterals, StringIsCopiedNotShared) {
  std::string source = "abc";
  ExprNode* node = nullptr;
  ASSERT_EQ(ERR_OK, ast_expr_create_string(source.c_str(), 1, &node));
  ExprPtr guard(node);

  source[0] = 'X';  // zmena originalu se nesmi projevit v uzlu

  EXPECT_NE(source.c_str(), node->data.kind_string.string_start);
  EXPECT_STREQ("abc", node->data.kind_string.string_start);
}

TEST(AstExprLiterals, EmptyStringIsValid) {
  ExprNode* node = nullptr;
  ASSERT_EQ(ERR_OK, ast_expr_create_string("", 1, &node));
  ExprPtr guard(node);

  ASSERT_NE(nullptr, node->data.kind_string.string_start);
  EXPECT_STREQ("", node->data.kind_string.string_start);
}

TEST(AstExprLiterals, StringKeepsDecodedSpecialCharacters) {
  ExprNode* node = nullptr;
  ASSERT_EQ(ERR_OK, ast_expr_create_string("a\nb\t\"c\\", 1, &node));
  ExprPtr guard(node);

  EXPECT_STREQ("a\nb\t\"c\\", node->data.kind_string.string_start);
}

TEST(AstExprLiterals, UnitFillsKindTypeAndLine) {
  ExprNode* node = nullptr;
  ASSERT_EQ(ERR_OK, ast_expr_create_unit(9, &node));
  ExprPtr guard(node);

  EXPECT_EQ(KIND_UNIT, node->kind);
  EXPECT_EQ(TYPE_UNIT, node->type);
  EXPECT_EQ(9, node->line);
}

// Int to double conversion

TEST(AstExprConversion, IntToDoubleWrapsIntAndHasTypeDouble) {
  ExprPtr integer = make_int(5, 5);
  ExprNode* integer_raw = integer.get();

  ExprNode* node = nullptr;
  ASSERT_EQ(ERR_OK, ast_expr_create_int_to_double(integer.release(), &node));
  ExprPtr guard(node);

  EXPECT_EQ(KIND_INT_TO_DOUBLE, node->kind);
  EXPECT_EQ(TYPE_DOUBLE, node->type);
  EXPECT_EQ(5, node->line);  // radek se prebira z puvodniho uzlu
  EXPECT_EQ(integer_raw, node->data.kind_int_to_double.integer);
  EXPECT_EQ(TYPE_INT, integer_raw->type);  // puvodni uzel zustava Int
}

// Variable

TEST(AstExprVariable, FillsKindLineAndName) {
  ExprNode* node = nullptr;
  ASSERT_EQ(ERR_OK, ast_expr_create_variable("counter", 3, &node));
  ExprPtr guard(node);

  EXPECT_EQ(KIND_VARIABLE, node->kind);
  EXPECT_EQ(3, node->line);
  EXPECT_STREQ("counter", node->data.kind_variable.name);
}

TEST(AstExprVariable, TypeAndSymbolAreLeftForSemanticAnalysis) {
  ExprPtr node = make_variable("x");

  EXPECT_EQ(TYPE_UNKNOWN, node->type);
  EXPECT_EQ(nullptr, node->data.kind_variable.sym);
}

TEST(AstExprVariable, NameIsCopiedNotShared) {
  std::string source = "abc";
  ExprPtr node = make_variable(source.c_str());

  source[0] = 'X';

  EXPECT_NE(source.c_str(), node->data.kind_variable.name);
  EXPECT_STREQ("abc", node->data.kind_variable.name);
}

// Operators

TEST(AstExprOperators, UnaryStoresOperatorOperandAndLine) {
  ExprPtr operand = make_int(5);
  ExprNode* operand_raw = operand.get();

  ExprNode* node = nullptr;
  ASSERT_EQ(ERR_OK, ast_expr_create_unary(OP_NEG, operand.release(), 6, &node));
  ExprPtr guard(node);

  EXPECT_EQ(KIND_UNARY, node->kind);
  EXPECT_EQ(TYPE_UNKNOWN, node->type);  // typ urci az semanticka analyza
  EXPECT_EQ(6, node->line);
  EXPECT_EQ(OP_NEG, node->data.kind_unary.op);
  EXPECT_EQ(operand_raw, node->data.kind_unary.operand);
}

TEST(AstExprOperators, BinaryStoresOperatorOperandsAndLine) {
  const Operator binary_ops[] = {OP_MUL, OP_DIV, OP_ADD, OP_SUB, OP_LT,
                                 OP_LE,  OP_GT,  OP_GE,  OP_EQ,  OP_NE};

  for (Operator op : binary_ops) {
    SCOPED_TRACE(op);
    ExprPtr left = make_int(1);
    ExprPtr right = make_int(2);
    ExprNode* left_raw = left.get();
    ExprNode* right_raw = right.get();

    ExprNode* node = nullptr;
    ASSERT_EQ(ERR_OK, ast_expr_create_binary(op, left.release(), right.release(), 8, &node));
    ExprPtr guard(node);

    EXPECT_EQ(KIND_BINARY, node->kind);
    EXPECT_EQ(TYPE_UNKNOWN, node->type);
    EXPECT_EQ(8, node->line);
    EXPECT_EQ(op, node->data.kind_binary.op);
    EXPECT_EQ(left_raw, node->data.kind_binary.left_operand);
    EXPECT_EQ(right_raw, node->data.kind_binary.right_operand);
  }
}

TEST(AstExprOperators, NestedTreeKeepsItsShape) {
  // -(a + 2) * 3
  ExprPtr sum = make_binary(OP_ADD, make_variable("a"), make_int(2));
  ExprNode* sum_raw = sum.get();
  ExprPtr neg = make_unary(OP_NEG, std::move(sum));
  ExprPtr product = make_binary(OP_MUL, std::move(neg), make_int(3));

  ASSERT_EQ(KIND_BINARY, product->kind);
  ExprNode* left = product->data.kind_binary.left_operand;
  ExprNode* right = product->data.kind_binary.right_operand;

  ASSERT_EQ(KIND_UNARY, left->kind);
  EXPECT_EQ(sum_raw, left->data.kind_unary.operand);
  EXPECT_EQ(OP_ADD, sum_raw->data.kind_binary.op);
  EXPECT_EQ(KIND_VARIABLE, sum_raw->data.kind_binary.left_operand->kind);
  EXPECT_EQ(KIND_INT, sum_raw->data.kind_binary.right_operand->kind);
  ASSERT_EQ(KIND_INT, right->kind);
  EXPECT_EQ(3, right->data.kind_int.value);
}

// Destroy

TEST(AstExprDestroy, NullIsAllowed) {
  ast_expr_destroy(nullptr);
  SUCCEED();
}

TEST(AstExprDestroy, FreesWholeTreeWithoutDoubleFree) {
  // pro kontrolu uniku pameti spustte testy pod AddressSanitizerem nebo Valgrindem
  ExprNode* string_node = nullptr;
  ASSERT_EQ(ERR_OK, ast_expr_create_string("text", 1, &string_node));
  ExprPtr converted_int = make_int(1);
  ExprNode* converted = nullptr;
  ASSERT_EQ(ERR_OK, ast_expr_create_int_to_double(converted_int.release(), &converted));
  ExprPtr tree = make_binary(OP_ADD, make_unary(OP_NEG, ExprPtr(converted)),
                             make_binary(OP_MUL, make_variable("v"), ExprPtr(string_node)));

  EXPECT_EQ(KIND_BINARY, tree->kind);
}