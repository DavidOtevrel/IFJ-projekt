/**
 * IFJ26
 * @file test_builtins.cpp
 * @brief GoogleTest unit tests for built-in function code generation.
 *
 * AI-generated (ChatGPT, GPT-6.2).
 * Prompt: "Napiš prosím GoogleTests testující část codegenu generující vestavěné funkce. Testy budou kontrolovat správné chování a generování očekávaných IFJcode26 instrukcí všech vestavěných funkcí, implementovaných ve funkci codegen_generate_builtin() v codegen.c."
 */
#include <gtest/gtest.h>
#include <cstdio>
#include <initializer_list>
#include <regex>
#include <string>
#include <vector>

extern "C" {
#include "ast.h"
#include "codegen.h"
#include "symtable.h"
}

namespace {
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
ExprNode boolean(bool value) {
  ExprNode n{};
  n.kind = KIND_BOOL;
  n.type = TYPE_BOOLEAN;
  n.data.kind_bool.truth_value = value;
  return n;
}

// All nodes and symbols remain alive throughout generation.
std::string generate(BuiltinId builtin, DataType type,
                     std::initializer_list<ExprNode*> arguments = {}) {
  Symbol sym{};
  sym.kind = SYM_FUNC;
  sym.data.func.builtin = builtin;
  std::vector<ExprNode*> args(arguments);
  ArgList list{args.data(), static_cast<int>(args.size())};
  ExprNode call{};
  call.kind = KIND_CALL;
  call.type = type;
  call.data.kind_call.sym = &sym;
  call.data.kind_call.arg_lists = &list;
  call.data.kind_call.arg_list_count = 1;
  testing::internal::CaptureStdout();
  codegen_generate_expression(&call);
  std::fflush(stdout);
  return testing::internal::GetCapturedStdout();
}

// Match the complete instruction sequence, including consistent label IDs.
void expect_pattern(const std::string& output, const std::string& pattern) {
  EXPECT_TRUE(std::regex_match(output, std::regex(pattern))) << output;
}

TEST(CodegenBuiltins, PrintValues) {
  char text[] = "hello";
  auto a = integer(42), b = real(1.5), c = string_node(text);
  const std::string suffix = "POPS GF@builtin_tmp\nWRITE GF@builtin_tmp\nPUSHS nil@nil\n";
  EXPECT_EQ("PUSHS int@42\n" + suffix, generate(BI_PRINT, TYPE_UNIT, {&a}));
  EXPECT_EQ("PUSHS float@0x1.8p+0\n" + suffix, generate(BI_PRINT, TYPE_UNIT, {&b}));
  EXPECT_EQ("PUSHS string@hello\n" + suffix, generate(BI_PRINT, TYPE_UNIT, {&c}));
}
TEST(CodegenBuiltins, PrintUnit) {
  auto a = unit();
  EXPECT_EQ("PUSHS nil@nil\nPOPS GF@builtin_tmp\nWRITE string@()\nPUSHS nil@nil\n",
            generate(BI_PRINT, TYPE_UNIT, {&a}));
}
TEST(CodegenBuiltins, ReadLine) {
  EXPECT_EQ("READ GF@builtin_tmp string\nPUSHS GF@builtin_tmp\n", generate(BI_READLINE, TYPE_STRING));
}
TEST(CodegenBuiltins, ReadIntChecksNilAndInt32Bounds) {
  expect_pattern(generate(BI_READINT, TYPE_INT),
    "READ GF@builtin_tmp int\n"
    "PUSHS GF@builtin_tmp\nPUSHS nil@nil\nJUMPIFEQS readint_invalid_([0-9]+)\n"
    "PUSHS GF@builtin_tmp\nPUSHS int@-2147483648\nLTS\nPUSHS bool@true\nJUMPIFEQS readint_invalid_\\1\n"
    "PUSHS GF@builtin_tmp\nPUSHS int@2147483647\nGTS\nPUSHS bool@true\nJUMPIFEQS readint_invalid_\\1\n"
    "PUSHS GF@builtin_tmp\nJUMP end_\\1\nLABEL readint_invalid_\\1\nPUSHS int@0\nLABEL end_\\1\n");
}
TEST(CodegenBuiltins, ReadDoubleChecksNil) {
  expect_pattern(generate(BI_READDOUBLE, TYPE_DOUBLE),
    "READ GF@builtin_tmp float\nPUSHS GF@builtin_tmp\nPUSHS nil@nil\n"
    "JUMPIFEQS is_nil_([0-9]+)\nPUSHS GF@builtin_tmp\nJUMP end_\\1\n"
    "LABEL is_nil_\\1\nPUSHS float@0x0p\\+0\nLABEL end_\\1\n");
}
TEST(CodegenBuiltins, ToStrInt) {
  auto a = integer(-42);
  EXPECT_EQ("PUSHS int@-42\nINT2STRS\n", generate(BI_TOSTR, TYPE_STRING, {&a}));
}
TEST(CodegenBuiltins, ToStrDouble) {
  auto a = real(1.5);
  EXPECT_EQ("PUSHS float@0x1.8p+0\nFLOAT2STRS\n", generate(BI_TOSTR, TYPE_STRING, {&a}));
}
TEST(CodegenBuiltins, ToStrString) {
  char text[] = "abc", empty[] = "";
  auto a = string_node(text), b = string_node(empty);
  EXPECT_EQ("PUSHS string@abc\n", generate(BI_TOSTR, TYPE_STRING, {&a}));
  EXPECT_EQ("PUSHS string@\n", generate(BI_TOSTR, TYPE_STRING, {&b}));
}
TEST(CodegenBuiltins, ToStrUnit) {
  auto a = unit();
  EXPECT_EQ("PUSHS nil@nil\nPOPS GF@discard\nPUSHS string@()\n", generate(BI_TOSTR, TYPE_STRING, {&a}));
}
TEST(CodegenBuiltins, ToInt) {
  auto a = real(1.5), b = real(-1.5);
  EXPECT_EQ("PUSHS float@0x1.8p+0\nFLOAT2INTS\n", generate(BI_TOINT, TYPE_INT, {&a}));
  EXPECT_EQ("PUSHS float@-0x1.8p+0\nFLOAT2INTS\n", generate(BI_TOINT, TYPE_INT, {&b}));
}
TEST(CodegenBuiltins, StrLength) {
  char text[] = "abc", empty[] = "";
  auto a = string_node(text), b = string_node(empty);
  const std::string suffix = "POPS GF@builtin_tmp\nSTRLEN GF@builtin_tmp GF@builtin_tmp\nPUSHS GF@builtin_tmp\n";
  EXPECT_EQ("PUSHS string@abc\n" + suffix, generate(BI_STRLENGTH, TYPE_INT, {&a}));
  EXPECT_EQ("PUSHS string@\n" + suffix, generate(BI_STRLENGTH, TYPE_INT, {&b}));
}
TEST(CodegenBuiltins, SubStrChecksBoundsAndBuildsResult) {
  char text[] = "abcde";
  auto a = string_node(text), b = integer(1), c = integer(4);
  expect_pattern(generate(BI_SUBSTR, TYPE_STRING, {&a, &b, &c}),
    "PUSHS string@abcde\nPUSHS int@1\nPUSHS int@4\n"
    "POPS GF@builtin_end\nPOPS GF@builtin_start\nPOPS GF@builtin_string\n"
    "PUSHS GF@builtin_start\nPUSHS int@0\nLTS\nPUSHS bool@true\nJUMPIFEQS substr_invalid_([0-9]+)\n"
    "PUSHS GF@builtin_end\nPUSHS int@0\nLTS\nPUSHS bool@true\nJUMPIFEQS substr_invalid_\\1\n"
    "PUSHS GF@builtin_start\nPUSHS GF@builtin_end\nGTS\nPUSHS bool@true\nJUMPIFEQS substr_invalid_\\1\n"
    "PUSHS GF@builtin_start\nSTRLEN GF@builtin_length GF@builtin_string\nPUSHS GF@builtin_length\nLTS\nPUSHS bool@false\nJUMPIFEQS substr_invalid_\\1\n"
    "PUSHS GF@builtin_end\nPUSHS GF@builtin_length\nGTS\nPUSHS bool@true\nJUMPIFEQS substr_invalid_\\1\n"
    "MOVE GF@builtin_result string@\nLABEL substr_loop_\\1\n"
    "PUSHS GF@builtin_start\nPUSHS GF@builtin_end\nJUMPIFEQS substr_done_\\1\n"
    "GETCHAR GF@builtin_tmp GF@builtin_string GF@builtin_start\n"
    "CONCAT GF@builtin_result GF@builtin_result GF@builtin_tmp\n"
    "ADD GF@builtin_start GF@builtin_start int@1\nJUMP substr_loop_\\1\n"
    "LABEL substr_invalid_\\1\nEXIT int@40\nLABEL substr_done_\\1\nPUSHS GF@builtin_result\n");
}
TEST(CodegenBuiltins, OrdChecksBoundsAndReturnsCode) {
  char text[] = "abc";
  auto a = string_node(text), b = integer(1);
  expect_pattern(generate(BI_ORD, TYPE_INT, {&a, &b}),
    "PUSHS string@abc\nPUSHS int@1\nPOPS GF@builtin_index\nPOPS GF@builtin_string\n"
    "STRLEN GF@builtin_length GF@builtin_string\n"
    "PUSHS GF@builtin_length\nPUSHS int@0\nJUMPIFEQS ord_invalid_([0-9]+)\n"
    "PUSHS GF@builtin_index\nPUSHS int@0\nLTS\nPUSHS bool@true\nJUMPIFEQS ord_invalid_\\1\n"
    "PUSHS GF@builtin_index\nPUSHS GF@builtin_length\nLTS\nPUSHS bool@false\nJUMPIFEQS ord_invalid_\\1\n"
    "STRI2INT GF@builtin_tmp GF@builtin_string GF@builtin_index\nPUSHS GF@builtin_tmp\n"
    "JUMP ord_end_\\1\nLABEL ord_invalid_\\1\nPUSHS int@-1\nLABEL ord_end_\\1\n");
}
TEST(CodegenBuiltins, Chr) {
  for (long long value : {0LL, 65LL, 127LL}) {
    auto a = integer(value);
    EXPECT_EQ("PUSHS int@" + std::to_string(value) + "\nINT2CHARS\n", generate(BI_CHR, TYPE_STRING, {&a}));
  }
}
// AI-generated (ChatGPT, GPT-6.2).
// Prompt: "Do codegenu jsem přidala podporu rozšíření BOOLTHEN. Napiš prosím místo UnsupportedToStrType a UnsupportedBuiltin nové testy do souboru test_builtins.cpp, které budou testovat chování toStr a readBoolean."
TEST(CodegenBuiltins, ToStrBoolean) {
  for (bool value : {true, false}) {
    auto a = boolean(value);
    const std::string prefix = value ? "PUSHS bool@true\n" : "PUSHS bool@false\n";
    expect_pattern(generate(BI_TOSTR, TYPE_STRING, {&a}),
      prefix +
      "PUSHS bool@true\nJUMPIFEQS true_value_([0-9]+)\n"
      "PUSHS string@false\nJUMP end_\\1\n"
      "LABEL true_value_\\1\nPUSHS string@true\nLABEL end_\\1\n");
  }
}
TEST(CodegenBuiltins, ReadBoolean) {
  EXPECT_EQ("READ GF@builtin_tmp bool\nPUSHS GF@builtin_tmp\n",
    generate(BI_READBOOLEAN, TYPE_BOOLEAN));
}
}  // namespace
