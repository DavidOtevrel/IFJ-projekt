/**
 * IFJ26
 * @file test_core.cpp
 *
 * @brief GoogleTest tests of the LL parser llparser_parse() (basic assignment and BOOLTHEN).
 *        The expected results follow the IFJ26 specification.
 *
 */
#include <gtest/gtest.h>
 
#include <cstdio>  // fmemopen
#include <cstdlib>
#include <string>
extern "C" {
#include "statement_syntactic.h"
}
 
extern "C" void scanner_reset(void);  // resets the static state of the scanner between the tests
 
// Helpers
 
namespace {
 
const std::string PROLOG = "import ifj26.*\n";
 
/** @brief parses the source code, the caller frees the program with ast_program_destroy() */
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
 
/**
 * @brief ends the process with the result of the parser
 *
 * The error may be returned by the parser or the scanner may call exit() itself, a death test
 * checks the exit code in both cases.
 */
void parse_and_exit(const std::string& code) {
  Program* program = nullptr;
  ErrorCode result = parse(code, &program);
  ast_program_destroy(program);
  std::exit(result);
}
 
}  // namespace
 
#define EXPECT_SYNTAX_ERROR(code) \
  EXPECT_EXIT(parse_and_exit(code), ::testing::ExitedWithCode(ERR_SYNTAX), "")
 
// Syntax errors
 
TEST(StatementSyntactic, MissingProlog) {
  EXPECT_SYNTAX_ERROR("@main def run(): Unit =\n  ()\n");
}
 
// only function definitions may follow the prolog
TEST(StatementSyntactic, ReturnOutsideFunction) {
  EXPECT_SYNTAX_ERROR(PROLOG + "return\n");
  EXPECT_SYNTAX_ERROR(PROLOG + "@main def run(): Unit =\n  ()\nreturn 1\n");
}
 
TEST(StatementSyntactic, VariableWithoutInitialization) {
  EXPECT_SYNTAX_ERROR(PROLOG + "@main def run(): Unit =\n  val x: Int\n");
  EXPECT_SYNTAX_ERROR(PROLOG + "@main def run(): Unit =\n  var x\n");
}
 
// a block cannot be empty and it must be indented more than its header
TEST(StatementSyntactic, MissingIndentedBlock) {
  EXPECT_SYNTAX_ERROR(PROLOG + "def f(): Unit =\n@main def run(): Unit =\n  ()\n");
  EXPECT_SYNTAX_ERROR(PROLOG + "@main def run(): Unit =\n  while 1 < 2 do\n  print(1)\n");
}