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
 
// FUNEXP
 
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
 
TEST(ParserParamlists, MissingRightParenIsSyntaxError) {
  EXPECT_SYNTAX_ERROR(PROLOG + "def f(a: Int (b: Int): Int = a\n");
}
 
// BOOLTHEN
 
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