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
#include "expression_syntactic.h"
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
 
// checked in a separate process first, so an unexpected exit() does not end all the tests
#define ASSERT_VALID(code) \
  ASSERT_EXIT(parse_and_exit(code), ::testing::ExitedWithCode(ERR_OK), "")
 
// Valid programs
 
// the example program from section 2 of the specification
TEST(StatementSyntactic, FactorialFromSpecification) {
  const std::string code = PROLOG + R"IFJ(
def factorial(n: Int): Int =
  var result = 1
  var i: Int = n // uvedeni typu je nepovinne
  while i > 1 do
    result = result * i
    i = i - 1
  result // posledni vyraz v tele funkce urci navratovou hodnotu
 
@main def runFoo(): Unit =
  val n = readInt()
  val result = factorial(n)
  print(result)
  print("\n")
)IFJ";
  ASSERT_VALID(code);
 
  Program* program = nullptr;
  ASSERT_EQ(parse(code, &program), ERR_OK);
  ASSERT_EQ(program->function_count, 2);
 
  const FuncDef* factorial = program->functions[0];
  EXPECT_STREQ(factorial->name, "factorial");
  EXPECT_FALSE(factorial->is_main);
  EXPECT_EQ(factorial->return_type, TYPE_INT);
  EXPECT_EQ(factorial->body->statement_count, 4);
 
  const FuncDef* run = program->functions[1];
  EXPECT_STREQ(run->name, "runFoo");
  EXPECT_TRUE(run->is_main);
  EXPECT_EQ(run->return_type, TYPE_UNIT);
  EXPECT_EQ(run->body->statement_count, 4);
 
  ast_program_destroy(program);
}
 
TEST(StatementSyntactic, OneLineBodiesAndMainOnItsOwnLine) {
  const std::string code = PROLOG + R"IFJ(
def square(x: Int): Int = x * x
def squareOf(x: Int) = square(x)
 
@main
def run(): Unit =
  val a = squareOf(4)
  print(a)
)IFJ";
  ASSERT_VALID(code);
 
  Program* program = nullptr;
  ASSERT_EQ(parse(code, &program), ERR_OK);
  ASSERT_EQ(program->function_count, 3);
  EXPECT_EQ(program->functions[0]->body->statement_count, 1);
  EXPECT_EQ(program->functions[1]->body->statement_count, 1);
  EXPECT_EQ(program->functions[1]->return_type, TYPE_UNKNOWN);
  EXPECT_TRUE(program->functions[2]->is_main);
 
  ast_program_destroy(program);
}
 
TEST(StatementSyntactic, NestedBlocksSemicolonsAndReturn) {
  const std::string code = PROLOG + R"IFJ(
def sign(x: Int): Int =
  if x < 0 then
    return -1
  else
    if x == 0 then
      return 0
    else
      return 1
 
def nothing(): Unit =
  return
 
@main def run(): Unit =
  var i = 0; val limit: Int = 3
  while i < limit do
    val s = sign(i); print(s)
    i = i + 1
  if (i + 1) * 2 >= limit then
    nothing()
  else
    ()
)IFJ";
  ASSERT_VALID(code);
 
  Program* program = nullptr;
  ASSERT_EQ(parse(code, &program), ERR_OK);
  ASSERT_EQ(program->function_count, 3);
 
  const Block* body = program->functions[2]->body;
  ASSERT_EQ(body->statement_count, 4);
  EXPECT_EQ(body->statements[0]->kind, STMT_VAR_DEF);
  EXPECT_EQ(body->statements[1]->kind, STMT_VAR_DEF);
  EXPECT_EQ(body->statements[2]->kind, STMT_WHILE);
  EXPECT_EQ(body->statements[3]->kind, STMT_IF);
 
  ast_program_destroy(program);
}
 
// section 1.2: line ends inside brackets, trailing comma followed by a line end, comments
TEST(StatementSyntactic, MultiLineListsAndComments) {
  const std::string code = "// comment before the prolog\n" + PROLOG + R"IFJ(
/* block /* nested */ comment */
def join(
    a: String,
    b: String,
    ): String =
  a + b
 
@main def run(): Unit =
  val s: String = join(
    "ab",
    "cd",
    )
  print(s) // comment at the end
)IFJ";
  ASSERT_VALID(code);
 
  Program* program = nullptr;
  ASSERT_EQ(parse(code, &program), ERR_OK);
  ASSERT_EQ(program->function_count, 2);
 
  const Block* body = program->functions[1]->body;
  ASSERT_EQ(body->statement_count, 2);
  ASSERT_EQ(body->statements[0]->kind, STMT_VAR_DEF);
  const ExprNode* init = body->statements[0]->data.stmt_var_def.init;
  ASSERT_EQ(init->kind, KIND_CALL);
  ASSERT_EQ(init->data.kind_call.arg_list_count, 1);
  EXPECT_EQ(init->data.kind_call.arg_lists[0].argument_count, 2);
 
  ast_program_destroy(program);
}
 
// BOOLTHEN: else is optional
TEST(StatementSyntactic, IfWithoutElse) {
  const std::string code = PROLOG + R"IFJ(
@main def run(): Unit =
  val x = 1
  if x < 5 then
    print(x)
  print(x)
)IFJ";
  ASSERT_VALID(code);
 
  Program* program = nullptr;
  ASSERT_EQ(parse(code, &program), ERR_OK);
  ASSERT_EQ(program->function_count, 1);
  EXPECT_EQ(program->functions[0]->body->statement_count, 3);
 
  ast_program_destroy(program);
}
 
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

TEST(Debug, ExpressionCall) {
  for (const char* src : {"1\n", "f(1)\n", "f()\n"}) {
    std::string code = src;
    scanner_reset();
    FILE* in = fmemopen(&code[0], code.size(), "r");
    ExprNode* e = nullptr;
    ErrorCode r = expression_syntactic(in, &e);
    std::fclose(in);
    std::printf("%-8s -> %d\n", src, static_cast<int>(r));
  }
}
 