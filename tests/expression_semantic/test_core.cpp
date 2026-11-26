/**
 * IFJ26
 * @file expression_semantic_test.cpp
 *
 * @brief GoogleTest unit tests of expression_semantic() (base assignment only)
 *
 * AI-generated (Claude), prompt: "prosim napis GoogleTest unit test semanticke analyzy vyrazu pro zaklad"
 */
#include <gtest/gtest.h>

#include <vector>

extern "C" {
#include "ast.h"
#include "error.h"
#include "expression_semantic.h"
#include "symtable.h"
#include "types.h"
}

namespace {

const Operator kArithmeticOps[] = {OP_ADD, OP_SUB, OP_MUL, OP_DIV};
const Operator kRelationalOps[] = {OP_LT, OP_LE, OP_GT, OP_GE};
const Operator kEqualityOps[] = {OP_EQ, OP_NE};

class ExpressionSemanticTest : public ::testing::Test {
 protected:
  void SetUp() override {
    ASSERT_EQ(symtable_create(&table_), ERR_OK);

    // variables live in a function body scope, so the test pretends to analyze one
    Symbol* func_sym = nullptr;
    ASSERT_EQ(symtable_insert_func(table_, "test_function", TYPE_UNIT, false, &func_sym), ERR_OK);
    ASSERT_EQ(symtable_enter_func(table_, func_sym), ERR_OK);
  }

  void TearDown() override {
    for (ExprNode* root : roots_) {
      ast_expr_destroy(root);
    }
    symtable_leave_func(table_);  // symmetrical to symtable_enter_func() in SetUp()
    symtable_destroy(table_);
  }

  // node builders

  ExprNode* Int(long long value) {
    ExprNode* node = nullptr;
    EXPECT_EQ(ast_expr_create_int(value, 1, &node), ERR_OK);
    return node;
  }

  ExprNode* Dbl(double value) {
    ExprNode* node = nullptr;
    EXPECT_EQ(ast_expr_create_double(value, 1, &node), ERR_OK);
    return node;
  }

  ExprNode* Str(const char* value) {
    ExprNode* node = nullptr;
    EXPECT_EQ(ast_expr_create_string(value, 1, &node), ERR_OK);
    return node;
  }

  ExprNode* Unit() {
    ExprNode* node = nullptr;
    EXPECT_EQ(ast_expr_create_unit(1, &node), ERR_OK);
    return node;
  }

  ExprNode* Var(const char* name) {
    ExprNode* node = nullptr;
    EXPECT_EQ(ast_expr_create_variable(name, 1, &node), ERR_OK);
    return node;
  }

  ExprNode* Neg(ExprNode* operand) {
    ExprNode* node = nullptr;
    EXPECT_EQ(ast_expr_create_unary(OP_NEG, operand, 1, &node), ERR_OK);
    return node;
  }

  ExprNode* Bin(Operator op, ExprNode* left, ExprNode* right) {
    ExprNode* node = nullptr;
    EXPECT_EQ(ast_expr_create_binary(op, left, right, 1, &node), ERR_OK);
    return node;
  }

  // helpers

  void DefineVar(const char* name, DataType type) {
    Symbol* sym = nullptr;
    ASSERT_EQ(symtable_insert_var(table_, name, type, true, &sym), ERR_OK);
  }

  /** runs the analysis, the tree is freed in TearDown() */
  ErrorCode Analyze(ExprNode* root) {
    roots_.push_back(root);
    return expression_semantic(root, table_);
  }

  /** expects the analysis to pass and the whole expression to have the given type */
  void ExpectType(ExprNode* root, DataType expected) {
    ASSERT_NE(root, nullptr);
    EXPECT_EQ(Analyze(root), ERR_OK);
    EXPECT_EQ(root->type, expected);
  }

  /** expects the analysis to fail with the given error code */
  void ExpectError(ExprNode* root, ErrorCode expected) {
    ASSERT_NE(root, nullptr);
    EXPECT_EQ(Analyze(root), expected);
  }

  SymTable* table_ = nullptr;
  std::vector<ExprNode*> roots_;
};

// ---------------------------------------------------------------- literals (1.1, 1.3)

TEST_F(ExpressionSemanticTest, IntLiteralIsInt) { ExpectType(Int(42), TYPE_INT); }

TEST_F(ExpressionSemanticTest, DoubleLiteralIsDouble) { ExpectType(Dbl(3.14), TYPE_DOUBLE); }

TEST_F(ExpressionSemanticTest, StringLiteralIsString) { ExpectType(Str("abc"), TYPE_STRING); }

TEST_F(ExpressionSemanticTest, UnitLiteralIsUnit) { ExpectType(Unit(), TYPE_UNIT); }

// ---------------------------------------------------------------- variables (2.2)

TEST_F(ExpressionSemanticTest, VariableTakesItsDeclaredType) {
  DefineVar("i", TYPE_INT);
  DefineVar("d", TYPE_DOUBLE);
  DefineVar("s", TYPE_STRING);
  DefineVar("u", TYPE_UNIT);

  ExpectType(Var("i"), TYPE_INT);
  ExpectType(Var("d"), TYPE_DOUBLE);
  ExpectType(Var("s"), TYPE_STRING);
  ExpectType(Var("u"), TYPE_UNIT);
}

TEST_F(ExpressionSemanticTest, VariableIsLinkedToItsSymbol) {
  DefineVar("x", TYPE_INT);
  Symbol* expected = nullptr;
  ASSERT_EQ(symtable_lookup_var(table_, "x", &expected), ERR_OK);

  ExprNode* node = Var("x");
  ExpectType(node, TYPE_INT);
  EXPECT_EQ(node->data.kind_variable.sym, expected);
}

TEST_F(ExpressionSemanticTest, UndefinedVariableIsError3) {
  ExpectError(Var("nothing"), ERR_UNDEF);
}

// ---------------------------------------------------------------- unary minus (3)

TEST_F(ExpressionSemanticTest, UnaryMinusOnIntIsInt) { ExpectType(Neg(Int(5)), TYPE_INT); }

TEST_F(ExpressionSemanticTest, UnaryMinusOnDoubleIsDouble) {
  ExpectType(Neg(Dbl(5.5)), TYPE_DOUBLE);
}

TEST_F(ExpressionSemanticTest, UnaryMinusOnNumericVariableKeepsType) {
  DefineVar("i", TYPE_INT);
  DefineVar("d", TYPE_DOUBLE);
  ExpectType(Neg(Var("i")), TYPE_INT);
  ExpectType(Neg(Var("d")), TYPE_DOUBLE);
}

TEST_F(ExpressionSemanticTest, UnaryMinusCanBeNested) { ExpectType(Neg(Neg(Int(5))), TYPE_INT); }

TEST_F(ExpressionSemanticTest, UnaryMinusOnStringIsError6) { ExpectError(Neg(Str("a")), ERR_TYPE); }

TEST_F(ExpressionSemanticTest, UnaryMinusOnUnitIsError6) { ExpectError(Neg(Unit()), ERR_TYPE); }

TEST_F(ExpressionSemanticTest, UnaryMinusOnComparisonIsError6) {
  // the result of a comparison (Boolean) is not a number
  ExpectError(Neg(Bin(OP_LT, Int(1), Int(2))), ERR_TYPE);
}

TEST_F(ExpressionSemanticTest, UnaryMinusOnUndefinedVariableIsError3) {
  ExpectError(Neg(Var("nothing")), ERR_UNDEF);
}

// ---------------------------------------------------------------- arithmetic (3)

TEST_F(ExpressionSemanticTest, IntOpIntIsInt) {
  for (Operator op : kArithmeticOps) {
    SCOPED_TRACE(static_cast<int>(op));
    ExpectType(Bin(op, Int(7), Int(2)), TYPE_INT);
  }
}

TEST_F(ExpressionSemanticTest, DoubleOpDoubleIsDouble) {
  for (Operator op : kArithmeticOps) {
    SCOPED_TRACE(static_cast<int>(op));
    ExpectType(Bin(op, Dbl(7.0), Dbl(2.0)), TYPE_DOUBLE);
  }
}

TEST_F(ExpressionSemanticTest, IntOpDoubleIsDouble) {
  for (Operator op : kArithmeticOps) {
    SCOPED_TRACE(static_cast<int>(op));
    ExpectType(Bin(op, Int(7), Dbl(2.0)), TYPE_DOUBLE);
  }
}

TEST_F(ExpressionSemanticTest, DoubleOpIntIsDouble) {
  for (Operator op : kArithmeticOps) {
    SCOPED_TRACE(static_cast<int>(op));
    ExpectType(Bin(op, Dbl(7.0), Int(2)), TYPE_DOUBLE);
  }
}

TEST_F(ExpressionSemanticTest, IntOperandIsConvertedToDoubleOnTheLeft) {
  ExprNode* root = Bin(OP_ADD, Int(1), Dbl(2.0));
  ExpectType(root, TYPE_DOUBLE);

  ExprNode* left = root->data.kind_binary.left_operand;
  EXPECT_EQ(left->kind, KIND_INT_TO_DOUBLE);
  EXPECT_EQ(left->type, TYPE_DOUBLE);
  EXPECT_EQ(left->data.kind_int_to_double.integer->kind, KIND_INT);
  EXPECT_EQ(root->data.kind_binary.right_operand->kind, KIND_DOUBLE);  // untouched
}

TEST_F(ExpressionSemanticTest, IntOperandIsConvertedToDoubleOnTheRight) {
  ExprNode* root = Bin(OP_MUL, Dbl(2.0), Int(1));
  ExpectType(root, TYPE_DOUBLE);

  ExprNode* right = root->data.kind_binary.right_operand;
  EXPECT_EQ(right->kind, KIND_INT_TO_DOUBLE);
  EXPECT_EQ(right->type, TYPE_DOUBLE);
  EXPECT_EQ(root->data.kind_binary.left_operand->kind, KIND_DOUBLE);  // untouched
}

TEST_F(ExpressionSemanticTest, NothingIsConvertedWhenBothOperandsAreInt) {
  ExprNode* root = Bin(OP_ADD, Int(1), Int(2));
  ExpectType(root, TYPE_INT);
  EXPECT_EQ(root->data.kind_binary.left_operand->kind, KIND_INT);
  EXPECT_EQ(root->data.kind_binary.right_operand->kind, KIND_INT);
}

TEST_F(ExpressionSemanticTest, IntVariableIsConvertedWhenUsedWithDouble) {
  DefineVar("i", TYPE_INT);
  ExprNode* root = Bin(OP_SUB, Var("i"), Dbl(1.5));
  ExpectType(root, TYPE_DOUBLE);
  EXPECT_EQ(root->data.kind_binary.left_operand->kind, KIND_INT_TO_DOUBLE);
}

TEST_F(ExpressionSemanticTest, IntegerDivisionByZeroIsNotACompileError) {
  // spec: integer division by zero is a runtime error of the target language
  ExpectType(Bin(OP_DIV, Int(1), Int(0)), TYPE_INT);
}

TEST_F(ExpressionSemanticTest, DoubleDivisionByZeroIsNotACompileError) {
  ExpectType(Bin(OP_DIV, Dbl(1.0), Dbl(0.0)), TYPE_DOUBLE);
}

TEST_F(ExpressionSemanticTest, ArithmeticWithUnaryMinusOperand) {
  ExpectType(Bin(OP_MUL, Neg(Int(2)), Int(3)), TYPE_INT);
  ExpectType(Bin(OP_MUL, Neg(Int(2)), Dbl(3.0)), TYPE_DOUBLE);
}

// ---------------------------------------------------------------- strings (3)

TEST_F(ExpressionSemanticTest, StringPlusStringIsConcatenation) {
  ExpectType(Bin(OP_ADD, Str("a"), Str("b")), TYPE_STRING);
}

TEST_F(ExpressionSemanticTest, ConcatenationCanBeChained) {
  ExpectType(Bin(OP_ADD, Bin(OP_ADD, Str("a"), Str("b")), Str("c")), TYPE_STRING);
}

TEST_F(ExpressionSemanticTest, StringsCannotBeSubtractedMultipliedOrDivided) {
  const Operator ops[] = {OP_SUB, OP_MUL, OP_DIV};
  for (Operator op : ops) {
    SCOPED_TRACE(static_cast<int>(op));
    ExpectError(Bin(op, Str("a"), Str("b")), ERR_TYPE);
  }
}

TEST_F(ExpressionSemanticTest, StringAndNumberCannotBeMixed) {
  // no automatic conversion to String (toStr must be used)
  for (Operator op : kArithmeticOps) {
    SCOPED_TRACE(static_cast<int>(op));
    ExpectError(Bin(op, Str("a"), Int(1)), ERR_TYPE);
    ExpectError(Bin(op, Int(1), Str("a")), ERR_TYPE);
    ExpectError(Bin(op, Str("a"), Dbl(1.0)), ERR_TYPE);
    ExpectError(Bin(op, Dbl(1.0), Str("a")), ERR_TYPE);
  }
}

// ---------------------------------------------------------------- Unit and Boolean operands

TEST_F(ExpressionSemanticTest, UnitCannotBeUsedInArithmetic) {
  for (Operator op : kArithmeticOps) {
    SCOPED_TRACE(static_cast<int>(op));
    ExpectError(Bin(op, Unit(), Unit()), ERR_TYPE);
    ExpectError(Bin(op, Unit(), Int(1)), ERR_TYPE);
    ExpectError(Bin(op, Int(1), Unit()), ERR_TYPE);
  }
}

TEST_F(ExpressionSemanticTest, ComparisonResultCannotBeUsedInArithmetic) {
  for (Operator op : kArithmeticOps) {
    SCOPED_TRACE(static_cast<int>(op));
    ExpectError(Bin(op, Bin(OP_LT, Int(1), Int(2)), Int(3)), ERR_TYPE);
    ExpectError(Bin(op, Int(3), Bin(OP_LT, Int(1), Int(2))), ERR_TYPE);
  }
}

// ---------------------------------------------------------------- relational (3)

TEST_F(ExpressionSemanticTest, RelationalOnTwoIntsIsBoolean) {
  for (Operator op : kRelationalOps) {
    SCOPED_TRACE(static_cast<int>(op));
    ExpectType(Bin(op, Int(1), Int(2)), TYPE_BOOLEAN);
  }
}

TEST_F(ExpressionSemanticTest, RelationalOnTwoDoublesIsBoolean) {
  for (Operator op : kRelationalOps) {
    SCOPED_TRACE(static_cast<int>(op));
    ExpectType(Bin(op, Dbl(1.0), Dbl(2.0)), TYPE_BOOLEAN);
  }
}

TEST_F(ExpressionSemanticTest, RelationalOnTwoStringsIsBoolean) {
  // strings are compared lexicographically
  for (Operator op : kRelationalOps) {
    SCOPED_TRACE(static_cast<int>(op));
    ExpectType(Bin(op, Str("a"), Str("b")), TYPE_BOOLEAN);
  }
}

TEST_F(ExpressionSemanticTest, RelationalOnIntAndDoubleConvertsIntToDouble) {
  for (Operator op : kRelationalOps) {
    SCOPED_TRACE(static_cast<int>(op));

    ExprNode* int_left = Bin(op, Int(1), Dbl(2.0));
    ExpectType(int_left, TYPE_BOOLEAN);
    EXPECT_EQ(int_left->data.kind_binary.left_operand->kind, KIND_INT_TO_DOUBLE);

    ExprNode* int_right = Bin(op, Dbl(2.0), Int(1));
    ExpectType(int_right, TYPE_BOOLEAN);
    EXPECT_EQ(int_right->data.kind_binary.right_operand->kind, KIND_INT_TO_DOUBLE);
  }
}

TEST_F(ExpressionSemanticTest, RelationalOnStringAndNumberIsError6) {
  for (Operator op : kRelationalOps) {
    SCOPED_TRACE(static_cast<int>(op));
    ExpectError(Bin(op, Str("a"), Int(1)), ERR_TYPE);
    ExpectError(Bin(op, Dbl(1.0), Str("a")), ERR_TYPE);
  }
}

TEST_F(ExpressionSemanticTest, RelationalOnUnitIsError6) {
  for (Operator op : kRelationalOps) {
    SCOPED_TRACE(static_cast<int>(op));
    ExpectError(Bin(op, Unit(), Unit()), ERR_TYPE);
  }
}

TEST_F(ExpressionSemanticTest, RelationalOperatorsCannotBeChained) {
  // (1 < 2) < 3 : the left side is Boolean, which is not a number
  for (Operator op : kRelationalOps) {
    SCOPED_TRACE(static_cast<int>(op));
    ExpectError(Bin(op, Bin(OP_LT, Int(1), Int(2)), Int(3)), ERR_TYPE);
    ExpectError(Bin(op, Int(1), Bin(OP_LT, Int(2), Int(3))), ERR_TYPE);
  }
}

TEST_F(ExpressionSemanticTest, RelationalOperandsMayBeArithmeticExpressions) {
  // (1 + 2) < (3.0 * 2)
  ExprNode* root = Bin(OP_LT, Bin(OP_ADD, Int(1), Int(2)), Bin(OP_MUL, Dbl(3.0), Int(2)));
  ExpectType(root, TYPE_BOOLEAN);
  // the Int on the left is converted to Double for the comparison
  EXPECT_EQ(root->data.kind_binary.left_operand->kind, KIND_INT_TO_DOUBLE);
}

// ---------------------------------------------------------------- equality (3)

TEST_F(ExpressionSemanticTest, EqualityOnSameTypesIsBoolean) {
  for (Operator op : kEqualityOps) {
    SCOPED_TRACE(static_cast<int>(op));
    ExpectType(Bin(op, Int(1), Int(2)), TYPE_BOOLEAN);
    ExpectType(Bin(op, Dbl(1.0), Dbl(2.0)), TYPE_BOOLEAN);
    ExpectType(Bin(op, Str("a"), Str("b")), TYPE_BOOLEAN);
  }
}

TEST_F(ExpressionSemanticTest, EqualityOnTwoNumbersOfDifferentTypesConvertsInt) {
  for (Operator op : kEqualityOps) {
    SCOPED_TRACE(static_cast<int>(op));

    ExprNode* int_left = Bin(op, Int(1), Dbl(1.0));
    ExpectType(int_left, TYPE_BOOLEAN);
    EXPECT_EQ(int_left->data.kind_binary.left_operand->kind, KIND_INT_TO_DOUBLE);

    ExprNode* int_right = Bin(op, Dbl(1.0), Int(1));
    ExpectType(int_right, TYPE_BOOLEAN);
    EXPECT_EQ(int_right->data.kind_binary.right_operand->kind, KIND_INT_TO_DOUBLE);
  }
}

TEST_F(ExpressionSemanticTest, EqualityOnDifferentNonNumericTypesIsError6) {
  for (Operator op : kEqualityOps) {
    SCOPED_TRACE(static_cast<int>(op));
    ExpectError(Bin(op, Str("1"), Int(1)), ERR_TYPE);
    ExpectError(Bin(op, Int(1), Str("1")), ERR_TYPE);
    ExpectError(Bin(op, Str("1"), Dbl(1.0)), ERR_TYPE);
    ExpectError(Bin(op, Unit(), Int(0)), ERR_TYPE);
  }
}

TEST_F(ExpressionSemanticTest, EqualityOnTwoUnitsIsBoolean) {
  // Unit is a type with exactly one value, so two values of the same type are comparable
  for (Operator op : kEqualityOps) {
    SCOPED_TRACE(static_cast<int>(op));
    ExpectType(Bin(op, Unit(), Unit()), TYPE_BOOLEAN);
  }
}

TEST_F(ExpressionSemanticTest, EqualityCannotBeChained) {
  // (1 == 1) == 1 and (1 < 2) == (2 < 3) : Boolean is only an internal type in the base
  for (Operator op : kEqualityOps) {
    SCOPED_TRACE(static_cast<int>(op));
    ExpectError(Bin(op, Bin(OP_EQ, Int(1), Int(1)), Int(1)), ERR_TYPE);
    ExpectError(Bin(op, Int(1), Bin(OP_EQ, Int(1), Int(1))), ERR_TYPE);
    ExpectError(Bin(op, Bin(OP_LT, Int(1), Int(2)), Bin(OP_LT, Int(2), Int(3))), ERR_TYPE);
  }
}

TEST_F(ExpressionSemanticTest, RelationalAndEqualityCannotBeMixedInAChain) {
  // (1 < 2) == 1  and  (1 == 2) < 1 : the inner comparison is Boolean, not a number
  ExpectError(Bin(OP_EQ, Bin(OP_LT, Int(1), Int(2)), Int(1)), ERR_TYPE);
  ExpectError(Bin(OP_LT, Bin(OP_EQ, Int(1), Int(2)), Int(1)), ERR_TYPE);
}

// ---------------------------------------------------------------- compound expressions

TEST_F(ExpressionSemanticTest, ResultTypeFollowsTheWholeTree) {
  // 1 + 2 * 3 -> Int
  ExpectType(Bin(OP_ADD, Int(1), Bin(OP_MUL, Int(2), Int(3))), TYPE_INT);
  // (1 + 2) * 3.0 -> Double
  ExpectType(Bin(OP_MUL, Bin(OP_ADD, Int(1), Int(2)), Dbl(3.0)), TYPE_DOUBLE);
  // 1 + 2 * 3.0 -> Double, 2 is converted, 1 is converted
  ExpectType(Bin(OP_ADD, Int(1), Bin(OP_MUL, Int(2), Dbl(3.0))), TYPE_DOUBLE);
}

TEST_F(ExpressionSemanticTest, InnerDoubleMakesOuterOperationDouble) {
  ExprNode* root = Bin(OP_ADD, Int(1), Bin(OP_MUL, Int(2), Dbl(3.0)));
  ExpectType(root, TYPE_DOUBLE);
  EXPECT_EQ(root->data.kind_binary.left_operand->kind, KIND_INT_TO_DOUBLE);
  ExprNode* inner = root->data.kind_binary.right_operand;
  EXPECT_EQ(inner->type, TYPE_DOUBLE);
  EXPECT_EQ(inner->data.kind_binary.left_operand->kind, KIND_INT_TO_DOUBLE);
}

TEST_F(ExpressionSemanticTest, VariablesInsideExpressions) {
  DefineVar("a", TYPE_INT);
  DefineVar("b", TYPE_DOUBLE);
  DefineVar("s", TYPE_STRING);

  ExpectType(Bin(OP_ADD, Var("a"), Var("a")), TYPE_INT);
  ExpectType(Bin(OP_ADD, Var("a"), Var("b")), TYPE_DOUBLE);
  ExpectType(Bin(OP_ADD, Var("s"), Str("!")), TYPE_STRING);
  ExpectType(Bin(OP_LT, Var("a"), Var("b")), TYPE_BOOLEAN);
  ExpectError(Bin(OP_ADD, Var("s"), Var("a")), ERR_TYPE);
}

TEST_F(ExpressionSemanticTest, TypeErrorDeepInsideATreeIsReported) {
  // 1 + (2 * "x")
  ExpectError(Bin(OP_ADD, Int(1), Bin(OP_MUL, Int(2), Str("x"))), ERR_TYPE);
}

TEST_F(ExpressionSemanticTest, UndefinedVariableInAnyOperandIsError3) {
  DefineVar("a", TYPE_INT);
  ExpectError(Bin(OP_ADD, Var("nothing"), Var("a")), ERR_UNDEF);
  ExpectError(Bin(OP_ADD, Var("a"), Var("nothing")), ERR_UNDEF);
  ExpectError(Bin(OP_LT, Int(1), Bin(OP_ADD, Var("a"), Var("nothing"))), ERR_UNDEF);
}

// ---------------------------------------------------------------- invalid arguments

TEST_F(ExpressionSemanticTest, NullExpressionIsInternalError) {
  EXPECT_EQ(expression_semantic(nullptr, table_), ERR_INTERNAL);
}

TEST_F(ExpressionSemanticTest, NullTableIsInternalError) {
  ExprNode* node = Int(1);
  roots_.push_back(node);
  EXPECT_EQ(expression_semantic(node, nullptr), ERR_INTERNAL);
}

}  // namespace