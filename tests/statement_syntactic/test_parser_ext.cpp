/**
 * IFJ26
 * @file test_parser_ext.cpp
 *
 * @brief GoogleTest tests of the LL parser llparser_parse() for the extensions
 *        FUNEXP, PARAMLISTS and BOOLTHEN. The expected results follow the IFJ26 specification.
 */
#include <gtest/gtest.h>
 
#include <cstdio>  // fmemopen
#include <cstdlib>
#include <string>
 
extern "C" {
#include "statement_syntactic.h"
}
 
extern "C" void scanner_reset(void);  // resets the static state of the scanner between the tests
 
namespace {
 
const std::string PROLOG = "import ifj26.*\n";
 
ErrorCode parse(std::string code, Program** program) {
  scanner_reset();
  FILE* input = fmemopen(&code[0], code.size(), "r");
  if (input == nullptr) {
    return ERR_INTERNAL;
  }
  ErrorCode result = llparser_parse(input, program);
  std::fclose(input);
  return result;
}
 
// the scanner may call exit() itself, so every program runs in a death test
void parse_and_exit(const std::string& code) {
  Program* program = nullptr;
  ErrorCode result = parse(code, &program);
  ast_program_destroy(program);
  std::exit(result);
}
 
}  // namespace
 
#define EXPECT_SYNTAX_ERROR(code) \
  EXPECT_EXIT(parse_and_exit(code), ::testing::ExitedWithCode(ERR_SYNTAX), "")
 
#define ASSERT_VALID(code) \
  ASSERT_EXIT(parse_and_exit(code), ::testing::ExitedWithCode(ERR_OK), "")
 
// FUNEXP
 
TEST(ParserFunexp, NestedCallsInExpressions) {
  ASSERT_VALID(PROLOG + R"IFJ(
def factorial(n: Int): Int =
  var result = 1
  var i = n
  while i > 1 do
    result = result * i
    i = i - 1
  result
 
@main def main(): Unit =
  val result = 2 * factorial(readInt() + 1)
  print(toStr(result + strLength(subStr("abcd", 1, 3))))
)IFJ");
}
 
TEST(ParserFunexp, CallInAllPositions) {
  ASSERT_VALID(PROLOG + R"IFJ(
def twice(x: Int): Int = x * 2
 
@main def main(): Unit =
  var a = twice(3)
  a = twice(a + 1)
  print(toStr(twice(twice(a))))
  while twice(a) < 100 do
    a = a + 1
  twice(a)
)IFJ");
}
 
// a missing ')' would continue on the next line, so the error is a missing comma instead
TEST(ParserFunexp, MissingCommaIsSyntaxError) {
  EXPECT_SYNTAX_ERROR(PROLOG + R"IFJ(
def f(a: Int, b: Int): Int = a
 
@main def main(): Unit =
  val x = f(1 2)
  print(x)
)IFJ");
}
 
// PARAMLISTS
 
TEST(ParserParamlists, NoParameterList) {
  ASSERT_VALID(PROLOG + R"IFJ(
def answer: Int = 42
def answerWithParens(): Int = 42
 
@main def main(): Unit =
  val x = answer
  val y = answerWithParens()
  print(x + y)
)IFJ");
}
 
TEST(ParserParamlists, MultipleParameterLists) {
  ASSERT_VALID(PROLOG + R"IFJ(
def add(a: Int)(b: Int)(c: Int): Int = a + b + c
def offset()(value: Int): Int = value + 1
 
@main def main(): Unit =
  val sum = add(1)(2)(3)
  val result = offset()(sum)
  print(result)
)IFJ");
}
 
TEST(ParserParamlists, MissingRightParenIsSyntaxError) {
  EXPECT_SYNTAX_ERROR(PROLOG + "def f(a: Int (b: Int): Int = a\n");
}
 
// BOOLTHEN
 
TEST(ParserBoolthen, BooleanOperatorsIfWithoutElseAndElseIf) {
  ASSERT_VALID(PROLOG + R"IFJ(
def isPositive(x: Int): Boolean = x > 0
 
@main def main(): Unit =
  val a: Boolean = true
  var b = !a || false
  b = a && (1 < 2)
  if b then
    print("yes")
  if isPositive(1) && !b then
    print("a")
  else if b == a then
    print("b")
  else
    print("c")
  while a && b do
    b = false
)IFJ");
}
 
TEST(ParserBoolthen, ElseIfWithoutThenIsSyntaxError) {
  EXPECT_SYNTAX_ERROR(PROLOG + R"IFJ(
@main def main(): Unit =
  val x = 1
  if x < 0 then
    print("a")
  else if x == 0
    print("b")
)IFJ");
}
 