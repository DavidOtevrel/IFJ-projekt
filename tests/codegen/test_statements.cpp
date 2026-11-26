/**
 * IFJ26
 * @file test_statements.cpp
 * @brief GoogleTest unit tests for statement code generation.
 *
 * AI-generated (ChatGPT, GPT-6.2).
 * Prompt: "Napiš prosím GoogleTests testující statement část codegenu. Testy budou kontrolovat správné chování a generování očekávaných IFJcode26 instrukcí všech příkazů, použitých ve funkci codegen_generate_statement() v codegen.c."
 */
#include <gtest/gtest.h>

#include <cstdio>
#include <regex>
#include <string>

extern "C" {
#include "ast.h"
#include "codegen.h"
#include "error.h"
#include "symtable.h"
}

namespace {
// Stack-allocated AST nodes and symbols; no ownership transfer.
ExprNode integer(long long value) {
  ExprNode n{};
  n.kind = KIND_INT;
  n.type = TYPE_INT;
  n.data.kind_int.value = value;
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

Symbol variable(char* name, int id) {
  Symbol s{};
  s.kind = SYM_VAR;
  s.name = name;
  s.data.var.type = TYPE_INT;
  s.data.var.unique_id = id;
  s.data.var.is_mutable = true;
  return s;
}

StmtNode expression(ExprNode& expr) {
  StmtNode n{};
  n.kind = STMT_EXPR;
  n.data.stmt_expr.expr = &expr;
  return n;
}

StmtNode assignment(Symbol& sym, ExprNode& value) {
  StmtNode n{};
  n.kind = STMT_ASSIGN;
  n.data.stmt_assign.name = sym.name;
  n.data.stmt_assign.sym = &sym;
  n.data.stmt_assign.value = &value;
  return n;
}

Block block(StmtNode** statements, int count) {
  Block b{};
  b.statements = statements;
  b.statement_count = count;
  b.statement_capacity = count;
  return b;
}

std::string generate(StmtNode& node) {
  testing::internal::CaptureStdout();
  codegen_generate_statement(&node);
  std::fflush(stdout);
  return testing::internal::GetCapturedStdout();
}

std::string generate_block(Block* body) {
  testing::internal::CaptureStdout();
  codegen_generate_block(body);
  std::fflush(stdout);
  return testing::internal::GetCapturedStdout();
}

// Return generation depends on current_return_type, which is private to codegen.
// Generate a minimal enclosing function to establish the correct return type.
std::string generate_return(ExprNode* value, DataType type) {
  char name[] = "return_test";
  Symbol sym{};
  sym.kind = SYM_FUNC;
  sym.name = name;
  sym.data.func.label = name;
  sym.data.func.return_type = type;
  StmtNode ret{};
  ret.kind = STMT_RETURN;
  ret.data.stmt_return.value = value;
  StmtNode* statements[] = {&ret};
  auto body = block(statements, 1);
  FuncDef func{};
  func.name = name;
  func.sym = &sym;
  func.return_type = type;
  func.body = &body;
  testing::internal::CaptureStdout();
  codegen_generate_function(&func);
  std::fflush(stdout);
  return testing::internal::GetCapturedStdout();
}

const std::string function_prefix = "LABEL return_test\nCREATEFRAME\nPUSHFRAME\n";
const std::string return_instructions = "POPFRAME\nRETURN\n";

void expect_pattern(StmtNode& node, const std::string& pattern) {
  const auto output = generate(node);
  EXPECT_TRUE(std::regex_match(output, std::regex(pattern))) << output;
}

TEST(CodegenStatements, VariableDefinition) {
  char name[] = "x";
  auto sym = variable(name, 12);
  auto value = integer(42);
  StmtNode n{};
  n.kind = STMT_VAR_DEF;
  n.data.stmt_var_def.is_mutable = true;
  n.data.stmt_var_def.name = name;
  n.data.stmt_var_def.type = TYPE_INT;
  n.data.stmt_var_def.init = &value;
  n.data.stmt_var_def.sym = &sym;
  EXPECT_EQ("PUSHS int@42\nPOPS LF@x$12\n", generate(n));
  // Immutable definitions use the same instructions after semantic analysis.
  n.data.stmt_var_def.is_mutable = false;
  sym.data.var.is_mutable = false;
  EXPECT_EQ("PUSHS int@42\nPOPS LF@x$12\n", generate(n));
}

TEST(CodegenStatements, AssignmentWithExpression) {
  char name[] = "x";
  auto sym = variable(name, 12);
  auto a = integer(2), b = integer(3);
  ExprNode sum{};
  sum.kind = KIND_BINARY;
  sum.type = TYPE_INT;
  sum.data.kind_binary = {OP_ADD, &a, &b};
  auto n = assignment(sym, sum);
  EXPECT_EQ("PUSHS int@2\nPUSHS int@3\nADDS\nPOPS LF@x$12\n", generate(n));
}

TEST(CodegenStatements, AssignmentUsesUniqueId) {
  char name[] = "x";
  auto outer = variable(name, 1), inner = variable(name, 2);
  auto value = integer(9);
  auto a = assignment(outer, value), b = assignment(inner, value);
  EXPECT_EQ("PUSHS int@9\nPOPS LF@x$1\n", generate(a));
  EXPECT_EQ("PUSHS int@9\nPOPS LF@x$2\n", generate(b));
}

TEST(CodegenStatements, ExpressionDiscardsResult) {
  auto value = integer(7);
  auto n = expression(value);
  EXPECT_EQ("PUSHS int@7\nPOPS GF@discard\n", generate(n));
}

TEST(CodegenStatements, UnitExpressionDiscardsResult) {
  auto value = unit();
  auto n = expression(value);
  EXPECT_EQ("PUSHS nil@nil\nPOPS GF@discard\n", generate(n));
}

TEST(CodegenStatements, ReturnValue) {
  auto value = integer(42);
  EXPECT_EQ(function_prefix + "PUSHS int@42\n" + return_instructions + return_instructions,
            generate_return(&value, TYPE_INT));
}

TEST(CodegenStatements, ReturnWithoutValue) {
  EXPECT_EQ(function_prefix + "PUSHS nil@nil\n" + return_instructions +
                "PUSHS nil@nil\n" + return_instructions,
            generate_return(nullptr, TYPE_UNIT));
}

TEST(CodegenStatements, ReturnUnitValue) {
  auto value = unit();
  EXPECT_EQ(function_prefix + "PUSHS nil@nil\n" + return_instructions +
                "PUSHS nil@nil\n" + return_instructions,
            generate_return(&value, TYPE_UNIT));
}

TEST(CodegenStatements, UnitReturnDiscardsNonUnitValue) {
  auto value = integer(42);
  EXPECT_EQ(function_prefix + "PUSHS int@42\nPOPS GF@discard\nPUSHS nil@nil\n" +
                return_instructions + "PUSHS nil@nil\n" + return_instructions,
            generate_return(&value, TYPE_UNIT));
}

TEST(CodegenStatements, IfElse) {
  auto cond = boolean(true), a = integer(1), b = integer(2);
  auto then_stmt = expression(a), else_stmt = expression(b);
  StmtNode* then_stmts[] = {&then_stmt};
  StmtNode* else_stmts[] = {&else_stmt};
  auto then_body = block(then_stmts, 1), else_body = block(else_stmts, 1);
  StmtNode n{};
  n.kind = STMT_IF;
  n.data.stmt_if = {&cond, &then_body, &else_body};
  expect_pattern(n, "PUSHS bool@true\nPUSHS bool@false\nJUMPIFEQS else_([0-9]+)\n"
                    "PUSHS int@1\nPOPS GF@discard\nJUMP end_if_\\1\n"
                    "LABEL else_\\1\nPUSHS int@2\nPOPS GF@discard\nLABEL end_if_\\1\n");
}

TEST(CodegenStatements, IfWithoutElse) {
  auto cond = boolean(false), value = integer(1);
  auto stmt = expression(value);
  StmtNode* statements[] = {&stmt};
  auto body = block(statements, 1);
  StmtNode n{};
  n.kind = STMT_IF;
  n.data.stmt_if = {&cond, &body, nullptr};
  expect_pattern(n, "PUSHS bool@false\nPUSHS bool@false\nJUMPIFEQS else_([0-9]+)\n"
                    "PUSHS int@1\nPOPS GF@discard\nJUMP end_if_\\1\n"
                    "LABEL else_\\1\nLABEL end_if_\\1\n");
}

TEST(CodegenStatements, WhileLoop) {
  auto cond = boolean(true), value = integer(3);
  auto stmt = expression(value);
  StmtNode* statements[] = {&stmt};
  auto body = block(statements, 1);
  StmtNode n{};
  n.kind = STMT_WHILE;
  n.data.stmt_while = {&cond, &body};
  expect_pattern(n, "LABEL while_start_([0-9]+)\nPUSHS bool@true\nPUSHS bool@false\n"
                    "JUMPIFEQS while_end_\\1\nPUSHS int@3\nPOPS GF@discard\n"
                    "JUMP while_start_\\1\nLABEL while_end_\\1\n");
}

TEST(CodegenStatements, NestedControlFlowUsesDistinctLabels) {
  auto cond = boolean(true), value = integer(1);
  auto stmt = expression(value);
  StmtNode* inner_stmts[] = {&stmt};
  auto inner_body = block(inner_stmts, 1);
  StmtNode inner{};
  inner.kind = STMT_IF;
  inner.data.stmt_if = {&cond, &inner_body, nullptr};
  StmtNode* outer_stmts[] = {&inner};
  auto outer_body = block(outer_stmts, 1);
  StmtNode outer{};
  outer.kind = STMT_WHILE;
  outer.data.stmt_while = {&cond, &outer_body};
  const auto output = generate(outer);
  const std::regex pattern(
      "LABEL while_start_([0-9]+)\nPUSHS bool@true\nPUSHS bool@false\n"
      "JUMPIFEQS while_end_\\1\nPUSHS bool@true\nPUSHS bool@false\n"
      "JUMPIFEQS else_([0-9]+)\nPUSHS int@1\nPOPS GF@discard\n"
      "JUMP end_if_\\2\nLABEL else_\\2\nLABEL end_if_\\2\n"
      "JUMP while_start_\\1\nLABEL while_end_\\1\n");
  std::smatch match;
  ASSERT_TRUE(std::regex_match(output, match, pattern)) << output;
  EXPECT_NE(match[1].str(), match[2].str());
}

TEST(CodegenStatements, BlockPreservesStatementOrder) {
  char name[] = "x";
  auto sym = variable(name, 5);
  auto a = integer(1), b = integer(2);
  auto first = assignment(sym, a), second = expression(b);
  StmtNode* statements[] = {&first, &second};
  auto body = block(statements, 2);
  EXPECT_EQ("PUSHS int@1\nPOPS LF@x$5\nPUSHS int@2\nPOPS GF@discard\n", generate_block(&body));
}

TEST(CodegenStatements, MissingOptionalBlock) {
  EXPECT_EQ("", generate_block(nullptr));
}

TEST(CodegenStatementsDeathTest, InvalidStatementNodes) {
  EXPECT_EXIT(codegen_generate_statement(nullptr), testing::ExitedWithCode(ERR_INTERNAL), "Codegen error:");
  StmtNode n{};
  n.kind = STMT_FOR; // Optional CONTROL extension not implemented in current codegen.
  EXPECT_EXIT(codegen_generate_statement(&n), testing::ExitedWithCode(ERR_INTERNAL), "Codegen error:");
}

TEST(CodegenStatementsDeathTest, InvalidVariableSymbols) {
  auto value = integer(1);
  Symbol wrong{};
  wrong.kind = SYM_FUNC;
  StmtNode n{};
  n.kind = STMT_VAR_DEF;
  n.data.stmt_var_def.init = &value;
  EXPECT_EXIT(codegen_generate_statement(&n), testing::ExitedWithCode(ERR_INTERNAL), "Codegen error:");
  n.data.stmt_var_def.sym = &wrong;
  EXPECT_EXIT(codegen_generate_statement(&n), testing::ExitedWithCode(ERR_INTERNAL), "Codegen error:");
  StmtNode assign{};
  assign.kind = STMT_ASSIGN;
  assign.data.stmt_assign.value = &value;
  EXPECT_EXIT(codegen_generate_statement(&assign), testing::ExitedWithCode(ERR_INTERNAL), "Codegen error:");
  assign.data.stmt_assign.sym = &wrong;
  EXPECT_EXIT(codegen_generate_statement(&assign), testing::ExitedWithCode(ERR_INTERNAL), "Codegen error:");
}
} // namespace
