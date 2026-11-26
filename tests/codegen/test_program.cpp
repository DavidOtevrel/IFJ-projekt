/**
 * IFJ26
 * @file test_program.cpp
 * @brief GoogleTest unit tests for program code generation.
 *
 * AI-generated (ChatGPT, GPT-6.2).
 * Prompt: "Napiš prosím GoogleTests testující část codegenu generující program. Testy budou kontrolovat správné chování a generování očekávaných IFJcode26 instrukcí při generování programu. Testuj části funkce codegen_generate_program() v codegen.c (hlavička, globální proměnné, main, ostatní funkce)."
 */
#include <gtest/gtest.h>

#include <cstdio>
#include <string>

extern "C" {
#include "ast.h"
#include "codegen.h"
#include "error.h"
#include "symtable.h"
}

namespace {
// Borrowed AST nodes and symbols; no AST ownership transfer.
struct TestFunction {
  Symbol symbol{};
  Block body{};
  FuncDef function{};

  TestFunction(char* name, char* label, bool is_main) {
    symbol.name = name;
    symbol.kind = SYM_FUNC;
    symbol.data.func.label = label;
    symbol.data.func.return_type = TYPE_UNIT;
    symbol.data.func.is_main = is_main;
    function.name = name;
    function.sym = &symbol;
    function.body = &body;
    function.is_main = is_main;
    function.return_type = TYPE_UNIT;
  }
};

Program make_program(FuncDef** functions, int count) {
  Program program{};
  program.functions = functions;
  program.function_count = count;
  program.function_capacity = count;
  return program;
}

std::string generate(Program& program) {
  testing::internal::CaptureStdout();
  codegen_generate_program(&program);
  std::fflush(stdout);
  return testing::internal::GetCapturedStdout();
}

const std::string header = ".IFJcode26\n";
const std::string globals =
    "DEFVAR GF@concat_left\n"
    "DEFVAR GF@concat_right\n"
    "DEFVAR GF@concat_result\n"
    "DEFVAR GF@discard\n"
    "DEFVAR GF@builtin_tmp\n"
    "DEFVAR GF@builtin_string\n"
    "DEFVAR GF@builtin_index\n"
    "DEFVAR GF@builtin_length\n"
    "DEFVAR GF@builtin_start\n"
    "DEFVAR GF@builtin_end\n"
    "DEFVAR GF@builtin_result\n";

std::string entry(const std::string& label) {
  return "CALL " + label + "\nPOPS GF@discard\nEXIT int@0\n";
}

std::string unit_function(const std::string& label) {
  return "LABEL " + label +
         "\nCREATEFRAME\nPUSHFRAME\nPUSHS nil@nil\nPOPFRAME\nRETURN\n";
}

TEST(CodegenProgram, HeaderIsFirst) {
  char name[] = "main";
  char label[] = "main$1";
  TestFunction main(name, label, true);
  FuncDef* functions[] = {&main.function};
  auto program = make_program(functions, 1);
  EXPECT_EQ(0u, generate(program).find(header));
}

TEST(CodegenProgram, DeclaresAllGlobalsBeforeMain) {
  char name[] = "main";
  char label[] = "main$1";
  TestFunction main(name, label, true);
  FuncDef* functions[] = {&main.function};
  auto program = make_program(functions, 1);
  const auto output = generate(program);
  EXPECT_EQ(header + globals, output.substr(0, header.size() + globals.size()));
  EXPECT_EQ(header.size() + globals.size(), output.find("CALL "));
  EXPECT_EQ(std::string::npos, output.find("DEFVAR GF@", header.size() + globals.size()));
}

TEST(CodegenProgram, MainOnly) {
  char name[] = "main";
  char label[] = "main$7";
  TestFunction main(name, label, true);
  FuncDef* functions[] = {&main.function};
  auto program = make_program(functions, 1);
  EXPECT_EQ(header + globals + entry(label) + unit_function(label), generate(program));
}

TEST(CodegenProgram, MainBetweenOtherFunctions) {
  char first_name[] = "first";
  char first_label[] = "first$1";
  char main_name[] = "main";
  char main_label[] = "main$2";
  char last_name[] = "last";
  char last_label[] = "last$3";
  TestFunction first(first_name, first_label, false);
  TestFunction main(main_name, main_label, true);
  TestFunction last(last_name, last_label, false);
  FuncDef* functions[] = {&first.function, &main.function, &last.function};
  auto program = make_program(functions, 3);
  EXPECT_EQ(header + globals + entry(main_label) + unit_function(first_label) +
                unit_function(main_label) + unit_function(last_label),
            generate(program));
}

TEST(CodegenProgram, GeneratesFunctionBodies) {
  char main_name[] = "main";
  char main_label[] = "main$1";
  char helper_name[] = "helper";
  char helper_label[] = "helper$2";
  TestFunction main(main_name, main_label, true);
  TestFunction helper(helper_name, helper_label, false);
  helper.symbol.data.func.return_type = TYPE_INT;
  helper.function.return_type = TYPE_INT;

  ExprNode value{};
  value.kind = KIND_INT;
  value.type = TYPE_INT;
  value.data.kind_int.value = 42;
  StmtNode statement{};
  statement.kind = STMT_EXPR;
  statement.data.stmt_expr.expr = &value;
  StmtNode* statements[] = {&statement};
  helper.body.statements = statements;
  helper.body.statement_count = 1;
  helper.body.statement_capacity = 1;

  ExprNode call{};
  call.kind = KIND_CALL;
  call.type = TYPE_INT;
  call.data.kind_call.name = helper_name;
  call.data.kind_call.sym = &helper.symbol;
  StmtNode call_statement{};
  call_statement.kind = STMT_EXPR;
  call_statement.data.stmt_expr.expr = &call;
  StmtNode* main_statements[] = {&call_statement};
  main.body.statements = main_statements;
  main.body.statement_count = 1;
  main.body.statement_capacity = 1;

  FuncDef* functions[] = {&main.function, &helper.function};
  auto program = make_program(functions, 2);
  EXPECT_EQ(header + globals + entry(main_label) +
                "LABEL main$1\nCREATEFRAME\nPUSHFRAME\n"
                "CALL helper$2\nPOPS GF@discard\nPUSHS nil@nil\nPOPFRAME\nRETURN\n"
                "LABEL helper$2\nCREATEFRAME\nPUSHFRAME\n"
                "PUSHS int@42\nPOPFRAME\nRETURN\n",
            generate(program));
}

TEST(CodegenProgramDeathTest, NullProgram) {
  EXPECT_EXIT(codegen_generate_program(nullptr),
              testing::ExitedWithCode(ERR_INTERNAL), "invalid program");
}

TEST(CodegenProgramDeathTest, EmptyProgram) {
  Program program{};
  EXPECT_EXIT(codegen_generate_program(&program),
              testing::ExitedWithCode(ERR_INTERNAL), "missing main function");
}

TEST(CodegenProgramDeathTest, MissingMain) {
  char name[] = "helper";
  char label[] = "helper$1";
  TestFunction helper(name, label, false);
  FuncDef* functions[] = {&helper.function};
  auto program = make_program(functions, 1);
  EXPECT_EXIT(codegen_generate_program(&program),
              testing::ExitedWithCode(ERR_INTERNAL), "missing main function");
}
}  // namespace
