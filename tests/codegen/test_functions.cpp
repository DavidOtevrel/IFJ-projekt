/**
 * IFJ26
 * @file test_functions.cpp
 * @brief GoogleTest unit tests for function code generation.
 *
 * AI-generated (ChatGPT, GPT-6.2).
 * Prompt: "Napiš prosím GoogleTests testující část codegenu generující funkce. Testy budou kontrolovat správné chování a generování očekávaných IFJcode26 instrukcí pro generování funkcí. Kód na generování funkcí je v codegen.c ve funkci codegen_generate_function()."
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
// Borrowed, stack-allocated AST nodes and symbols.
ExprNode integer(long long value) {
  ExprNode node{};
  node.kind = KIND_INT;
  node.type = TYPE_INT;
  node.data.kind_int.value = value;
  return node;
}

StmtNode expression(ExprNode& expr) {
  StmtNode node{};
  node.kind = STMT_EXPR;
  node.data.stmt_expr.expr = &expr;
  return node;
}

StmtNode return_statement(ExprNode* expr) {
  StmtNode node{};
  node.kind = STMT_RETURN;
  node.data.stmt_return.value = expr;
  return node;
}

Symbol variable(char* name, int id, bool is_param = false) {
  Symbol sym{};
  sym.kind = SYM_VAR;
  sym.name = name;
  sym.data.var.type = TYPE_INT;
  sym.data.var.unique_id = id;
  sym.data.var.is_param = is_param;
  return sym;
}

ExprNode variable_expression(Symbol& sym) {
  ExprNode node{};
  node.kind = KIND_VARIABLE;
  node.type = sym.data.var.type;
  node.data.kind_variable.name = sym.name;
  node.data.kind_variable.sym = &sym;
  return node;
}

// Keep all borrowed pointers valid for the duration of generation.
std::string generate(DataType type, StmtNode** statements = nullptr,
                     int count = 0, Symbol** locals = nullptr,
                     size_t local_count = 0) {
  char name[] = "example";
  char label[] = "example$1";
  Symbol sym{};
  sym.kind = SYM_FUNC;
  sym.name = name;
  sym.data.func.label = label;
  sym.data.func.return_type = type;
  sym.data.func.locals = locals;
  sym.data.func.local_count = local_count;
  sym.data.func.local_capacity = local_count;
  Block body{};
  body.statements = statements;
  body.statement_count = count;
  body.statement_capacity = count;
  FuncDef func{};
  func.name = name;
  func.sym = &sym;
  func.body = &body;
  // The resolved return type comes from the symbol, not the AST declaration.
  func.return_type = TYPE_UNKNOWN;
  testing::internal::CaptureStdout();
  codegen_generate_function(&func);
  std::fflush(stdout);
  return testing::internal::GetCapturedStdout();
}

const std::string prefix = "LABEL example$1\nCREATEFRAME\nPUSHFRAME\n";
const std::string suffix = "POPFRAME\nRETURN\n";
const std::string unit_suffix = "PUSHS nil@nil\n" + suffix;

TEST(CodegenFunctions, EmptyUnitFunction) {
  EXPECT_EQ(prefix + unit_suffix, generate(TYPE_UNIT));
}

TEST(CodegenFunctions, DeclaresAllLocalsWithUniqueIds) {
  char name[] = "x";
  auto outer = variable(name, 1);
  auto inner = variable(name, 2);
  Symbol* locals[] = {&outer, &inner};
  EXPECT_EQ(prefix + "DEFVAR LF@x$1\nDEFVAR LF@x$2\n" + unit_suffix,
            generate(TYPE_UNIT, nullptr, 0, locals, 2));
}

TEST(CodegenFunctions, SingleParameter) {
  char name[] = "a";
  auto param = variable(name, 3, true);
  Symbol* locals[] = {&param};
  auto value = variable_expression(param);
  auto stmt = expression(value);
  StmtNode* body[] = {&stmt};
  EXPECT_EQ(prefix + "DEFVAR LF@a$3\nPOPS LF@a$3\nPUSHS LF@a$3\n" + suffix,
            generate(TYPE_INT, body, 1, locals, 1));
}

TEST(CodegenFunctions, ParametersPoppedInReverseOrder) {
  char a_name[] = "a", b_name[] = "b", c_name[] = "c", x_name[] = "x";
  auto a = variable(a_name, 1, true);
  auto b = variable(b_name, 2, true);
  auto c = variable(c_name, 3, true);
  auto x = variable(x_name, 4);
  Symbol* locals[] = {&a, &b, &c, &x};
  EXPECT_EQ(prefix + "DEFVAR LF@a$1\nDEFVAR LF@b$2\nDEFVAR LF@c$3\n"
                     "DEFVAR LF@x$4\nPOPS LF@c$3\nPOPS LF@b$2\nPOPS LF@a$1\n" + unit_suffix,
            generate(TYPE_UNIT, nullptr, 0, locals, 4));
}

TEST(CodegenFunctions, LocalDefinitionAfterFrameSetup) {
  char name[] = "x";
  auto x = variable(name, 5);
  Symbol* locals[] = {&x};
  auto value = integer(42);
  StmtNode def{};
  def.kind = STMT_VAR_DEF;
  def.data.stmt_var_def.name = name;
  def.data.stmt_var_def.sym = &x;
  def.data.stmt_var_def.type = TYPE_INT;
  def.data.stmt_var_def.init = &value;
  auto read = variable_expression(x);
  auto last = expression(read);
  StmtNode* body[] = {&def, &last};
  EXPECT_EQ(prefix + "DEFVAR LF@x$5\nPUSHS int@42\nPOPS LF@x$5\nPUSHS LF@x$5\n" + suffix,
            generate(TYPE_INT, body, 2, locals, 1));
}

TEST(CodegenFunctions, ImplicitReturnKeepsOnlyLastExpression) {
  auto first = integer(10);
  auto last = integer(20);
  auto s1 = expression(first);
  auto s2 = expression(last);
  StmtNode* body[] = {&s1, &s2};
  EXPECT_EQ(prefix + "PUSHS int@10\nPOPS GF@discard\nPUSHS int@20\n" + suffix,
            generate(TYPE_INT, body, 2));
}

TEST(CodegenFunctions, UnitFunctionDiscardsLastExpression) {
  auto value = integer(7);
  auto stmt = expression(value);
  StmtNode* body[] = {&stmt};
  EXPECT_EQ(prefix + "PUSHS int@7\nPOPS GF@discard\n" + unit_suffix,
            generate(TYPE_UNIT, body, 1));
}

TEST(CodegenFunctions, UnitExpressionAsLastStatement) {
  ExprNode value{};
  value.kind = KIND_UNIT;
  value.type = TYPE_UNIT;
  auto stmt = expression(value);
  StmtNode* body[] = {&stmt};
  EXPECT_EQ(prefix + "PUSHS nil@nil\nPOPS GF@discard\n" + unit_suffix,
            generate(TYPE_UNIT, body, 1));
}

TEST(CodegenFunctions, ExplicitReturnValue) {
  auto value = integer(42);
  auto stmt = return_statement(&value);
  StmtNode* body[] = {&stmt};
  // The generic function epilogue is emitted even after an explicit RETURN.
  EXPECT_EQ(prefix + "PUSHS int@42\n" + suffix + suffix,
            generate(TYPE_INT, body, 1));
}

TEST(CodegenFunctions, ExplicitReturnWithoutValue) {
  auto stmt = return_statement(nullptr);
  StmtNode* body[] = {&stmt};
  EXPECT_EQ(prefix + unit_suffix + unit_suffix, generate(TYPE_UNIT, body, 1));
}

TEST(CodegenFunctions, ReturnTypeUpdatedBetweenFunctions) {
  auto value = integer(8);
  auto stmt = return_statement(&value);
  StmtNode* body[] = {&stmt};
  EXPECT_EQ(prefix + "PUSHS int@8\n" + suffix + suffix,
            generate(TYPE_INT, body, 1));
  EXPECT_EQ(prefix + "PUSHS int@8\nPOPS GF@discard\n" + unit_suffix + unit_suffix,
            generate(TYPE_UNIT, body, 1));
  EXPECT_EQ(prefix + "PUSHS int@8\n" + suffix + suffix,
            generate(TYPE_INT, body, 1));
}

TEST(CodegenFunctionsDeathTest, InvalidFunctionSymbols) {
  EXPECT_EXIT(codegen_generate_function(nullptr),
              testing::ExitedWithCode(ERR_INTERNAL), "Codegen error: invalid function symbol");
  FuncDef func{};
  EXPECT_EXIT(codegen_generate_function(&func),
              testing::ExitedWithCode(ERR_INTERNAL), "Codegen error: invalid function symbol");
  char name[] = "x";
  auto sym = variable(name, 1);
  func.sym = &sym;
  EXPECT_EXIT(codegen_generate_function(&func),
              testing::ExitedWithCode(ERR_INTERNAL), "Codegen error: invalid function symbol");
}
}  // namespace
