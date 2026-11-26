/**
 * IFJ26
 * @file test_expressions.cpp
 * @brief GoogleTest unit tests for expression code generation.
 *
 * AI-generated (ChatGPT, GPT-6.2).
 * Prompt: "Napiš prosím GoogleTests testující expression část codegenu. Testy budou kontrolovat správné chování a generování očekávaných IFJcode26 instrukcí všech výrazů a operátorů, použitých ve funkci codegen_generate_expression() v codegen.c."
 */
#include <gtest/gtest.h>

#include <cstdio>
#include <regex>
#include <string>

extern "C" {
#include "ast.h"
#include "codegen.h"
#include "symtable.h"
}

namespace {
// Stack-allocated AST nodes: no ownership transfer or AST destruction needed.
ExprNode integer(long long value) {
  ExprNode n{};
  n.kind = KIND_INT;
  n.type = TYPE_INT;
  n.data.kind_int.value = value;
  return n;
}

ExprNode real(double value) {
  ExprNode n{};
  n.kind = KIND_DOUBLE;
  n.type = TYPE_DOUBLE;
  n.data.kind_double.value = value;
  return n;
}

ExprNode boolean(bool value) {
  ExprNode n{};
  n.kind = KIND_BOOL;
  n.type = TYPE_BOOLEAN;
  n.data.kind_bool.truth_value = value;
  return n;
}

ExprNode string_node(char* value) {
  ExprNode n{};
  n.kind = KIND_STRING;
  n.type = TYPE_STRING;
  n.data.kind_string.string_start = value;
  return n;
}

ExprNode unit() {
  ExprNode n{};
  n.kind = KIND_UNIT;
  n.type = TYPE_UNIT;
  return n;
}

ExprNode unary(Operator op, DataType type, ExprNode& operand) {
  ExprNode n{};
  n.kind = KIND_UNARY;
  n.type = type;
  n.data.kind_unary = {op, &operand};
  return n;
}

ExprNode binary(Operator op, DataType type, ExprNode& left, ExprNode& right) {
  ExprNode n{};
  n.kind = KIND_BINARY;
  n.type = type;
  n.data.kind_binary = {op, &left, &right};
  return n;
}

ExprNode call(Symbol& symbol, DataType type, ArgList* lists, int count) {
  ExprNode n{};
  n.kind = KIND_CALL;
  n.type = type;
  n.data.kind_call.sym = &symbol;
  n.data.kind_call.arg_lists = lists;
  n.data.kind_call.arg_list_count = count;
  return n;
}

std::string generate(ExprNode& node) {
  testing::internal::CaptureStdout();
  codegen_generate_expression(&node);
  std::fflush(stdout);
  return testing::internal::GetCapturedStdout();
}

// Match a complete output; backreferences check that jumps target the same ID.
// Never assume label_counter starts at zero: it persists between tests.
void expect_pattern(ExprNode& node, const std::string& pattern) {
  const auto output = generate(node);
  EXPECT_TRUE(std::regex_match(output, std::regex(pattern))) << output;
}

TEST(CodegenExpressions, IntegerLiterals) {
  for (long long value : {0LL, 42LL, -42LL, -2147483648LL, 2147483647LL}) {
    auto n = integer(value);
    EXPECT_EQ("PUSHS int@" + std::to_string(value) + "\n", generate(n));
  }
}

TEST(CodegenExpressions, DoubleLiterals) {
  auto a = real(1.5), b = real(-2.0), c = real(0.0);
  EXPECT_EQ("PUSHS float@0x1.8p+0\n", generate(a));
  EXPECT_EQ("PUSHS float@-0x1p+1\n", generate(b));
  EXPECT_EQ("PUSHS float@0x0p+0\n", generate(c));
}

TEST(CodegenExpressions, StringLiteralsAndEscapes) {
  char empty[] = "", plain[] = "Hello", escaped[] = "a b#\\\n\t\r";
  auto a = string_node(empty), b = string_node(plain), c = string_node(escaped);
  EXPECT_EQ("PUSHS string@\n", generate(a));
  EXPECT_EQ("PUSHS string@Hello\n", generate(b));
  EXPECT_EQ("PUSHS string@a\\032b\\035\\092\\010\\009\\013\n", generate(c));
}

TEST(CodegenExpressions, BooleanAndUnitLiterals) {
  auto a = boolean(true), b = boolean(false), c = unit();
  EXPECT_EQ("PUSHS bool@true\n", generate(a));
  EXPECT_EQ("PUSHS bool@false\n", generate(b));
  EXPECT_EQ("PUSHS nil@nil\n", generate(c));
}

TEST(CodegenExpressions, VariableUsesUniqueId) {
  char name[] = "x";
  Symbol sym{};
  sym.name = name;
  sym.kind = SYM_VAR;
  sym.data.var.type = TYPE_INT;
  sym.data.var.unique_id = 7;
  ExprNode n{};
  n.kind = KIND_VARIABLE;
  n.type = TYPE_INT;
  n.data.kind_variable.sym = &sym;
  EXPECT_EQ("PUSHS LF@x$7\n", generate(n));
  sym.data.var.unique_id = 8;
  EXPECT_EQ("PUSHS LF@x$8\n", generate(n));
}

TEST(CodegenExpressions, IntToDouble) {
  auto value = integer(5);
  ExprNode n{};
  n.kind = KIND_INT_TO_DOUBLE;
  n.type = TYPE_DOUBLE;
  n.data.kind_int_to_double.integer = &value;
  EXPECT_EQ("PUSHS int@5\nINT2FLOATS\n", generate(n));
}

TEST(CodegenExpressions, UnaryOperators) {
  auto a = integer(5), b = real(1.5), c = boolean(true);
  auto neg_int = unary(OP_NEG, TYPE_INT, a);
  auto neg_double = unary(OP_NEG, TYPE_DOUBLE, b);
  auto not_bool = unary(OP_NOT, TYPE_BOOLEAN, c);
  EXPECT_EQ("PUSHS int@0\nPUSHS int@5\nSUBS\n", generate(neg_int));
  EXPECT_EQ("PUSHS float@0x0p+0\nPUSHS float@0x1.8p+0\nSUBS\n", generate(neg_double));
  EXPECT_EQ("PUSHS bool@true\nNOTS\n", generate(not_bool));
}

TEST(CodegenExpressions, IntegerArithmetic) {
  auto a = integer(8), b = integer(2);
  const struct { Operator op; const char* instructions; } cases[] = {
      {OP_ADD, "ADDS\n"}, {OP_SUB, "SUBS\n"}, {OP_MUL, "MULS\n"}, {OP_DIV, "IDIVS\n"}};
  for (const auto& c : cases) {
    SCOPED_TRACE(c.instructions);
    auto n = binary(c.op, TYPE_INT, a, b);
    EXPECT_EQ(std::string("PUSHS int@8\nPUSHS int@2\n") + c.instructions, generate(n));
  }
}

TEST(CodegenExpressions, DoubleArithmetic) {
  auto a = real(4.0), b = real(2.0);
  const struct { Operator op; const char* instructions; } cases[] = {
      {OP_ADD, "ADDS\n"}, {OP_SUB, "SUBS\n"}, {OP_MUL, "MULS\n"}, {OP_DIV, "DIVS\n"}};
  for (const auto& c : cases) {
    SCOPED_TRACE(c.instructions);
    auto n = binary(c.op, TYPE_DOUBLE, a, b);
    EXPECT_EQ(std::string("PUSHS float@0x1p+2\nPUSHS float@0x1p+1\n") + c.instructions, generate(n));
  }
}

TEST(CodegenExpressions, Comparisons) {
  auto a = integer(2), b = integer(3);
  const struct { Operator op; const char* instructions; } cases[] = {
      {OP_LT, "LTS\n"}, {OP_LE, "GTS\nNOTS\n"}, {OP_GT, "GTS\n"},
      {OP_GE, "LTS\nNOTS\n"}, {OP_EQ, "EQS\n"}, {OP_NE, "EQS\nNOTS\n"}};
  for (const auto& c : cases) {
    SCOPED_TRACE(c.instructions);
    auto n = binary(c.op, TYPE_BOOLEAN, a, b);
    EXPECT_EQ(std::string("PUSHS int@2\nPUSHS int@3\n") + c.instructions, generate(n));
  }
}

TEST(CodegenExpressions, NestedArithmetic) {
  auto a = integer(2), b = integer(3), c = integer(4);
  auto sum = binary(OP_ADD, TYPE_INT, a, b);
  auto product = binary(OP_MUL, TYPE_INT, sum, c);
  EXPECT_EQ("PUSHS int@2\nPUSHS int@3\nADDS\nPUSHS int@4\nMULS\n", generate(product));
}

const char* concat_instructions =
    "POPS GF@concat_right\nPOPS GF@concat_left\n"
    "CONCAT GF@concat_result GF@concat_left GF@concat_right\nPUSHS GF@concat_result\n";

TEST(CodegenExpressions, StringConcatenation) {
  char left[] = "Hello ", right[] = "world";
  auto a = string_node(left), b = string_node(right);
  auto n = binary(OP_ADD, TYPE_STRING, a, b);
  EXPECT_EQ(std::string("PUSHS string@Hello\\032\nPUSHS string@world\n") + concat_instructions, generate(n));
}

TEST(CodegenExpressions, ShortCircuitAnd) {
  auto a = boolean(false), b = boolean(true);
  auto n = binary(OP_AND, TYPE_BOOLEAN, a, b);
  expect_pattern(n, "PUSHS bool@false\nPUSHS bool@false\nJUMPIFEQS and_false_([0-9]+)\n"
                    "PUSHS bool@true\nJUMP and_end_\\1\nLABEL and_false_\\1\n"
                    "PUSHS bool@false\nLABEL and_end_\\1\n");
}

TEST(CodegenExpressions, ShortCircuitOr) {
  auto a = boolean(true), b = boolean(false);
  auto n = binary(OP_OR, TYPE_BOOLEAN, a, b);
  expect_pattern(n, "PUSHS bool@true\nPUSHS bool@true\nJUMPIFEQS or_true_([0-9]+)\n"
                    "PUSHS bool@false\nJUMP or_end_\\1\nLABEL or_true_\\1\n"
                    "PUSHS bool@true\nLABEL or_end_\\1\n");
}

TEST(CodegenExpressions, ConditionalExpression) {
  auto cond = boolean(true), a = integer(1), b = integer(2);
  ExprNode n{};
  n.kind = KIND_IF;
  n.type = TYPE_INT;
  n.data.kind_if = {&cond, &a, &b};
  expect_pattern(n, "PUSHS bool@true\nPUSHS bool@false\nJUMPIFEQS else_([0-9]+)\n"
                    "PUSHS int@1\nJUMP end_if_\\1\nLABEL else_\\1\n"
                    "PUSHS int@2\nLABEL end_if_\\1\n");
  EXPECT_NE(generate(n), generate(n)); // Separate expressions need distinct labels.
}

TEST(CodegenExpressions, FunctionCallArgumentOrder) {
  char label[] = "test_function";
  Symbol sym{};
  sym.kind = SYM_FUNC;
  sym.data.func.builtin = BI_NONE;
  sym.data.func.label = label;
  auto a = integer(1), b = integer(2), c = integer(3);
  ExprNode* first[] = {&a, &b};
  ExprNode* second[] = {&c};
  ArgList lists[] = {{first, 2}, {second, 1}};
  auto n = call(sym, TYPE_INT, lists, 2);
  EXPECT_EQ("PUSHS int@1\nPUSHS int@2\nPUSHS int@3\nCALL test_function\n", generate(n));
  auto no_args = call(sym, TYPE_INT, nullptr, 0);
  EXPECT_EQ("CALL test_function\n", generate(no_args));
}

TEST(CodegenExpressions, BuiltinDispatch) {
  Symbol sym{};
  sym.kind = SYM_FUNC;
  sym.data.func.builtin = BI_STRLENGTH;
  char value[] = "abc";
  auto a = string_node(value);
  ExprNode* args[] = {&a};
  ArgList list{args, 1};
  auto n = call(sym, TYPE_INT, &list, 1);
  EXPECT_EQ("PUSHS string@abc\nPOPS GF@builtin_tmp\nSTRLEN GF@builtin_tmp GF@builtin_tmp\n"
            "PUSHS GF@builtin_tmp\n", generate(n));
}

TEST(CodegenExpressions, InterpolationEmptyAndMixedTypes) {
  ExprNode n{};
  n.kind = KIND_INTERP_STRING;
  n.type = TYPE_STRING;
  EXPECT_EQ("PUSHS string@\n", generate(n));
  char text[] = "value=";
  auto a = string_node(text), b = integer(7), c = real(1.5), d = unit();
  ExprNode* parts[] = {&a, &b, &c, &d};
  n.data.kind_interp_string = {parts, 4};
  EXPECT_EQ(std::string("PUSHS string@value=\nPUSHS int@7\nINT2STRS\n") + concat_instructions +
            "PUSHS float@0x1.8p+0\nFLOAT2STRS\n" + concat_instructions +
            "PUSHS nil@nil\nPOPS GF@discard\nPUSHS string@()\n" + concat_instructions, generate(n));
}

TEST(CodegenExpressions, BooleanInterpolation) {
  auto a = boolean(true);
  ExprNode* parts[] = {&a};
  ExprNode n{};
  n.kind = KIND_INTERP_STRING;
  n.type = TYPE_STRING;
  n.data.kind_interp_string = {parts, 1};
  expect_pattern(n, "PUSHS bool@true\nPUSHS bool@true\nJUMPIFEQS true_value_([0-9]+)\n"
                    "PUSHS string@false\nJUMP end_\\1\nLABEL true_value_\\1\n"
                    "PUSHS string@true\nLABEL end_\\1\n");
}

TEST(CodegenExpressionsDeathTest, InvalidNodes) {
  EXPECT_EXIT(codegen_generate_expression(nullptr), testing::ExitedWithCode(ERR_INTERNAL), "Codegen error:");
  ExprNode n{};
  n.kind = KIND_MEMBER; // Not implemented by the current code generator.
  EXPECT_EXIT(codegen_generate_expression(&n), testing::ExitedWithCode(ERR_INTERNAL), "Codegen error:");
  n.kind = KIND_VARIABLE;
  n.data.kind_variable.sym = nullptr;
  EXPECT_EXIT(codegen_generate_expression(&n), testing::ExitedWithCode(ERR_INTERNAL), "Codegen error:");
  n.kind = KIND_CALL;
  n.data.kind_call.sym = nullptr;
  EXPECT_EXIT(codegen_generate_expression(&n), testing::ExitedWithCode(ERR_INTERNAL), "Codegen error:");
  Symbol sym{};
  sym.kind = SYM_VAR;
  n.data.kind_call.sym = &sym;
  EXPECT_EXIT(codegen_generate_expression(&n), testing::ExitedWithCode(ERR_INTERNAL), "Codegen error:");
}

TEST(CodegenExpressionsDeathTest, InvalidOperatorsAndTypes) {
  auto a = integer(1), b = integer(2);
  auto bad_unary = unary(OP_ADD, TYPE_INT, a);
  auto bad_binary = binary(OP_NEG, TYPE_INT, a, b);
  auto bad_negation = unary(OP_NEG, TYPE_STRING, a);
  auto bad_addition = binary(OP_ADD, TYPE_UNIT, a, b);
  auto bad_division = binary(OP_DIV, TYPE_STRING, a, b);
  EXPECT_EXIT(codegen_generate_expression(&bad_unary), testing::ExitedWithCode(ERR_INTERNAL), "Codegen error:");
  EXPECT_EXIT(codegen_generate_expression(&bad_binary), testing::ExitedWithCode(ERR_INTERNAL), "Codegen error:");
  EXPECT_EXIT(codegen_generate_expression(&bad_negation), testing::ExitedWithCode(ERR_INTERNAL), "Codegen error:");
  EXPECT_EXIT(codegen_generate_expression(&bad_addition), testing::ExitedWithCode(ERR_INTERNAL), "Codegen error:");
  EXPECT_EXIT(codegen_generate_expression(&bad_division), testing::ExitedWithCode(ERR_INTERNAL), "Codegen error:");
}
} // namespace
