/**
 * IFJ26 Compiler - Black-Box Unit & Integration Test Suite for statement_semantic
 *
 * Tests the public API declared in statement_semantic.h (base assignment,
 * excluding function calls in expressions) linked against the real
 * expression_semantic implementation.
 */

#include <gtest/gtest.h>

#include <cstdlib>
#include <cstring>
#include <initializer_list>
#include <vector>

extern "C" {
#include "ast.h"
#include "error.h"
#include "expression_semantic.h"
#include "statement_semantic.h"
#include "symtable.h"
#include "types.h"
}

namespace {

struct ParamSpec {
  const char* name;
  DataType type;
};

// ============================================================================
// AST & Expression Builders
// ============================================================================

ExprNode* make_int_expr(long long value = 42, int line = 1) {
  ExprNode* node = nullptr;
  EXPECT_EQ(ast_expr_create_int(value, line, &node), ERR_OK);
  if (node != nullptr) {
    node->type = TYPE_INT;
  }
  return node;
}

ExprNode* make_double_expr(double value = 3.14, int line = 1) {
  ExprNode* node = nullptr;
  EXPECT_EQ(ast_expr_create_double(value, line, &node), ERR_OK);
  if (node != nullptr) {
    node->type = TYPE_DOUBLE;
  }
  return node;
}

ExprNode* make_string_expr(const char* text = "hello", int line = 1) {
  ExprNode* node = nullptr;
  EXPECT_EQ(ast_expr_create_string(text, line, &node), ERR_OK);
  if (node != nullptr) {
    node->type = TYPE_STRING;
  }
  return node;
}

ExprNode* make_unit_expr(int line = 1) {
  ExprNode* node = nullptr;
  EXPECT_EQ(ast_expr_create_unit(line, &node), ERR_OK);
  if (node != nullptr) {
    node->type = TYPE_UNIT;
  }
  return node;
}

ExprNode* make_var_expr(const char* name, int line = 1) {
  ExprNode* node = nullptr;
  EXPECT_EQ(ast_expr_create_variable(name, line, &node), ERR_OK);
  return node;
}

ExprNode* make_binary_expr(decltype(OP_LT) op, ExprNode* lhs, ExprNode* rhs, int line = 1) {
  ExprNode* node = nullptr;
  EXPECT_EQ(ast_expr_create_binary(op, lhs, rhs, line, &node), ERR_OK);
  return node;
}

// Base-assignment boolean condition represented as a binary comparison (1 < 2);
// TYPE_BOOLEAN is inferred by expression_semantic().
ExprNode* make_bool_cond(int line = 1) {
  return make_binary_expr(OP_LT, make_int_expr(1, line), make_int_expr(2, line), line);
}

ExprNode* make_typed_expr(DataType type, int line = 1) {
  switch (type) {
    case TYPE_INT:
      return make_int_expr(10, line);
    case TYPE_DOUBLE:
      return make_double_expr(2.5, line);
    case TYPE_STRING:
      return make_string_expr("str", line);
    case TYPE_UNIT:
      return make_unit_expr(line);
    case TYPE_BOOLEAN:
      return make_bool_cond(line);
    case TYPE_UNKNOWN:
    case TYPE_ANY: {
      // Corrupted literal node to test statement_semantic's defensive guards
      // without triggering ERR_UNDEF in expression_semantic().
      ExprNode* node = nullptr;
      EXPECT_EQ(ast_expr_create_unit(line, &node), ERR_OK);
      if (node != nullptr) {
        node->type = type;
      }
      return node;
    }
  }
  return make_unit_expr(line);
}

StmtNode* make_var_def(bool is_mutable, const char* name, DataType declared_type, ExprNode* init,
                       int line = 1) {
  StmtNode* stmt = nullptr;
  EXPECT_EQ(ast_stmt_create_var_def(is_mutable, name, declared_type, init, line, &stmt), ERR_OK);
  return stmt;
}

StmtNode* make_assign(const char* name, ExprNode* value, int line = 1) {
  StmtNode* stmt = nullptr;
  EXPECT_EQ(ast_stmt_create_assign(name, value, line, &stmt), ERR_OK);
  return stmt;
}

StmtNode* make_expr_stmt(ExprNode* expr, int line = 1) {
  StmtNode* stmt = nullptr;
  EXPECT_EQ(ast_stmt_create_expr(expr, line, &stmt), ERR_OK);
  return stmt;
}

StmtNode* make_return(ExprNode* value = nullptr, int line = 1) {
  StmtNode* stmt = nullptr;
  EXPECT_EQ(ast_stmt_create_return(value, line, &stmt), ERR_OK);
  return stmt;
}

Block* make_block(std::initializer_list<StmtNode*> stmts) {
  Block* block = nullptr;
  EXPECT_EQ(ast_block_create(&block), ERR_OK);
  if (block != nullptr) {
    for (StmtNode* s : stmts) {
      EXPECT_EQ(ast_block_add(block, s), ERR_OK);
    }
  }
  return block;
}

StmtNode* make_if(ExprNode* condition, Block* then_block, Block* else_block, int line = 1) {
  StmtNode* stmt = nullptr;
  EXPECT_EQ(ast_stmt_create_if(condition, then_block, else_block, line, &stmt), ERR_OK);
  return stmt;
}

StmtNode* make_while(ExprNode* condition, Block* body, int line = 1) {
  StmtNode* stmt = nullptr;
  EXPECT_EQ(ast_stmt_create_while(condition, body, line, &stmt), ERR_OK);
  return stmt;
}

ParamLists make_param_lists(std::initializer_list<ParamSpec> params = {}) {
  ParamLists lists{};
  ParamList* single = nullptr;
  ErrorCode rc = paramlists_add_empty(&lists, &single);
  EXPECT_EQ(rc, ERR_OK);
  if (rc == ERR_OK && single != nullptr) {
    for (const auto& p : params) {
      EXPECT_EQ(paramlist_add_param(single, p.name, p.type), ERR_OK);
    }
  }
  return lists;
}

FuncDef* make_func(const char* name, bool is_main, std::initializer_list<ParamSpec> params,
                   DataType return_type, Block* body, int line = 1) {
  ParamLists pl = make_param_lists(params);
  FuncDef* fn = nullptr;
  EXPECT_EQ(ast_func_create(name, is_main, nullptr, pl, return_type, body, line, &fn), ERR_OK);
  return fn;
}

FuncDef* make_minimal_main(const char* name = "main", DataType ret_type = TYPE_UNIT, int line = 1) {
  return make_func(name, true, {}, ret_type,
                   make_block({make_expr_stmt(make_unit_expr(line), line)}), line);
}

// ============================================================================
// Base RAII Fixture
// ============================================================================

class StatementSemanticTest : public ::testing::Test {
 protected:
  Program* program_ = nullptr;
  SymTable* symtable_ = nullptr;

  void SetUp() override {
    ASSERT_EQ(ast_program_create(&program_), ERR_OK);
    ASSERT_NE(program_, nullptr);
    symtable_ = nullptr;
  }

  void TearDown() override {
    if (symtable_ != nullptr) {
      symtable_destroy(symtable_);
      symtable_ = nullptr;
    }
    if (program_ != nullptr) {
      ast_program_destroy(program_);
      program_ = nullptr;
    }
  }

  void AddFunc(FuncDef* fn) {
    ASSERT_NE(program_, nullptr);
    ASSERT_NE(fn, nullptr);
    ASSERT_EQ(ast_program_add_func(program_, fn), ERR_OK);
  }

  ErrorCode RunSemantic() { return statement_semantic(program_, &symtable_); }

  void ExpectSemanticOk() {
    ASSERT_EQ(RunSemantic(), ERR_OK);
    ASSERT_NE(symtable_, nullptr);
  }

  void ExpectSemanticError(ErrorCode expected) {
    EXPECT_EQ(RunSemantic(), expected);
    EXPECT_EQ(symtable_, nullptr);
  }

  void VerifyFunctionPostconditions(const FuncDef* fn, DataType expected_ret,
                                    bool expected_explicit) {
    ASSERT_NE(symtable_, nullptr);
    ASSERT_NE(fn, nullptr);
    ASSERT_NE(fn->sym, nullptr);

    Symbol* looked_up = nullptr;
    ASSERT_EQ(symtable_lookup_func(symtable_, fn->name, &looked_up), ERR_OK);
    ASSERT_NE(looked_up, nullptr);

    EXPECT_EQ(fn->sym, looked_up);
    EXPECT_EQ(looked_up->kind, SYM_FUNC);
    EXPECT_STREQ(looked_up->name, fn->name);
    EXPECT_EQ(looked_up->data.func.node, fn);
    EXPECT_EQ(looked_up->data.func.analysis_state, ANALYSIS_DONE);
    EXPECT_NE(fn->return_type, TYPE_UNKNOWN);
    EXPECT_EQ(fn->return_type, expected_ret);
    EXPECT_EQ(looked_up->data.func.return_type, expected_ret);
    EXPECT_EQ(looked_up->data.func.return_explicit, expected_explicit);
    EXPECT_EQ(looked_up->data.func.is_main, fn->is_main);
    EXPECT_EQ(looked_up->data.func.builtin, BI_NONE);
  }

  static void VerifyVarDefPostconditions(const StmtNode* stmt, DataType expected_type,
                                         bool expected_mutable) {
    ASSERT_NE(stmt, nullptr);
    ASSERT_EQ(stmt->kind, STMT_VAR_DEF);
    EXPECT_NE(stmt->data.stmt_var_def.type, TYPE_UNKNOWN);
    EXPECT_EQ(stmt->data.stmt_var_def.type, expected_type);

    Symbol* sym = stmt->data.stmt_var_def.sym;
    ASSERT_NE(sym, nullptr);
    EXPECT_EQ(sym->kind, SYM_VAR);
    EXPECT_STREQ(sym->name, stmt->data.stmt_var_def.name);
    EXPECT_EQ(sym->data.var.type, expected_type);
    EXPECT_EQ(sym->data.var.is_mutable, expected_mutable);
    EXPECT_FALSE(sym->data.var.is_param);
  }

  static void VerifyIntToDoubleWrap(const ExprNode* wrapped, const ExprNode* expected_inner) {
    ASSERT_NE(wrapped, nullptr);
    EXPECT_EQ(wrapped->kind, KIND_INT_TO_DOUBLE);
    EXPECT_EQ(wrapped->type, TYPE_DOUBLE);
    EXPECT_EQ(wrapped->data.kind_int_to_double.integer, expected_inner);
    ASSERT_NE(expected_inner, nullptr);
    EXPECT_EQ(expected_inner->type, TYPE_INT);
  }

  static void VerifyVarExpr(const ExprNode* expr, const Symbol* expected_sym,
                            DataType expected_type) {
    ASSERT_NE(expr, nullptr);
    EXPECT_EQ(expr->kind, KIND_VARIABLE);
    EXPECT_EQ(expr->type, expected_type);
    EXPECT_EQ(expr->data.kind_variable.sym, expected_sym);
  }
};

class InvalidArgsAndMalformedAst : public StatementSemanticTest {};
class MainFunctionValidation : public StatementSemanticTest {};
class FunctionSignaturesAndParams : public StatementSemanticTest {};
class VarDefinitions : public StatementSemanticTest {};
class Assignments : public StatementSemanticTest {};
class ReturnStatements : public StatementSemanticTest {};
class ControlFlowAndScoping : public StatementSemanticTest {};
class ReturnTypeResolution : public StatementSemanticTest {};
class ExpressionsInStatements : public StatementSemanticTest {};
class OnDemandResolveFunc : public StatementSemanticTest {
 protected:
  void EnsureSymtable() {
    if (symtable_ == nullptr) {
      ASSERT_EQ(symtable_create(&symtable_), ERR_OK);
      ASSERT_NE(symtable_, nullptr);
    }
  }

  // Registers a FuncDef in symtable_ (owned by program_) for direct sem_resolve_func calls.
  Symbol* RegisterManualFunc(FuncDef* fn, bool return_explicit, AnalysisState initial_state) {
    EnsureSymtable();
    AddFunc(fn);

    Symbol* sym = nullptr;
    EXPECT_EQ(symtable_insert_func(symtable_, fn->name, fn->return_type, fn->is_main, &sym),
              ERR_OK);
    if (sym == nullptr) {
      return nullptr;
    }
    EXPECT_EQ(symtable_func_take_params(sym, &fn->param_lists), ERR_OK);
    sym->data.func.node = fn;
    sym->data.func.return_explicit = return_explicit;
    sym->data.func.analysis_state = initial_state;
    fn->sym = sym;
    return sym;
  }
};

// ============================================================================
// 1. InvalidArgsAndMalformedAst
// ============================================================================

TEST_F(InvalidArgsAndMalformedAst, NullProgramSetsOutSymtableNull) {
  SymTable* out = reinterpret_cast<SymTable*>(0x1);
  EXPECT_EQ(statement_semantic(nullptr, &out), ERR_INTERNAL);
  EXPECT_EQ(out, nullptr);
}

TEST_F(InvalidArgsAndMalformedAst, NullOutSymtableReturnsInternal) {
  AddFunc(make_minimal_main());
  EXPECT_EQ(statement_semantic(program_, nullptr), ERR_INTERNAL);
}

TEST_F(InvalidArgsAndMalformedAst, BothArgsNullReturnsInternal) {
  EXPECT_EQ(statement_semantic(nullptr, nullptr), ERR_INTERNAL);
}

TEST_F(InvalidArgsAndMalformedAst, NullFuncDefInProgramReturnsInternal) {
  FuncDef* fn = make_minimal_main();
  AddFunc(fn);
  ast_func_destroy(program_->functions[0]);
  program_->functions[0] = nullptr;

  ExpectSemanticError(ERR_INTERNAL);
}

TEST_F(InvalidArgsAndMalformedAst, NullFunctionNameReturnsInternal) {
  FuncDef* fn = make_minimal_main();
  std::free(fn->name);
  fn->name = nullptr;
  AddFunc(fn);

  ExpectSemanticError(ERR_INTERNAL);
}

TEST_F(InvalidArgsAndMalformedAst, NullFunctionBodyReturnsInternal) {
  FuncDef* fn = make_minimal_main();
  ast_block_destroy(fn->body);
  fn->body = nullptr;
  AddFunc(fn);

  ExpectSemanticError(ERR_INTERNAL);
}

TEST_F(InvalidArgsAndMalformedAst, EmptyFunctionBodyReturnsInternal) {
  Block* empty = nullptr;
  ASSERT_EQ(ast_block_create(&empty), ERR_OK);
  AddFunc(make_func("main", true, {}, TYPE_UNIT, empty));

  ExpectSemanticError(ERR_INTERNAL);
}

TEST_F(InvalidArgsAndMalformedAst, NullStatementInBlockReturnsInternal) {
  Block* body = make_block({make_expr_stmt(make_unit_expr())});
  ast_stmt_destroy(body->statements[0]);
  body->statements[0] = nullptr;
  AddFunc(make_func("main", true, {}, TYPE_UNIT, body));

  ExpectSemanticError(ERR_INTERNAL);
}

TEST_F(InvalidArgsAndMalformedAst, VarDefNullNameReturnsInternal) {
  StmtNode* vd = make_var_def(false, "x", TYPE_INT, make_int_expr(1));
  std::free(vd->data.stmt_var_def.name);
  vd->data.stmt_var_def.name = nullptr;
  AddFunc(make_func("main", true, {}, TYPE_UNIT, make_block({vd})));

  ExpectSemanticError(ERR_INTERNAL);
}

TEST_F(InvalidArgsAndMalformedAst, VarDefNullInitReturnsInternal) {
  StmtNode* vd = make_var_def(false, "x", TYPE_INT, make_int_expr(1));
  ast_expr_destroy(vd->data.stmt_var_def.init);
  vd->data.stmt_var_def.init = nullptr;
  AddFunc(make_func("main", true, {}, TYPE_UNIT, make_block({vd})));

  ExpectSemanticError(ERR_INTERNAL);
}

TEST_F(InvalidArgsAndMalformedAst, AssignNullNameReturnsInternal) {
  StmtNode* vd = make_var_def(true, "x", TYPE_INT, make_int_expr(1));
  StmtNode* asgn = make_assign("x", make_int_expr(2));
  std::free(asgn->data.stmt_assign.name);
  asgn->data.stmt_assign.name = nullptr;
  AddFunc(make_func("main", true, {}, TYPE_UNIT, make_block({vd, asgn})));

  ExpectSemanticError(ERR_INTERNAL);
}

TEST_F(InvalidArgsAndMalformedAst, AssignNullValueReturnsInternal) {
  StmtNode* vd = make_var_def(true, "x", TYPE_INT, make_int_expr(1));
  StmtNode* asgn = make_assign("x", make_int_expr(2));
  ast_expr_destroy(asgn->data.stmt_assign.value);
  asgn->data.stmt_assign.value = nullptr;
  AddFunc(make_func("main", true, {}, TYPE_UNIT, make_block({vd, asgn})));

  ExpectSemanticError(ERR_INTERNAL);
}

TEST_F(InvalidArgsAndMalformedAst, ExprStmtNullExprReturnsInternal) {
  StmtNode* es = make_expr_stmt(make_unit_expr());
  ast_expr_destroy(es->data.stmt_expr.expr);
  es->data.stmt_expr.expr = nullptr;
  AddFunc(make_func("main", true, {}, TYPE_UNIT, make_block({es})));

  ExpectSemanticError(ERR_INTERNAL);
}

TEST_F(InvalidArgsAndMalformedAst, IfNullConditionReturnsInternal) {
  StmtNode* if_stmt = make_if(make_bool_cond(), make_block({make_expr_stmt(make_unit_expr())}),
                              make_block({make_expr_stmt(make_unit_expr())}));
  ast_expr_destroy(if_stmt->data.stmt_if.condition);
  if_stmt->data.stmt_if.condition = nullptr;
  AddFunc(make_func("main", true, {}, TYPE_UNIT, make_block({if_stmt})));

  ExpectSemanticError(ERR_INTERNAL);
}

TEST_F(InvalidArgsAndMalformedAst, IfNullThenBlockReturnsInternal) {
  StmtNode* if_stmt = make_if(make_bool_cond(), make_block({make_expr_stmt(make_unit_expr())}),
                              make_block({make_expr_stmt(make_unit_expr())}));
  ast_block_destroy(if_stmt->data.stmt_if.then_block);
  if_stmt->data.stmt_if.then_block = nullptr;
  AddFunc(make_func("main", true, {}, TYPE_UNIT, make_block({if_stmt})));

  ExpectSemanticError(ERR_INTERNAL);
}

TEST_F(InvalidArgsAndMalformedAst, IfEmptyThenBlockReturnsInternal) {
  Block* empty_then = nullptr;
  ASSERT_EQ(ast_block_create(&empty_then), ERR_OK);
  StmtNode* if_stmt =
      make_if(make_bool_cond(), empty_then, make_block({make_expr_stmt(make_unit_expr())}));
  AddFunc(make_func("main", true, {}, TYPE_UNIT, make_block({if_stmt})));

  ExpectSemanticError(ERR_INTERNAL);
}

TEST_F(InvalidArgsAndMalformedAst, IfEmptyElseBlockReturnsInternal) {
  Block* empty_else = nullptr;
  ASSERT_EQ(ast_block_create(&empty_else), ERR_OK);
  StmtNode* if_stmt =
      make_if(make_bool_cond(), make_block({make_expr_stmt(make_unit_expr())}), empty_else);
  AddFunc(make_func("main", true, {}, TYPE_UNIT, make_block({if_stmt})));

  ExpectSemanticError(ERR_INTERNAL);
}

TEST_F(InvalidArgsAndMalformedAst, WhileNullConditionReturnsInternal) {
  StmtNode* w = make_while(make_bool_cond(), make_block({make_expr_stmt(make_unit_expr())}));
  ast_expr_destroy(w->data.stmt_while.condition);
  w->data.stmt_while.condition = nullptr;
  AddFunc(make_func("main", true, {}, TYPE_UNIT, make_block({w})));

  ExpectSemanticError(ERR_INTERNAL);
}

TEST_F(InvalidArgsAndMalformedAst, WhileNullBodyReturnsInternal) {
  StmtNode* w = make_while(make_bool_cond(), make_block({make_expr_stmt(make_unit_expr())}));
  ast_block_destroy(w->data.stmt_while.body);
  w->data.stmt_while.body = nullptr;
  AddFunc(make_func("main", true, {}, TYPE_UNIT, make_block({w})));

  ExpectSemanticError(ERR_INTERNAL);
}

TEST_F(InvalidArgsAndMalformedAst, WhileEmptyBodyReturnsInternal) {
  Block* empty_body = nullptr;
  ASSERT_EQ(ast_block_create(&empty_body), ERR_OK);
  StmtNode* w = make_while(make_bool_cond(), empty_body);
  AddFunc(make_func("main", true, {}, TYPE_UNIT, make_block({w})));

  ExpectSemanticError(ERR_INTERNAL);
}

// ============================================================================
// 2. MainFunctionValidation
// ============================================================================

TEST_F(MainFunctionValidation, EmptyProgramMissingMainReturnsUndef) {
  ExpectSemanticError(ERR_UNDEF);
}

TEST_F(MainFunctionValidation, ProgramWithOnlyHelpersMissingMainReturnsUndef) {
  AddFunc(make_func("helper", false, {}, TYPE_INT, make_block({make_expr_stmt(make_int_expr(1))})));
  ExpectSemanticError(ERR_UNDEF);
}

TEST_F(MainFunctionValidation, MultipleMainFunctionsReturnRedef) {
  AddFunc(make_minimal_main("entry1", TYPE_UNIT, 1));
  AddFunc(make_minimal_main("entry2", TYPE_UNIT, 5));
  ExpectSemanticError(ERR_REDEF);
}

TEST_F(MainFunctionValidation, MainWithSingleParamReturnsArgs) {
  AddFunc(make_func("main", true, {{"arg", TYPE_INT}}, TYPE_UNIT,
                    make_block({make_expr_stmt(make_unit_expr())})));
  ExpectSemanticError(ERR_ARGS);
}

TEST_F(MainFunctionValidation, MainWithMultipleParamsReturnsArgs) {
  AddFunc(make_func("main", true, {{"a", TYPE_INT}, {"b", TYPE_STRING}}, TYPE_UNIT,
                    make_block({make_expr_stmt(make_unit_expr())})));
  ExpectSemanticError(ERR_ARGS);
}

TEST_F(MainFunctionValidation, MainWithExplicitIntReturnReturnsTypeError) {
  AddFunc(make_func("main", true, {}, TYPE_INT, make_block({make_expr_stmt(make_int_expr(0))})));
  ExpectSemanticError(ERR_TYPE);
}

TEST_F(MainFunctionValidation, MainWithExplicitDoubleReturnReturnsTypeError) {
  AddFunc(make_func("main", true, {}, TYPE_DOUBLE,
                    make_block({make_expr_stmt(make_double_expr(0.0))})));
  ExpectSemanticError(ERR_TYPE);
}

TEST_F(MainFunctionValidation, MainWithExplicitStringReturnReturnsTypeError) {
  AddFunc(make_func("main", true, {}, TYPE_STRING,
                    make_block({make_expr_stmt(make_string_expr("ok"))})));
  ExpectSemanticError(ERR_TYPE);
}

TEST_F(MainFunctionValidation, MainWithExplicitUnitReturnSucceeds) {
  FuncDef* main_fn = make_func("main", true, {}, TYPE_UNIT,
                               make_block({make_var_def(false, "x", TYPE_UNKNOWN, make_int_expr(5)),
                                           make_expr_stmt(make_int_expr(99))}));
  AddFunc(main_fn);

  ExpectSemanticOk();
  VerifyFunctionPostconditions(main_fn, TYPE_UNIT, true);
}

TEST_F(MainFunctionValidation, MainWithImplicitUnitReturnSucceeds) {
  FuncDef* main_fn =
      make_func("main", true, {}, TYPE_UNKNOWN,
                make_block({make_var_def(false, "x", TYPE_UNKNOWN, make_int_expr(5))}));
  AddFunc(main_fn);

  ExpectSemanticOk();
  VerifyFunctionPostconditions(main_fn, TYPE_UNIT, false);
}

TEST_F(MainFunctionValidation, MainWithImplicitUnitIfReturnSucceeds) {
  StmtNode* if_stmt = make_if(make_bool_cond(), make_block({make_expr_stmt(make_unit_expr())}),
                              make_block({make_var_def(false, "a", TYPE_INT, make_int_expr(1))}));
  FuncDef* main_fn = make_func("main", true, {}, TYPE_UNKNOWN, make_block({if_stmt}));
  AddFunc(main_fn);

  ExpectSemanticOk();
  VerifyFunctionPostconditions(main_fn, TYPE_UNIT, false);
}

TEST_F(MainFunctionValidation, MainWithImplicitNonUnitIfBranchReturnsTypeError) {
  StmtNode* if_stmt = make_if(make_bool_cond(), make_block({make_expr_stmt(make_int_expr(1))}),
                              make_block({make_expr_stmt(make_unit_expr())}));
  AddFunc(make_func("main", true, {}, TYPE_UNKNOWN, make_block({if_stmt})));

  ExpectSemanticError(ERR_TYPE);
}

TEST_F(MainFunctionValidation, MainWithImplicitIntReturnReturnsTypeError) {
  AddFunc(
      make_func("main", true, {}, TYPE_UNKNOWN, make_block({make_expr_stmt(make_int_expr(42))})));
  ExpectSemanticError(ERR_TYPE);
}

TEST_F(MainFunctionValidation, MainWithImplicitDoubleReturnReturnsTypeError) {
  AddFunc(make_func("main", true, {}, TYPE_UNKNOWN,
                    make_block({make_expr_stmt(make_double_expr(1.5))})));
  ExpectSemanticError(ERR_TYPE);
}

TEST_F(MainFunctionValidation, MainWithImplicitStringReturnReturnsTypeError) {
  AddFunc(make_func("main", true, {}, TYPE_UNKNOWN,
                    make_block({make_expr_stmt(make_string_expr("abc"))})));
  ExpectSemanticError(ERR_TYPE);
}

TEST_F(MainFunctionValidation, MainWithCustomValidIdentifierNameSucceeds) {
  FuncDef* custom_main = make_minimal_main("runApplication", TYPE_UNKNOWN, 10);
  AddFunc(custom_main);

  ExpectSemanticOk();
  VerifyFunctionPostconditions(custom_main, TYPE_UNIT, false);
}

TEST_F(MainFunctionValidation, MainPositionRelativeToHelpersDoesNotMatter) {
  FuncDef* before = make_func("helperBefore", false, {}, TYPE_INT,
                              make_block({make_expr_stmt(make_int_expr(1))}), 1);
  FuncDef* main_fn = make_minimal_main("start", TYPE_UNIT, 5);
  FuncDef* after = make_func("helperAfter", false, {}, TYPE_UNKNOWN,
                             make_block({make_expr_stmt(make_string_expr("hi"))}), 10);

  AddFunc(before);
  AddFunc(main_fn);
  AddFunc(after);

  ExpectSemanticOk();
  VerifyFunctionPostconditions(before, TYPE_INT, true);
  VerifyFunctionPostconditions(main_fn, TYPE_UNIT, true);
  VerifyFunctionPostconditions(after, TYPE_STRING, false);
}

// ============================================================================
// 3. FunctionSignaturesAndParams
// ============================================================================

TEST_F(FunctionSignaturesAndParams, ValidFunctionsWithVariousParamsAndReturnTypes) {
  FuncDef* f0 = make_func("noParams", false, {}, TYPE_UNIT,
                          make_block({make_expr_stmt(make_unit_expr())}), 1);
  FuncDef* f1 = make_func("oneParam", false, {{"x", TYPE_INT}}, TYPE_INT,
                          make_block({make_expr_stmt(make_var_expr("x"))}), 2);
  FuncDef* f4 =
      make_func("fourParams", false,
                {{"a", TYPE_INT}, {"b", TYPE_DOUBLE}, {"c", TYPE_STRING}, {"u", TYPE_UNIT}},
                TYPE_UNKNOWN, make_block({make_expr_stmt(make_var_expr("b"))}), 3);
  FuncDef* main_fn = make_minimal_main("main", TYPE_UNIT, 4);

  AddFunc(f0);
  AddFunc(f1);
  AddFunc(f4);
  AddFunc(main_fn);

  ExpectSemanticOk();
  VerifyFunctionPostconditions(f0, TYPE_UNIT, true);
  VerifyFunctionPostconditions(f1, TYPE_INT, true);
  VerifyFunctionPostconditions(f4, TYPE_DOUBLE, false);
  VerifyFunctionPostconditions(main_fn, TYPE_UNIT, true);

  const ParamLists& f0_pl = f0->sym->data.func.param_lists;
  ASSERT_EQ(f0_pl.list_count, 1u);
  EXPECT_EQ(f0_pl.lists[0].param_count, 0u);

  const ParamLists& f4_pl = f4->sym->data.func.param_lists;
  ASSERT_EQ(f4_pl.list_count, 1u);
  ASSERT_EQ(f4_pl.lists[0].param_count, 4u);
  EXPECT_STREQ(f4_pl.lists[0].params[0].name, "a");
  EXPECT_EQ(f4_pl.lists[0].params[0].type, TYPE_INT);
  EXPECT_STREQ(f4_pl.lists[0].params[1].name, "b");
  EXPECT_EQ(f4_pl.lists[0].params[1].type, TYPE_DOUBLE);
  EXPECT_STREQ(f4_pl.lists[0].params[2].name, "c");
  EXPECT_EQ(f4_pl.lists[0].params[2].type, TYPE_STRING);
  EXPECT_STREQ(f4_pl.lists[0].params[3].name, "u");
  EXPECT_EQ(f4_pl.lists[0].params[3].type, TYPE_UNIT);
}

TEST_F(FunctionSignaturesAndParams, UnitParameterCanBeUsedInBody) {
  ExprNode* use_u = make_var_expr("u");
  FuncDef* fn = make_func("takesUnit", false, {{"u", TYPE_UNIT}}, TYPE_UNKNOWN,
                          make_block({make_expr_stmt(use_u)}));
  AddFunc(make_minimal_main());
  AddFunc(fn);

  ExpectSemanticOk();
  VerifyFunctionPostconditions(fn, TYPE_UNIT, false);
  ASSERT_EQ(fn->sym->data.func.local_count, 1u);
  VerifyVarExpr(use_u, fn->sym->data.func.locals[0], TYPE_UNIT);
}

TEST_F(FunctionSignaturesAndParams, FunctionNamesAreCaseSensitive) {
  FuncDef* lower =
      make_func("compute", false, {}, TYPE_INT, make_block({make_expr_stmt(make_int_expr(1))}));
  FuncDef* upper = make_func("Compute", false, {}, TYPE_STRING,
                             make_block({make_expr_stmt(make_string_expr("two"))}));
  AddFunc(make_minimal_main());
  AddFunc(lower);
  AddFunc(upper);

  ExpectSemanticOk();
  VerifyFunctionPostconditions(lower, TYPE_INT, true);
  VerifyFunctionPostconditions(upper, TYPE_STRING, true);
  EXPECT_NE(lower->sym, upper->sym);
}

TEST_F(FunctionSignaturesAndParams, DuplicateUserFunctionNameReturnsRedef) {
  AddFunc(make_minimal_main());
  AddFunc(make_func("foo", false, {}, TYPE_INT, make_block({make_expr_stmt(make_int_expr(1))})));
  AddFunc(make_func("foo", false, {{"x", TYPE_INT}}, TYPE_DOUBLE,
                    make_block({make_expr_stmt(make_double_expr(2.0))})));

  ExpectSemanticError(ERR_REDEF);
}

TEST_F(FunctionSignaturesAndParams, HelperWithSameNameAsMainReturnsRedef) {
  AddFunc(make_minimal_main("app"));
  AddFunc(make_func("app", false, {}, TYPE_UNIT, make_block({make_expr_stmt(make_unit_expr())})));

  ExpectSemanticError(ERR_REDEF);
}

TEST_F(FunctionSignaturesAndParams, CollisionWithBuiltinPrintReturnsRedef) {
  AddFunc(make_minimal_main());
  AddFunc(make_func("print", false, {{"x", TYPE_STRING}}, TYPE_UNIT,
                    make_block({make_expr_stmt(make_unit_expr())})));

  ExpectSemanticError(ERR_REDEF);
}

TEST_F(FunctionSignaturesAndParams, CollisionWithBuiltinReadIntReturnsRedef) {
  AddFunc(make_minimal_main());
  AddFunc(
      make_func("readInt", false, {}, TYPE_INT, make_block({make_expr_stmt(make_int_expr(0))})));

  ExpectSemanticError(ERR_REDEF);
}

TEST_F(FunctionSignaturesAndParams, CollisionWithBuiltinReadLineReturnsRedef) {
  AddFunc(make_minimal_main());
  AddFunc(make_func("readLine", false, {}, TYPE_STRING,
                    make_block({make_expr_stmt(make_string_expr(""))})));

  ExpectSemanticError(ERR_REDEF);
}

TEST_F(FunctionSignaturesAndParams, CollisionWithBuiltinReadDoubleReturnsRedef) {
  AddFunc(make_minimal_main());
  AddFunc(make_func("readDouble", false, {}, TYPE_DOUBLE,
                    make_block({make_expr_stmt(make_double_expr(0.0))})));

  ExpectSemanticError(ERR_REDEF);
}

TEST_F(FunctionSignaturesAndParams, BuiltinsRemainPresentAfterSuccessfulAnalysis) {
  AddFunc(make_minimal_main());
  ExpectSemanticOk();

  const char* builtins[] = {"print", "readLine", "readInt", "readDouble"};
  for (const char* name : builtins) {
    Symbol* bi = nullptr;
    EXPECT_EQ(symtable_lookup_func(symtable_, name, &bi), ERR_OK) << "builtin: " << name;
    ASSERT_NE(bi, nullptr) << "builtin: " << name;
    EXPECT_EQ(bi->kind, SYM_FUNC);
    EXPECT_NE(bi->data.func.builtin, BI_NONE);
  }
}

TEST_F(FunctionSignaturesAndParams, DuplicateParamNameAdjacentReturnsRedef) {
  AddFunc(make_minimal_main());
  AddFunc(make_func("bad", false, {{"x", TYPE_INT}, {"x", TYPE_DOUBLE}}, TYPE_UNIT,
                    make_block({make_expr_stmt(make_unit_expr())})));

  ExpectSemanticError(ERR_REDEF);
}

TEST_F(FunctionSignaturesAndParams, DuplicateParamNameNonAdjacentReturnsRedef) {
  AddFunc(make_minimal_main());
  AddFunc(make_func("bad", false, {{"x", TYPE_INT}, {"y", TYPE_STRING}, {"x", TYPE_INT}}, TYPE_UNIT,
                    make_block({make_expr_stmt(make_unit_expr())})));

  ExpectSemanticError(ERR_REDEF);
}

TEST_F(FunctionSignaturesAndParams, SameParamNamesAcrossDifferentFunctionsSucceeds) {
  FuncDef* f1 = make_func("f1", false, {{"x", TYPE_INT}, {"y", TYPE_STRING}}, TYPE_UNIT,
                          make_block({make_expr_stmt(make_unit_expr())}));
  FuncDef* f2 = make_func("f2", false, {{"x", TYPE_DOUBLE}, {"y", TYPE_INT}}, TYPE_UNIT,
                          make_block({make_expr_stmt(make_unit_expr())}));
  AddFunc(f1);
  AddFunc(f2);
  AddFunc(make_minimal_main());

  ExpectSemanticOk();
  VerifyFunctionPostconditions(f1, TYPE_UNIT, true);
  VerifyFunctionPostconditions(f2, TYPE_UNIT, true);
}

// ============================================================================
// 4. VarDefinitions
// ============================================================================

TEST_F(VarDefinitions, ImplicitInferenceAllBaseTypesValAndVar) {
  StmtNode* v_int = make_var_def(false, "a", TYPE_UNKNOWN, make_int_expr(1));
  StmtNode* v_dbl = make_var_def(true, "b", TYPE_UNKNOWN, make_double_expr(2.5));
  StmtNode* v_str = make_var_def(false, "c", TYPE_UNKNOWN, make_string_expr("hi"));
  StmtNode* v_unit = make_var_def(true, "d", TYPE_UNKNOWN, make_unit_expr());

  AddFunc(make_func("main", true, {}, TYPE_UNIT, make_block({v_int, v_dbl, v_str, v_unit})));

  ExpectSemanticOk();
  VerifyVarDefPostconditions(v_int, TYPE_INT, false);
  VerifyVarDefPostconditions(v_dbl, TYPE_DOUBLE, true);
  VerifyVarDefPostconditions(v_str, TYPE_STRING, false);
  VerifyVarDefPostconditions(v_unit, TYPE_UNIT, true);
}

TEST_F(VarDefinitions, ExplicitExactMatchAllBaseTypes) {
  ExprNode* e_int = make_int_expr(10);
  ExprNode* e_dbl = make_double_expr(2.5);
  ExprNode* e_str = make_string_expr("abc");
  ExprNode* e_unit = make_unit_expr();

  StmtNode* s_int = make_var_def(true, "a", TYPE_INT, e_int);
  StmtNode* s_dbl = make_var_def(false, "b", TYPE_DOUBLE, e_dbl);
  StmtNode* s_str = make_var_def(true, "c", TYPE_STRING, e_str);
  StmtNode* s_unit = make_var_def(false, "d", TYPE_UNIT, e_unit);

  AddFunc(make_func("main", true, {}, TYPE_UNIT, make_block({s_int, s_dbl, s_str, s_unit})));

  ExpectSemanticOk();
  VerifyVarDefPostconditions(s_int, TYPE_INT, true);
  VerifyVarDefPostconditions(s_dbl, TYPE_DOUBLE, false);
  VerifyVarDefPostconditions(s_str, TYPE_STRING, true);
  VerifyVarDefPostconditions(s_unit, TYPE_UNIT, false);

  // Exact matches must not be wrapped.
  EXPECT_EQ(s_int->data.stmt_var_def.init, e_int);
  EXPECT_EQ(s_dbl->data.stmt_var_def.init, e_dbl);
  EXPECT_EQ(s_str->data.stmt_var_def.init, e_str);
  EXPECT_EQ(s_unit->data.stmt_var_def.init, e_unit);
}

TEST_F(VarDefinitions, ExplicitDoubleWithIntInitWidensToDouble) {
  ExprNode* orig_val_int = make_int_expr(7);
  ExprNode* orig_var_int = make_int_expr(13);

  StmtNode* s_val = make_var_def(false, "x", TYPE_DOUBLE, orig_val_int);
  StmtNode* s_var = make_var_def(true, "y", TYPE_DOUBLE, orig_var_int);

  AddFunc(make_func("main", true, {}, TYPE_UNIT, make_block({s_val, s_var})));

  ExpectSemanticOk();
  VerifyVarDefPostconditions(s_val, TYPE_DOUBLE, false);
  VerifyVarDefPostconditions(s_var, TYPE_DOUBLE, true);
  VerifyIntToDoubleWrap(s_val->data.stmt_var_def.init, orig_val_int);
  VerifyIntToDoubleWrap(s_var->data.stmt_var_def.init, orig_var_int);
}

TEST_F(VarDefinitions, InitFromExistingVariableInfersAndWidens) {
  StmtNode* v_i = make_var_def(false, "i", TYPE_INT, make_int_expr(4));
  ExprNode* read_i_implicit = make_var_expr("i");
  StmtNode* v_copy = make_var_def(false, "copy", TYPE_UNKNOWN, read_i_implicit);
  ExprNode* read_i_widen = make_var_expr("i");
  StmtNode* v_dbl = make_var_def(true, "d", TYPE_DOUBLE, read_i_widen);

  AddFunc(make_func("main", true, {}, TYPE_UNIT, make_block({v_i, v_copy, v_dbl})));

  ExpectSemanticOk();
  VerifyVarDefPostconditions(v_i, TYPE_INT, false);
  VerifyVarDefPostconditions(v_copy, TYPE_INT, false);
  VerifyVarDefPostconditions(v_dbl, TYPE_DOUBLE, true);
  VerifyVarExpr(read_i_implicit, v_i->data.stmt_var_def.sym, TYPE_INT);
  VerifyVarExpr(read_i_widen, v_i->data.stmt_var_def.sym, TYPE_INT);
  VerifyIntToDoubleWrap(v_dbl->data.stmt_var_def.init, read_i_widen);
}

TEST_F(VarDefinitions, InitFromBinaryExprInfersAndWidens) {
  StmtNode* v_a = make_var_def(false, "a", TYPE_INT, make_int_expr(2));
  ExprNode* sum_int = make_binary_expr(OP_ADD, make_var_expr("a"), make_int_expr(3));
  StmtNode* v_dbl = make_var_def(false, "d", TYPE_DOUBLE, sum_int);
  ExprNode* mixed = make_binary_expr(OP_MUL, make_var_expr("a"), make_double_expr(1.5));
  StmtNode* v_inferred_dbl = make_var_def(false, "m", TYPE_UNKNOWN, mixed);

  AddFunc(make_func("main", true, {}, TYPE_UNIT, make_block({v_a, v_dbl, v_inferred_dbl})));

  ExpectSemanticOk();
  VerifyVarDefPostconditions(v_dbl, TYPE_DOUBLE, false);
  VerifyIntToDoubleWrap(v_dbl->data.stmt_var_def.init, sum_int);
  VerifyVarDefPostconditions(v_inferred_dbl, TYPE_DOUBLE, false);
  EXPECT_EQ(mixed->type, TYPE_DOUBLE);
}

TEST_F(VarDefinitions, SelfReferentialInitReturnsUndef) {
  StmtNode* s = make_var_def(true, "x", TYPE_UNKNOWN, make_var_expr("x"));
  AddFunc(make_func("main", true, {}, TYPE_UNIT, make_block({s})));

  ExpectSemanticError(ERR_UNDEF);
}

TEST_F(VarDefinitions, SelfReferentialBinaryInitReturnsUndef) {
  // 'var x = x + 5' must fail with ERR_UNDEF because x is inserted after init analysis.
  ExprNode* rhs = make_binary_expr(OP_ADD, make_var_expr("x"), make_int_expr(5));
  StmtNode* s = make_var_def(true, "x", TYPE_INT, rhs);
  AddFunc(make_func("main", true, {}, TYPE_UNIT, make_block({s})));

  ExpectSemanticError(ERR_UNDEF);
}

TEST_F(VarDefinitions, InitUsingUndefinedVarReturnsUndef) {
  StmtNode* s = make_var_def(false, "x", TYPE_INT, make_var_expr("ghost"));
  AddFunc(make_func("main", true, {}, TYPE_UNIT, make_block({s})));

  ExpectSemanticError(ERR_UNDEF);
}

TEST_F(VarDefinitions, ShadowingInitReadsOuterVariableBeforeInsertingInner) {
  StmtNode* outer_x = make_var_def(false, "x", TYPE_INT, make_int_expr(10));
  ExprNode* read_outer_x = make_var_expr("x");
  ExprNode* init_expr = make_binary_expr(OP_ADD, read_outer_x, make_double_expr(0.5));
  StmtNode* inner_x = make_var_def(false, "x", TYPE_UNKNOWN, init_expr);
  ExprNode* read_inner_x = make_var_expr("x");
  StmtNode* if_stmt = make_if(make_bool_cond(), make_block({inner_x, make_expr_stmt(read_inner_x)}),
                              make_block({make_expr_stmt(make_unit_expr())}));
  ExprNode* read_after = make_var_expr("x");

  AddFunc(make_func("main", true, {}, TYPE_UNIT,
                    make_block({outer_x, if_stmt, make_expr_stmt(read_after)})));

  ExpectSemanticOk();
  VerifyVarDefPostconditions(outer_x, TYPE_INT, false);
  VerifyVarDefPostconditions(inner_x, TYPE_DOUBLE, false);
  EXPECT_NE(outer_x->data.stmt_var_def.sym, inner_x->data.stmt_var_def.sym);

  // RHS of shadowing definition resolved to outer x (and got widened to Double in x + 0.5).
  VerifyVarExpr(read_outer_x, outer_x->data.stmt_var_def.sym, TYPE_INT);
  VerifyIntToDoubleWrap(init_expr->data.kind_binary.left_operand, read_outer_x);
  // Subsequent read inside block resolves to inner x; read after block resolves back to outer x.
  VerifyVarExpr(read_inner_x, inner_x->data.stmt_var_def.sym, TYPE_DOUBLE);
  VerifyVarExpr(read_after, outer_x->data.stmt_var_def.sym, TYPE_INT);
}

TEST_F(VarDefinitions, ShadowingParamInitReadsParamBeforeInsertingLocal) {
  AddFunc(make_minimal_main());

  ExprNode* read_param_p = make_var_expr("p");
  StmtNode* shadow_p =
      make_var_def(false, "p", TYPE_INT, make_binary_expr(OP_ADD, read_param_p, make_int_expr(1)));
  ExprNode* read_local_p = make_var_expr("p");
  FuncDef* fn = make_func("inc", false, {{"p", TYPE_INT}}, TYPE_INT,
                          make_block({shadow_p, make_expr_stmt(read_local_p)}));
  AddFunc(fn);

  ExpectSemanticOk();
  ASSERT_EQ(fn->sym->data.func.local_count, 2u);
  Symbol* param_sym = fn->sym->data.func.locals[0];
  VerifyVarExpr(read_param_p, param_sym, TYPE_INT);
  VerifyVarExpr(read_local_p, shadow_p->data.stmt_var_def.sym, TYPE_INT);
  EXPECT_NE(param_sym, shadow_p->data.stmt_var_def.sym);
}

TEST_F(VarDefinitions, VariableNamesAreCaseSensitiveInSameBlock) {
  StmtNode* lower = make_var_def(false, "value", TYPE_INT, make_int_expr(1));
  StmtNode* upper = make_var_def(false, "Value", TYPE_STRING, make_string_expr("one"));
  AddFunc(make_func("main", true, {}, TYPE_UNIT, make_block({lower, upper})));

  ExpectSemanticOk();
  VerifyVarDefPostconditions(lower, TYPE_INT, false);
  VerifyVarDefPostconditions(upper, TYPE_STRING, false);
  EXPECT_NE(lower->data.stmt_var_def.sym, upper->data.stmt_var_def.sym);
}

TEST_F(VarDefinitions, ExplicitIntWithDoubleInitReturnsTypeError) {
  StmtNode* s = make_var_def(false, "x", TYPE_INT, make_double_expr(3.14));
  AddFunc(make_func("main", true, {}, TYPE_UNIT, make_block({s})));

  ExpectSemanticError(ERR_TYPE);
}

TEST_F(VarDefinitions, ExplicitTypeMismatchStringToIntReturnsTypeError) {
  StmtNode* s = make_var_def(true, "x", TYPE_INT, make_string_expr("123"));
  AddFunc(make_func("main", true, {}, TYPE_UNIT, make_block({s})));

  ExpectSemanticError(ERR_TYPE);
}

TEST_F(VarDefinitions, ExplicitTypeMismatchIntToStringReturnsTypeError) {
  StmtNode* s = make_var_def(false, "x", TYPE_STRING, make_int_expr(123));
  AddFunc(make_func("main", true, {}, TYPE_UNIT, make_block({s})));

  ExpectSemanticError(ERR_TYPE);
}

TEST_F(VarDefinitions, ExplicitTypeMismatchStringToDoubleReturnsTypeError) {
  StmtNode* s = make_var_def(false, "x", TYPE_DOUBLE, make_string_expr("3.14"));
  AddFunc(make_func("main", true, {}, TYPE_UNIT, make_block({s})));

  ExpectSemanticError(ERR_TYPE);
}

TEST_F(VarDefinitions, ExplicitTypeMismatchUnitToIntReturnsTypeError) {
  StmtNode* s = make_var_def(false, "x", TYPE_INT, make_unit_expr());
  AddFunc(make_func("main", true, {}, TYPE_UNIT, make_block({s})));

  ExpectSemanticError(ERR_TYPE);
}

TEST_F(VarDefinitions, ExplicitTypeMismatchIntToUnitReturnsTypeError) {
  StmtNode* s = make_var_def(false, "x", TYPE_UNIT, make_int_expr(1));
  AddFunc(make_func("main", true, {}, TYPE_UNIT, make_block({s})));

  ExpectSemanticError(ERR_TYPE);
}

TEST_F(VarDefinitions, InitTypeUnknownImplicitVarReturnsInternal) {
  StmtNode* s = make_var_def(false, "x", TYPE_UNKNOWN, make_typed_expr(TYPE_UNKNOWN));
  AddFunc(make_func("main", true, {}, TYPE_UNIT, make_block({s})));

  ExpectSemanticError(ERR_INTERNAL);
}

TEST_F(VarDefinitions, InitTypeUnknownExplicitVarReturnsInternal) {
  StmtNode* s = make_var_def(false, "x", TYPE_INT, make_typed_expr(TYPE_UNKNOWN));
  AddFunc(make_func("main", true, {}, TYPE_UNIT, make_block({s})));

  ExpectSemanticError(ERR_INTERNAL);
}

TEST_F(VarDefinitions, InitTypeAnyImplicitVarReturnsInternal) {
  StmtNode* s = make_var_def(true, "x", TYPE_UNKNOWN, make_typed_expr(TYPE_ANY));
  AddFunc(make_func("main", true, {}, TYPE_UNIT, make_block({s})));

  ExpectSemanticError(ERR_INTERNAL);
}

TEST_F(VarDefinitions, InitTypeAnyExplicitVarReturnsInternal) {
  StmtNode* s = make_var_def(true, "x", TYPE_STRING, make_typed_expr(TYPE_ANY));
  AddFunc(make_func("main", true, {}, TYPE_UNIT, make_block({s})));

  ExpectSemanticError(ERR_INTERNAL);
}

TEST_F(VarDefinitions, RedefinitionInSameBlockReturnsRedef) {
  StmtNode* s1 = make_var_def(false, "x", TYPE_INT, make_int_expr(1));
  StmtNode* s2 = make_var_def(true, "x", TYPE_STRING, make_string_expr("dup"));
  AddFunc(make_func("main", true, {}, TYPE_UNIT, make_block({s1, s2})));

  ExpectSemanticError(ERR_REDEF);
}

TEST_F(VarDefinitions, ShadowingFunctionParamInTopLevelBodySucceeds) {
  AddFunc(make_minimal_main());

  StmtNode* shadow_p = make_var_def(true, "p", TYPE_STRING, make_string_expr("shadow"));
  StmtNode* assign_p = make_assign("p", make_string_expr("updated"));
  FuncDef* helper =
      make_func("helper", false, {{"p", TYPE_INT}}, TYPE_UNIT, make_block({shadow_p, assign_p}));
  AddFunc(helper);

  ExpectSemanticOk();
  VerifyVarDefPostconditions(shadow_p, TYPE_STRING, true);

  EXPECT_EQ(assign_p->data.stmt_assign.sym, shadow_p->data.stmt_var_def.sym);

  ASSERT_NE(helper->sym, nullptr);
  ASSERT_EQ(helper->sym->data.func.local_count, 2u);
  Symbol* param_sym = helper->sym->data.func.locals[0];
  ASSERT_NE(param_sym, nullptr);
  EXPECT_TRUE(param_sym->data.var.is_param);
  EXPECT_EQ(param_sym->data.var.type, TYPE_INT);
  EXPECT_NE(shadow_p->data.stmt_var_def.sym, param_sym);
  EXPECT_NE(assign_p->data.stmt_assign.sym, param_sym);
  EXPECT_EQ(helper->sym->data.func.locals[1], shadow_p->data.stmt_var_def.sym);
}

TEST_F(VarDefinitions, ShadowingOuterVarInNestedBlocksSucceeds) {
  StmtNode* outer_x = make_var_def(false, "x", TYPE_INT, make_int_expr(1));
  StmtNode* then_x = make_var_def(true, "x", TYPE_STRING, make_string_expr("then"));
  StmtNode* else_x = make_var_def(false, "x", TYPE_DOUBLE, make_double_expr(2.0));
  StmtNode* while_x = make_var_def(true, "x", TYPE_UNIT, make_unit_expr());

  StmtNode* if_stmt = make_if(make_bool_cond(), make_block({then_x}), make_block({else_x}));
  StmtNode* while_stmt = make_while(make_bool_cond(), make_block({while_x}));

  AddFunc(make_func("main", true, {}, TYPE_UNIT, make_block({outer_x, if_stmt, while_stmt})));

  ExpectSemanticOk();
  VerifyVarDefPostconditions(outer_x, TYPE_INT, false);
  VerifyVarDefPostconditions(then_x, TYPE_STRING, true);
  VerifyVarDefPostconditions(else_x, TYPE_DOUBLE, false);
  VerifyVarDefPostconditions(while_x, TYPE_UNIT, true);

  EXPECT_NE(outer_x->data.stmt_var_def.sym, then_x->data.stmt_var_def.sym);
  EXPECT_NE(outer_x->data.stmt_var_def.sym, else_x->data.stmt_var_def.sym);
  EXPECT_NE(outer_x->data.stmt_var_def.sym, while_x->data.stmt_var_def.sym);
  EXPECT_NE(then_x->data.stmt_var_def.sym, else_x->data.stmt_var_def.sym);
}

TEST_F(VarDefinitions, ShadowingFunctionParamInNestedBlockSucceeds) {
  AddFunc(make_minimal_main());

  StmtNode* inner_p = make_var_def(true, "p", TYPE_STRING, make_string_expr("shadow"));
  StmtNode* assign_inner_p = make_assign("p", make_string_expr("updated"));
  StmtNode* if_stmt = make_if(make_bool_cond(), make_block({inner_p, assign_inner_p}),
                              make_block({make_expr_stmt(make_unit_expr())}));

  AddFunc(make_func("helper", false, {{"p", TYPE_INT}}, TYPE_UNIT, make_block({if_stmt})));

  ExpectSemanticOk();
  VerifyVarDefPostconditions(inner_p, TYPE_STRING, true);
  EXPECT_EQ(assign_inner_p->data.stmt_assign.sym, inner_p->data.stmt_var_def.sym);
}

// ============================================================================
// 5. Assignments
// ============================================================================

TEST_F(Assignments, AssignMatchingTypesToMutableVars) {
  StmtNode* v_int = make_var_def(true, "a", TYPE_UNKNOWN, make_int_expr(1));
  StmtNode* v_dbl = make_var_def(true, "b", TYPE_UNKNOWN, make_double_expr(1.0));
  StmtNode* v_str = make_var_def(true, "c", TYPE_UNKNOWN, make_string_expr("a"));
  StmtNode* v_unit = make_var_def(true, "d", TYPE_UNKNOWN, make_unit_expr());

  ExprNode* rhs_int = make_int_expr(2);
  ExprNode* rhs_dbl = make_double_expr(2.5);
  ExprNode* rhs_str = make_string_expr("b");
  ExprNode* rhs_unit = make_unit_expr();

  StmtNode* a_int = make_assign("a", rhs_int);
  StmtNode* a_dbl = make_assign("b", rhs_dbl);
  StmtNode* a_str = make_assign("c", rhs_str);
  StmtNode* a_unit = make_assign("d", rhs_unit);

  AddFunc(make_func("main", true, {}, TYPE_UNIT,
                    make_block({v_int, v_dbl, v_str, v_unit, a_int, a_dbl, a_str, a_unit})));

  ExpectSemanticOk();
  EXPECT_EQ(a_int->data.stmt_assign.sym, v_int->data.stmt_var_def.sym);
  EXPECT_EQ(a_dbl->data.stmt_assign.sym, v_dbl->data.stmt_var_def.sym);
  EXPECT_EQ(a_str->data.stmt_assign.sym, v_str->data.stmt_var_def.sym);
  EXPECT_EQ(a_unit->data.stmt_assign.sym, v_unit->data.stmt_var_def.sym);
  EXPECT_EQ(a_int->data.stmt_assign.value, rhs_int);
  EXPECT_EQ(a_dbl->data.stmt_assign.value, rhs_dbl);
}

TEST_F(Assignments, AssignFromVariablesAndExpressions) {
  StmtNode* v_i = make_var_def(true, "i", TYPE_INT, make_int_expr(1));
  StmtNode* v_d = make_var_def(true, "d", TYPE_DOUBLE, make_double_expr(1.0));
  StmtNode* v_s = make_var_def(true, "s", TYPE_STRING, make_string_expr("a"));

  ExprNode* read_i_self = make_var_expr("i");
  StmtNode* a_self = make_assign("i", make_binary_expr(OP_ADD, read_i_self, make_int_expr(2)));
  ExprNode* read_i_widen = make_var_expr("i");
  StmtNode* a_widen = make_assign("d", read_i_widen);
  StmtNode* a_concat =
      make_assign("s", make_binary_expr(OP_ADD, make_var_expr("s"), make_string_expr("b")));

  AddFunc(make_func("main", true, {}, TYPE_UNIT,
                    make_block({v_i, v_d, v_s, a_self, a_widen, a_concat})));

  ExpectSemanticOk();
  VerifyVarExpr(read_i_self, v_i->data.stmt_var_def.sym, TYPE_INT);
  VerifyVarExpr(read_i_widen, v_i->data.stmt_var_def.sym, TYPE_INT);
  VerifyIntToDoubleWrap(a_widen->data.stmt_assign.value, read_i_widen);
  EXPECT_EQ(a_concat->data.stmt_assign.value->type, TYPE_STRING);
}

TEST_F(Assignments, AssignUndefinedVarInRhsReturnsUndef) {
  StmtNode* v = make_var_def(true, "x", TYPE_INT, make_int_expr(1));
  StmtNode* a = make_assign("x", make_var_expr("missing"));
  AddFunc(make_func("main", true, {}, TYPE_UNIT, make_block({v, a})));

  ExpectSemanticError(ERR_UNDEF);
}

TEST_F(Assignments, AssignIncompatibleVariableTypeReturnsTypeError) {
  StmtNode* v_i = make_var_def(true, "i", TYPE_INT, make_int_expr(1));
  StmtNode* v_s = make_var_def(false, "s", TYPE_STRING, make_string_expr("text"));
  StmtNode* a = make_assign("i", make_var_expr("s"));
  AddFunc(make_func("main", true, {}, TYPE_UNIT, make_block({v_i, v_s, a})));

  ExpectSemanticError(ERR_TYPE);
}

TEST_F(Assignments, AssignToImmutableValReturnsImmutable) {
  StmtNode* v = make_var_def(false, "x", TYPE_INT, make_int_expr(1));
  StmtNode* a = make_assign("x", make_int_expr(2));
  AddFunc(make_func("main", true, {}, TYPE_UNIT, make_block({v, a})));

  ExpectSemanticError(ERR_IMMUTABLE);
}

TEST_F(Assignments, AssignToFunctionParamReturnsImmutable) {
  AddFunc(make_minimal_main());
  StmtNode* a = make_assign("p", make_int_expr(10));
  AddFunc(make_func("f", false, {{"p", TYPE_INT}}, TYPE_UNIT, make_block({a})));

  ExpectSemanticError(ERR_IMMUTABLE);
}

TEST_F(Assignments, AssignToUndefinedVarReturnsUndef) {
  StmtNode* a = make_assign("missing", make_int_expr(1));
  AddFunc(make_func("main", true, {}, TYPE_UNIT, make_block({a})));

  ExpectSemanticError(ERR_UNDEF);
}

TEST_F(Assignments, AssignBeforeDeclarationInSameBlockReturnsUndef) {
  StmtNode* a = make_assign("x", make_int_expr(1));
  StmtNode* v = make_var_def(true, "x", TYPE_INT, make_int_expr(0));
  AddFunc(make_func("main", true, {}, TYPE_UNIT, make_block({a, v})));

  ExpectSemanticError(ERR_UNDEF);
}

TEST_F(Assignments, AssignToOutOfScopeInnerVarReturnsUndef) {
  StmtNode* inner_v = make_var_def(true, "scoped", TYPE_INT, make_int_expr(1));
  StmtNode* if_stmt = make_if(make_bool_cond(), make_block({inner_v}),
                              make_block({make_expr_stmt(make_unit_expr())}));
  StmtNode* bad_assign = make_assign("scoped", make_int_expr(2));

  AddFunc(make_func("main", true, {}, TYPE_UNIT, make_block({if_stmt, bad_assign})));

  ExpectSemanticError(ERR_UNDEF);
}

TEST_F(Assignments, AssignIntToDoubleVarWidensExpression) {
  StmtNode* v = make_var_def(true, "d", TYPE_DOUBLE, make_double_expr(1.5));
  ExprNode* orig_int = make_int_expr(9);
  StmtNode* a = make_assign("d", orig_int);

  AddFunc(make_func("main", true, {}, TYPE_UNIT, make_block({v, a})));

  ExpectSemanticOk();
  EXPECT_EQ(a->data.stmt_assign.sym, v->data.stmt_var_def.sym);
  VerifyIntToDoubleWrap(a->data.stmt_assign.value, orig_int);
}

TEST_F(Assignments, AssignDoubleToIntVarReturnsTypeError) {
  StmtNode* v = make_var_def(true, "i", TYPE_INT, make_int_expr(1));
  StmtNode* a = make_assign("i", make_double_expr(2.5));
  AddFunc(make_func("main", true, {}, TYPE_UNIT, make_block({v, a})));

  ExpectSemanticError(ERR_TYPE);
}

TEST_F(Assignments, AssignStringToIntVarReturnsTypeError) {
  StmtNode* v = make_var_def(true, "i", TYPE_INT, make_int_expr(1));
  StmtNode* a = make_assign("i", make_string_expr("nope"));
  AddFunc(make_func("main", true, {}, TYPE_UNIT, make_block({v, a})));

  ExpectSemanticError(ERR_TYPE);
}

TEST_F(Assignments, AssignUnknownTypeValueReturnsInternal) {
  StmtNode* v = make_var_def(true, "i", TYPE_INT, make_int_expr(1));
  StmtNode* a = make_assign("i", make_typed_expr(TYPE_UNKNOWN));
  AddFunc(make_func("main", true, {}, TYPE_UNIT, make_block({v, a})));

  ExpectSemanticError(ERR_INTERNAL);
}

TEST_F(Assignments, AssignAnyTypeValueReturnsInternal) {
  StmtNode* v = make_var_def(true, "s", TYPE_STRING, make_string_expr("a"));
  StmtNode* a = make_assign("s", make_typed_expr(TYPE_ANY));
  AddFunc(make_func("main", true, {}, TYPE_UNIT, make_block({v, a})));

  ExpectSemanticError(ERR_INTERNAL);
}

TEST_F(Assignments, AssignOuterMutableVarFromNestedScope) {
  StmtNode* outer_v = make_var_def(true, "counter", TYPE_INT, make_int_expr(0));
  StmtNode* inner_assign = make_assign("counter", make_int_expr(1));
  StmtNode* loop = make_while(make_bool_cond(), make_block({inner_assign}));

  AddFunc(make_func("main", true, {}, TYPE_UNIT, make_block({outer_v, loop})));

  ExpectSemanticOk();
  EXPECT_EQ(inner_assign->data.stmt_assign.sym, outer_v->data.stmt_var_def.sym);
}

TEST_F(Assignments, ShadowedVarAssignmentTargetsInnermostSymbol) {
  StmtNode* outer_x = make_var_def(true, "x", TYPE_INT, make_int_expr(1));
  StmtNode* inner_x = make_var_def(true, "x", TYPE_STRING, make_string_expr("inner"));
  StmtNode* inner_assign = make_assign("x", make_string_expr("updated"));
  StmtNode* outer_assign = make_assign("x", make_int_expr(2));

  StmtNode* if_stmt = make_if(make_bool_cond(), make_block({inner_x, inner_assign}),
                              make_block({make_expr_stmt(make_unit_expr())}));

  AddFunc(make_func("main", true, {}, TYPE_UNIT, make_block({outer_x, if_stmt, outer_assign})));

  ExpectSemanticOk();
  ASSERT_NE(outer_x->data.stmt_var_def.sym, nullptr);
  ASSERT_NE(inner_x->data.stmt_var_def.sym, nullptr);
  EXPECT_NE(outer_x->data.stmt_var_def.sym, inner_x->data.stmt_var_def.sym);
  EXPECT_EQ(inner_assign->data.stmt_assign.sym, inner_x->data.stmt_var_def.sym);
  EXPECT_EQ(outer_assign->data.stmt_assign.sym, outer_x->data.stmt_var_def.sym);
}

TEST_F(Assignments, ShadowingValWithInnerVarAllowsInnerAssign) {
  StmtNode* outer_val = make_var_def(false, "x", TYPE_INT, make_int_expr(1));
  StmtNode* inner_var = make_var_def(true, "x", TYPE_INT, make_int_expr(2));
  StmtNode* inner_assign = make_assign("x", make_int_expr(3));

  StmtNode* if_stmt = make_if(make_bool_cond(), make_block({inner_var, inner_assign}),
                              make_block({make_expr_stmt(make_unit_expr())}));

  AddFunc(make_func("main", true, {}, TYPE_UNIT, make_block({outer_val, if_stmt})));

  ExpectSemanticOk();
  EXPECT_EQ(inner_assign->data.stmt_assign.sym, inner_var->data.stmt_var_def.sym);
  EXPECT_NE(inner_assign->data.stmt_assign.sym, outer_val->data.stmt_var_def.sym);
}

TEST_F(Assignments, ShadowingVarWithInnerValForbidsInnerAssign) {
  StmtNode* outer_var = make_var_def(true, "x", TYPE_INT, make_int_expr(1));
  StmtNode* inner_val = make_var_def(false, "x", TYPE_INT, make_int_expr(2));
  StmtNode* bad_assign = make_assign("x", make_int_expr(3));

  StmtNode* if_stmt = make_if(make_bool_cond(), make_block({inner_val, bad_assign}),
                              make_block({make_expr_stmt(make_unit_expr())}));

  AddFunc(make_func("main", true, {}, TYPE_UNIT, make_block({outer_var, if_stmt})));

  ExpectSemanticError(ERR_IMMUTABLE);
}

// ============================================================================
// 6. ReturnStatements
// ============================================================================

TEST_F(ReturnStatements, StandaloneReturnInImplicitFuncReturnsTypeError) {
  AddFunc(make_func("main", true, {}, TYPE_UNKNOWN, make_block({make_return(nullptr)})));
  ExpectSemanticError(ERR_TYPE);
}

TEST_F(ReturnStatements, ValueReturnInImplicitFuncReturnsTypeError) {
  AddFunc(make_minimal_main());
  AddFunc(make_func("f", false, {}, TYPE_UNKNOWN, make_block({make_return(make_int_expr(1))})));
  ExpectSemanticError(ERR_TYPE);
}

TEST_F(ReturnStatements, ReturnNestedInImplicitFuncReturnsTypeError) {
  AddFunc(make_minimal_main());
  StmtNode* if_stmt = make_if(make_bool_cond(), make_block({make_return(make_int_expr(1))}),
                              make_block({make_expr_stmt(make_unit_expr())}));
  AddFunc(make_func("f", false, {}, TYPE_UNKNOWN,
                    make_block({if_stmt, make_expr_stmt(make_unit_expr())})));

  ExpectSemanticError(ERR_TYPE);
}

TEST_F(ReturnStatements, ReturnNestedInWhileInImplicitFuncReturnsTypeError) {
  AddFunc(make_minimal_main());
  StmtNode* loop = make_while(make_bool_cond(), make_block({make_return(make_int_expr(1))}));
  AddFunc(make_func("f", false, {}, TYPE_UNKNOWN, make_block({loop})));

  ExpectSemanticError(ERR_TYPE);
}

TEST_F(ReturnStatements, StandaloneReturnInExplicitUnitSucceeds) {
  FuncDef* fn = make_func("main", true, {}, TYPE_UNIT, make_block({make_return(nullptr)}));
  AddFunc(fn);

  ExpectSemanticOk();
  VerifyFunctionPostconditions(fn, TYPE_UNIT, true);
}

TEST_F(ReturnStatements, StandaloneReturnInExplicitIntReturnsTypeError) {
  AddFunc(make_minimal_main());
  AddFunc(make_func("f", false, {}, TYPE_INT, make_block({make_return(nullptr)})));
  ExpectSemanticError(ERR_TYPE);
}

TEST_F(ReturnStatements, StandaloneReturnInExplicitDoubleReturnsTypeError) {
  AddFunc(make_minimal_main());
  AddFunc(make_func("f", false, {}, TYPE_DOUBLE, make_block({make_return(nullptr)})));
  ExpectSemanticError(ERR_TYPE);
}

TEST_F(ReturnStatements, StandaloneReturnInExplicitStringReturnsTypeError) {
  AddFunc(make_minimal_main());
  AddFunc(make_func("f", false, {}, TYPE_STRING, make_block({make_return(nullptr)})));
  ExpectSemanticError(ERR_TYPE);
}

TEST_F(ReturnStatements, ValueReturnInExplicitUnitDiscardsAllValidTypesWithoutWidening) {
  ExprNode* ret_int_expr = make_int_expr(42);
  StmtNode* ret_int = make_return(ret_int_expr);
  StmtNode* ret_dbl = make_return(make_double_expr(3.14));
  StmtNode* ret_str = make_return(make_string_expr("discarded"));
  StmtNode* ret_unit = make_return(make_unit_expr());

  FuncDef* f1 = make_func("u1", false, {}, TYPE_UNIT, make_block({ret_int}));
  FuncDef* f2 = make_func("u2", false, {}, TYPE_UNIT, make_block({ret_dbl}));
  FuncDef* f3 = make_func("u3", false, {}, TYPE_UNIT, make_block({ret_str}));
  FuncDef* f4 = make_func("u4", false, {}, TYPE_UNIT, make_block({ret_unit}));

  AddFunc(make_minimal_main());
  AddFunc(f1);
  AddFunc(f2);
  AddFunc(f3);
  AddFunc(f4);

  ExpectSemanticOk();
  EXPECT_EQ(ret_int->data.stmt_return.value, ret_int_expr);
  EXPECT_EQ(ret_int->data.stmt_return.value->kind, KIND_INT);
  VerifyFunctionPostconditions(f1, TYPE_UNIT, true);
  VerifyFunctionPostconditions(f2, TYPE_UNIT, true);
  VerifyFunctionPostconditions(f3, TYPE_UNIT, true);
  VerifyFunctionPostconditions(f4, TYPE_UNIT, true);
}

TEST_F(ReturnStatements, ValueReturnInExplicitUnitRejectsUnknownType) {
  AddFunc(make_func("main", true, {}, TYPE_UNIT,
                    make_block({make_return(make_typed_expr(TYPE_UNKNOWN))})));
  ExpectSemanticError(ERR_INTERNAL);
}

TEST_F(ReturnStatements, ValueReturnInExplicitUnitRejectsAnyType) {
  AddFunc(
      make_func("main", true, {}, TYPE_UNIT, make_block({make_return(make_typed_expr(TYPE_ANY))})));
  ExpectSemanticError(ERR_INTERNAL);
}

TEST_F(ReturnStatements, ValueReturnInExplicitNonUnitExactMatchSucceeds) {
  FuncDef* fi = make_func("fi", false, {}, TYPE_INT, make_block({make_return(make_int_expr(1))}));
  FuncDef* fd =
      make_func("fd", false, {}, TYPE_DOUBLE, make_block({make_return(make_double_expr(1.5))}));
  FuncDef* fs =
      make_func("fs", false, {}, TYPE_STRING, make_block({make_return(make_string_expr("ok"))}));

  AddFunc(make_minimal_main());
  AddFunc(fi);
  AddFunc(fd);
  AddFunc(fs);

  ExpectSemanticOk();
  VerifyFunctionPostconditions(fi, TYPE_INT, true);
  VerifyFunctionPostconditions(fd, TYPE_DOUBLE, true);
  VerifyFunctionPostconditions(fs, TYPE_STRING, true);
}

TEST_F(ReturnStatements, ValueReturnOfParamWidensIntToDouble) {
  ExprNode* param_read = make_var_expr("p");
  StmtNode* ret = make_return(param_read);
  FuncDef* fd = make_func("promote", false, {{"p", TYPE_INT}}, TYPE_DOUBLE, make_block({ret}));

  AddFunc(make_minimal_main());
  AddFunc(fd);

  ExpectSemanticOk();
  ASSERT_EQ(fd->sym->data.func.local_count, 1u);
  VerifyVarExpr(param_read, fd->sym->data.func.locals[0], TYPE_INT);
  VerifyIntToDoubleWrap(ret->data.stmt_return.value, param_read);
}

TEST_F(ReturnStatements, ValueReturnOfUndefinedVarReturnsUndef) {
  AddFunc(make_minimal_main());
  AddFunc(make_func("f", false, {}, TYPE_INT, make_block({make_return(make_var_expr("missing"))})));
  ExpectSemanticError(ERR_UNDEF);
}

TEST_F(ReturnStatements, ValueReturnInExplicitDoubleWidensInt) {
  ExprNode* orig_int = make_int_expr(100);
  StmtNode* ret = make_return(orig_int);
  FuncDef* fd = make_func("toDouble", false, {}, TYPE_DOUBLE, make_block({ret}));

  AddFunc(make_minimal_main());
  AddFunc(fd);

  ExpectSemanticOk();
  VerifyIntToDoubleWrap(ret->data.stmt_return.value, orig_int);
  VerifyFunctionPostconditions(fd, TYPE_DOUBLE, true);
}

TEST_F(ReturnStatements, EarlyReturnInsideWhileWidensIntToDouble) {
  ExprNode* inner_int = make_int_expr(5);
  StmtNode* inner_ret = make_return(inner_int);
  StmtNode* loop = make_while(make_bool_cond(), make_block({inner_ret}));
  FuncDef* fd = make_func("f", false, {}, TYPE_DOUBLE,
                          make_block({loop, make_return(make_double_expr(0.0))}));

  AddFunc(make_minimal_main());
  AddFunc(fd);

  ExpectSemanticOk();
  VerifyIntToDoubleWrap(inner_ret->data.stmt_return.value, inner_int);
}

TEST_F(ReturnStatements, EarlyReturnWithWrongTypeInsideWhileReturnsTypeError) {
  StmtNode* loop = make_while(make_bool_cond(), make_block({make_return(make_string_expr("bad"))}));
  AddFunc(make_minimal_main());
  AddFunc(make_func("f", false, {}, TYPE_INT, make_block({loop, make_return(make_int_expr(0))})));

  ExpectSemanticError(ERR_TYPE);
}

TEST_F(ReturnStatements, ValueReturnInExplicitIntRejectsDouble) {
  AddFunc(make_minimal_main());
  AddFunc(make_func("f", false, {}, TYPE_INT, make_block({make_return(make_double_expr(2.5))})));
  ExpectSemanticError(ERR_TYPE);
}

TEST_F(ReturnStatements, ValueReturnInExplicitStringRejectsInt) {
  AddFunc(make_minimal_main());
  AddFunc(make_func("f", false, {}, TYPE_STRING, make_block({make_return(make_int_expr(5))})));
  ExpectSemanticError(ERR_TYPE);
}

TEST_F(ReturnStatements, ValueReturnInExplicitIntRejectsUnit) {
  AddFunc(make_minimal_main());
  AddFunc(make_func("f", false, {}, TYPE_INT, make_block({make_return(make_unit_expr())})));
  ExpectSemanticError(ERR_TYPE);
}

TEST_F(ReturnStatements, UnreachableCodeAfterReturnReportsUndef) {
  AddFunc(make_func("main", true, {}, TYPE_UNIT,
                    make_block({make_return(nullptr), make_assign("ghost", make_int_expr(1))})));
  ExpectSemanticError(ERR_UNDEF);
}

TEST_F(ReturnStatements, UnreachableExprReadAfterReturnReportsUndef) {
  AddFunc(make_func("main", true, {}, TYPE_UNIT,
                    make_block({make_return(nullptr), make_expr_stmt(make_var_expr("ghost"))})));
  ExpectSemanticError(ERR_UNDEF);
}

TEST_F(ReturnStatements, UnreachableExprAfterReturnReportsTypeError) {
  AddFunc(make_func(
      "main", true, {}, TYPE_UNIT,
      make_block({make_return(nullptr), make_expr_stmt(make_binary_expr(
                                            OP_ADD, make_int_expr(1), make_string_expr("bad")))})));
  ExpectSemanticError(ERR_TYPE);
}

TEST_F(ReturnStatements, UnreachableCodeAfterReturnReportsImmutable) {
  AddFunc(make_func("main", true, {}, TYPE_UNIT,
                    make_block({make_var_def(false, "c", TYPE_INT, make_int_expr(1)),
                                make_return(nullptr), make_assign("c", make_int_expr(2))})));
  ExpectSemanticError(ERR_IMMUTABLE);
}

TEST_F(ReturnStatements, UnreachableCodeAfterReturnReportsTypeError) {
  AddFunc(make_minimal_main());
  AddFunc(make_func("f", false, {}, TYPE_INT,
                    make_block({make_return(make_int_expr(1)),
                                make_var_def(false, "bad", TYPE_INT, make_string_expr("oops"))})));
  ExpectSemanticError(ERR_TYPE);
}

TEST_F(ReturnStatements, UnreachableCodeAfterReturnReportsRedef) {
  AddFunc(make_func(
      "main", true, {}, TYPE_UNIT,
      make_block({make_var_def(false, "x", TYPE_INT, make_int_expr(1)), make_return(nullptr),
                  make_var_def(false, "x", TYPE_INT, make_int_expr(2))})));
  ExpectSemanticError(ERR_REDEF);
}

TEST_F(ReturnStatements, ValidUnreachableCodeAfterReturnInUnitFuncSucceeds) {
  StmtNode* dead_var = make_var_def(true, "dead", TYPE_UNKNOWN, make_int_expr(7));
  StmtNode* dead_assign = make_assign("dead", make_int_expr(8));
  AddFunc(make_func("main", true, {}, TYPE_UNIT,
                    make_block({make_return(nullptr), dead_var, dead_assign})));

  ExpectSemanticOk();
  VerifyVarDefPostconditions(dead_var, TYPE_INT, true);
  EXPECT_EQ(dead_assign->data.stmt_assign.sym, dead_var->data.stmt_var_def.sym);
}

// ============================================================================
// 7. ControlFlowAndScoping
// ============================================================================

TEST_F(ControlFlowAndScoping, IfConditionAcceptsBoolean) {
  StmtNode* if_stmt = make_if(make_bool_cond(), make_block({make_expr_stmt(make_unit_expr())}),
                              make_block({make_expr_stmt(make_unit_expr())}));
  AddFunc(make_func("main", true, {}, TYPE_UNIT, make_block({if_stmt})));

  ExpectSemanticOk();
}

TEST_F(ControlFlowAndScoping, IfConditionAcceptsVariableComparisonsAndWidens) {
  StmtNode* v_i = make_var_def(false, "i", TYPE_INT, make_int_expr(3));
  StmtNode* v_d = make_var_def(false, "d", TYPE_DOUBLE, make_double_expr(3.5));
  ExprNode* read_i = make_var_expr("i");
  ExprNode* read_d = make_var_expr("d");
  ExprNode* cond = make_binary_expr(OP_LE, read_i, read_d);
  StmtNode* if_stmt = make_if(cond, make_block({make_expr_stmt(make_unit_expr())}),
                              make_block({make_expr_stmt(make_unit_expr())}));

  AddFunc(make_func("main", true, {}, TYPE_UNIT, make_block({v_i, v_d, if_stmt})));

  ExpectSemanticOk();
  EXPECT_EQ(cond->type, TYPE_BOOLEAN);
  VerifyVarExpr(read_i, v_i->data.stmt_var_def.sym, TYPE_INT);
  VerifyVarExpr(read_d, v_d->data.stmt_var_def.sym, TYPE_DOUBLE);
  VerifyIntToDoubleWrap(cond->data.kind_binary.left_operand, read_i);
}

TEST_F(ControlFlowAndScoping, IfConditionRejectsNonBooleanTypes) {
  const DataType invalid_types[] = {TYPE_INT,  TYPE_DOUBLE,  TYPE_STRING,
                                    TYPE_UNIT, TYPE_UNKNOWN, TYPE_ANY};
  for (DataType dt : invalid_types) {
    Program* prog = nullptr;
    ASSERT_EQ(ast_program_create(&prog), ERR_OK);
    StmtNode* if_stmt = make_if(make_typed_expr(dt), make_block({make_expr_stmt(make_unit_expr())}),
                                make_block({make_expr_stmt(make_unit_expr())}));
    ASSERT_EQ(
        ast_program_add_func(prog, make_func("main", true, {}, TYPE_UNIT, make_block({if_stmt}))),
        ERR_OK);

    SymTable* out = nullptr;
    EXPECT_EQ(statement_semantic(prog, &out), ERR_TYPE) << "DataType=" << dt;
    EXPECT_EQ(out, nullptr);
    if (out != nullptr) {
      symtable_destroy(out);
    }
    ast_program_destroy(prog);
  }
}

TEST_F(ControlFlowAndScoping, IfConditionRejectsArithmeticExprAndNonBoolVar) {
  StmtNode* v_i = make_var_def(false, "i", TYPE_INT, make_int_expr(1));
  StmtNode* if_stmt = make_if(make_binary_expr(OP_ADD, make_var_expr("i"), make_int_expr(1)),
                              make_block({make_expr_stmt(make_unit_expr())}),
                              make_block({make_expr_stmt(make_unit_expr())}));
  AddFunc(make_func("main", true, {}, TYPE_UNIT, make_block({v_i, if_stmt})));

  ExpectSemanticError(ERR_TYPE);
}

TEST_F(ControlFlowAndScoping, IfConditionWithUndefinedVarReturnsUndef) {
  StmtNode* if_stmt = make_if(make_binary_expr(OP_LT, make_var_expr("missing"), make_int_expr(5)),
                              make_block({make_expr_stmt(make_unit_expr())}),
                              make_block({make_expr_stmt(make_unit_expr())}));
  AddFunc(make_func("main", true, {}, TYPE_UNIT, make_block({if_stmt})));

  ExpectSemanticError(ERR_UNDEF);
}

TEST_F(ControlFlowAndScoping, WhileConditionAcceptsBoolean) {
  StmtNode* w = make_while(make_bool_cond(), make_block({make_expr_stmt(make_unit_expr())}));
  AddFunc(make_func("main", true, {}, TYPE_UNIT, make_block({w})));

  ExpectSemanticOk();
}

TEST_F(ControlFlowAndScoping, WhileConditionRejectsNonBooleanTypes) {
  const DataType invalid_types[] = {TYPE_INT,  TYPE_DOUBLE,  TYPE_STRING,
                                    TYPE_UNIT, TYPE_UNKNOWN, TYPE_ANY};
  for (DataType dt : invalid_types) {
    Program* prog = nullptr;
    ASSERT_EQ(ast_program_create(&prog), ERR_OK);
    StmtNode* w = make_while(make_typed_expr(dt), make_block({make_expr_stmt(make_unit_expr())}));
    ASSERT_EQ(ast_program_add_func(prog, make_func("main", true, {}, TYPE_UNIT, make_block({w}))),
              ERR_OK);

    SymTable* out = nullptr;
    EXPECT_EQ(statement_semantic(prog, &out), ERR_TYPE) << "DataType=" << dt;
    EXPECT_EQ(out, nullptr);
    if (out != nullptr) {
      symtable_destroy(out);
    }
    ast_program_destroy(prog);
  }
}

TEST_F(ControlFlowAndScoping, WhileConditionWithUndefinedVarReturnsUndef) {
  StmtNode* w = make_while(make_binary_expr(OP_GT, make_var_expr("missing"), make_int_expr(0)),
                           make_block({make_expr_stmt(make_unit_expr())}));
  AddFunc(make_func("main", true, {}, TYPE_UNIT, make_block({w})));

  ExpectSemanticError(ERR_UNDEF);
}

TEST_F(ControlFlowAndScoping, ThenAndElseBranchesHaveIndependentScopes) {
  StmtNode* then_v = make_var_def(true, "x", TYPE_INT, make_int_expr(1));
  StmtNode* then_a = make_assign("x", make_int_expr(2));
  StmtNode* else_v = make_var_def(true, "x", TYPE_STRING, make_string_expr("a"));
  StmtNode* else_a = make_assign("x", make_string_expr("b"));

  StmtNode* if_stmt =
      make_if(make_bool_cond(), make_block({then_v, then_a}), make_block({else_v, else_a}));
  AddFunc(make_func("main", true, {}, TYPE_UNIT, make_block({if_stmt})));

  ExpectSemanticOk();
  VerifyVarDefPostconditions(then_v, TYPE_INT, true);
  VerifyVarDefPostconditions(else_v, TYPE_STRING, true);
  EXPECT_NE(then_v->data.stmt_var_def.sym, else_v->data.stmt_var_def.sym);
  EXPECT_EQ(then_a->data.stmt_assign.sym, then_v->data.stmt_var_def.sym);
  EXPECT_EQ(else_a->data.stmt_assign.sym, else_v->data.stmt_var_def.sym);
}

TEST_F(ControlFlowAndScoping, ThenBranchVarNotVisibleInElseBranch) {
  StmtNode* if_stmt = make_if(
      make_bool_cond(), make_block({make_var_def(false, "onlyThen", TYPE_INT, make_int_expr(1))}),
      make_block({make_expr_stmt(make_var_expr("onlyThen"))}));
  AddFunc(make_func("main", true, {}, TYPE_UNIT, make_block({if_stmt})));

  ExpectSemanticError(ERR_UNDEF);
}

TEST_F(ControlFlowAndScoping, ElseBlockVariableDoesNotLeakOutside) {
  StmtNode* if_stmt =
      make_if(make_bool_cond(), make_block({make_expr_stmt(make_unit_expr())}),
              make_block({make_var_def(true, "leaked", TYPE_INT, make_int_expr(1))}));
  StmtNode* after = make_assign("leaked", make_int_expr(2));

  AddFunc(make_func("main", true, {}, TYPE_UNIT, make_block({if_stmt, after})));
  ExpectSemanticError(ERR_UNDEF);
}

TEST_F(ControlFlowAndScoping, WhileBodyVariableDoesNotLeakOutside) {
  StmtNode* w = make_while(make_bool_cond(),
                           make_block({make_var_def(true, "loopVar", TYPE_INT, make_int_expr(0))}));
  StmtNode* after = make_assign("loopVar", make_int_expr(1));

  AddFunc(make_func("main", true, {}, TYPE_UNIT, make_block({w, after})));
  ExpectSemanticError(ERR_UNDEF);
}

TEST_F(ControlFlowAndScoping, WhileBodyVariableNotVisibleInCondition) {
  StmtNode* w = make_while(make_binary_expr(OP_LT, make_var_expr("loopVar"), make_int_expr(10)),
                           make_block({make_var_def(true, "loopVar", TYPE_INT, make_int_expr(0))}));
  AddFunc(make_func("main", true, {}, TYPE_UNIT, make_block({w})));

  ExpectSemanticError(ERR_UNDEF);
}

TEST_F(ControlFlowAndScoping, VariableFromAnotherFunctionIsNotInScope) {
  FuncDef* other =
      make_func("other", false, {{"secret", TYPE_INT}}, TYPE_UNIT,
                make_block({make_var_def(false, "local", TYPE_INT, make_int_expr(1))}));
  FuncDef* main_fn =
      make_func("main", true, {}, TYPE_UNIT, make_block({make_expr_stmt(make_var_expr("local"))}));
  AddFunc(other);
  AddFunc(main_fn);

  ExpectSemanticError(ERR_UNDEF);
}

TEST_F(ControlFlowAndScoping, DeepNestedShadowingResolvesAndRestoresSymbols) {
  StmtNode* v0 = make_var_def(true, "x", TYPE_INT, make_int_expr(0));
  StmtNode* v1 = make_var_def(true, "x", TYPE_DOUBLE, make_double_expr(1.0));
  StmtNode* v2 = make_var_def(true, "x", TYPE_STRING, make_string_expr("lvl2"));

  ExprNode* r2 = make_var_expr("x");
  ExprNode* r1 = make_var_expr("x");
  ExprNode* r0 = make_var_expr("x");

  StmtNode* a2 = make_assign("x", make_string_expr("lvl2_upd"));
  StmtNode* a1 = make_assign("x", make_double_expr(1.5));
  StmtNode* a0 = make_assign("x", make_int_expr(9));

  StmtNode* inner_while = make_while(make_bool_cond(), make_block({v2, make_expr_stmt(r2), a2}));
  StmtNode* outer_if =
      make_if(make_bool_cond(), make_block({v1, inner_while, make_expr_stmt(r1), a1}),
              make_block({make_expr_stmt(make_unit_expr())}));

  AddFunc(
      make_func("main", true, {}, TYPE_UNIT, make_block({v0, outer_if, make_expr_stmt(r0), a0})));

  ExpectSemanticOk();
  ASSERT_NE(v0->data.stmt_var_def.sym, nullptr);
  ASSERT_NE(v1->data.stmt_var_def.sym, nullptr);
  ASSERT_NE(v2->data.stmt_var_def.sym, nullptr);

  EXPECT_NE(v0->data.stmt_var_def.sym, v1->data.stmt_var_def.sym);
  EXPECT_NE(v1->data.stmt_var_def.sym, v2->data.stmt_var_def.sym);
  EXPECT_NE(v0->data.stmt_var_def.sym, v2->data.stmt_var_def.sym);

  VerifyVarExpr(r2, v2->data.stmt_var_def.sym, TYPE_STRING);
  VerifyVarExpr(r1, v1->data.stmt_var_def.sym, TYPE_DOUBLE);
  VerifyVarExpr(r0, v0->data.stmt_var_def.sym, TYPE_INT);

  EXPECT_EQ(a2->data.stmt_assign.sym, v2->data.stmt_var_def.sym);
  EXPECT_EQ(a1->data.stmt_assign.sym, v1->data.stmt_var_def.sym);
  EXPECT_EQ(a0->data.stmt_assign.sym, v0->data.stmt_var_def.sym);
}

TEST_F(ControlFlowAndScoping, WhileBodyReturnDoesNotSatisfyNonUnitFunctionReturn) {
  AddFunc(make_minimal_main());
  StmtNode* w = make_while(make_bool_cond(), make_block({make_return(make_int_expr(1))}));
  AddFunc(make_func("f", false, {}, TYPE_INT, make_block({w})));

  ExpectSemanticError(ERR_TYPE);
}

TEST_F(ControlFlowAndScoping, WhileWithReturnFollowedByReturnInNonUnitSucceeds) {
  AddFunc(make_minimal_main());
  StmtNode* w = make_while(make_bool_cond(), make_block({make_return(make_int_expr(1))}));
  FuncDef* fn = make_func("f", false, {}, TYPE_INT, make_block({w, make_return(make_int_expr(0))}));
  AddFunc(fn);

  ExpectSemanticOk();
  VerifyFunctionPostconditions(fn, TYPE_INT, true);
}

TEST_F(ControlFlowAndScoping, WhileInImplicitFuncAlwaysProducesUnit) {
  AddFunc(make_minimal_main());
  // Even though loop body ends with an Int expression, while itself evaluates to Unit.
  StmtNode* w = make_while(make_bool_cond(), make_block({make_expr_stmt(make_int_expr(42))}));
  FuncDef* fn = make_func("f", false, {}, TYPE_UNKNOWN, make_block({w}));
  AddFunc(fn);

  ExpectSemanticOk();
  VerifyFunctionPostconditions(fn, TYPE_UNIT, false);
}

TEST_F(ControlFlowAndScoping, StandaloneExprStmtRejectsUnknownAndAny) {
  {
    Program* p = nullptr;
    ASSERT_EQ(ast_program_create(&p), ERR_OK);
    ASSERT_EQ(
        ast_program_add_func(p, make_func("main", true, {}, TYPE_UNIT,
                                          make_block({make_expr_stmt(make_typed_expr(TYPE_UNKNOWN)),
                                                      make_expr_stmt(make_unit_expr())}))),
        ERR_OK);
    SymTable* out = nullptr;
    EXPECT_EQ(statement_semantic(p, &out), ERR_INTERNAL);
    EXPECT_EQ(out, nullptr);
    if (out != nullptr) symtable_destroy(out);
    ast_program_destroy(p);
  }
  {
    Program* p = nullptr;
    ASSERT_EQ(ast_program_create(&p), ERR_OK);
    ASSERT_EQ(
        ast_program_add_func(p, make_func("main", true, {}, TYPE_UNIT,
                                          make_block({make_expr_stmt(make_typed_expr(TYPE_ANY)),
                                                      make_expr_stmt(make_unit_expr())}))),
        ERR_OK);
    SymTable* out = nullptr;
    EXPECT_EQ(statement_semantic(p, &out), ERR_INTERNAL);
    EXPECT_EQ(out, nullptr);
    if (out != nullptr) symtable_destroy(out);
    ast_program_destroy(p);
  }
}

// ============================================================================
// 8. ReturnTypeResolution
// ============================================================================

TEST_F(ReturnTypeResolution, ExplicitUnitDiscardsFinalExpressionsWithoutWidening) {
  ExprNode* final_int = make_int_expr(7);
  StmtNode* final_int_stmt = make_expr_stmt(final_int);

  FuncDef* u_int = make_func("uInt", false, {}, TYPE_UNIT, make_block({final_int_stmt}));
  FuncDef* u_dbl =
      make_func("uDbl", false, {}, TYPE_UNIT, make_block({make_expr_stmt(make_double_expr(1.5))}));
  FuncDef* u_str = make_func("uStr", false, {}, TYPE_UNIT,
                             make_block({make_expr_stmt(make_string_expr("abc"))}));
  FuncDef* u_unit =
      make_func("uUnit", false, {}, TYPE_UNIT, make_block({make_expr_stmt(make_unit_expr())}));

  AddFunc(make_minimal_main());
  AddFunc(u_int);
  AddFunc(u_dbl);
  AddFunc(u_str);
  AddFunc(u_unit);

  ExpectSemanticOk();
  EXPECT_EQ(final_int_stmt->data.stmt_expr.expr, final_int);
  EXPECT_EQ(final_int_stmt->data.stmt_expr.expr->kind, KIND_INT);
  VerifyFunctionPostconditions(u_int, TYPE_UNIT, true);
  VerifyFunctionPostconditions(u_dbl, TYPE_UNIT, true);
  VerifyFunctionPostconditions(u_str, TYPE_UNIT, true);
  VerifyFunctionPostconditions(u_unit, TYPE_UNIT, true);
}

TEST_F(ReturnTypeResolution, ExplicitUnitSucceedsWithVarDefAssignWhileAndIf) {
  StmtNode* vd = make_var_def(true, "x", TYPE_INT, make_int_expr(1));
  FuncDef* f_vd = make_func("fVd", false, {}, TYPE_UNIT,
                            make_block({make_var_def(false, "a", TYPE_INT, make_int_expr(1))}));
  FuncDef* f_asgn = make_func("fAsgn", false, {}, TYPE_UNIT,
                              make_block({vd, make_assign("x", make_int_expr(2))}));
  FuncDef* f_while = make_func(
      "fWhile", false, {}, TYPE_UNIT,
      make_block({make_while(make_bool_cond(), make_block({make_expr_stmt(make_int_expr(1))}))}));
  FuncDef* f_if = make_func(
      "fIf", false, {}, TYPE_UNIT,
      make_block({make_if(make_bool_cond(), make_block({make_expr_stmt(make_int_expr(1))}),
                          make_block({make_expr_stmt(make_string_expr("s"))}))}));

  AddFunc(make_minimal_main());
  AddFunc(f_vd);
  AddFunc(f_asgn);
  AddFunc(f_while);
  AddFunc(f_if);

  ExpectSemanticOk();
  VerifyFunctionPostconditions(f_vd, TYPE_UNIT, true);
  VerifyFunctionPostconditions(f_asgn, TYPE_UNIT, true);
  VerifyFunctionPostconditions(f_while, TYPE_UNIT, true);
  VerifyFunctionPostconditions(f_if, TYPE_UNIT, true);
}

TEST_F(ReturnTypeResolution, ExplicitNonUnitEndsWithMatchingExpr) {
  FuncDef* fi =
      make_func("fi", false, {}, TYPE_INT, make_block({make_expr_stmt(make_int_expr(5))}));
  FuncDef* fd =
      make_func("fd", false, {}, TYPE_DOUBLE, make_block({make_expr_stmt(make_double_expr(5.5))}));
  FuncDef* fs =
      make_func("fs", false, {}, TYPE_STRING, make_block({make_expr_stmt(make_string_expr("ok"))}));

  AddFunc(make_minimal_main());
  AddFunc(fi);
  AddFunc(fd);
  AddFunc(fs);

  ExpectSemanticOk();
  VerifyFunctionPostconditions(fi, TYPE_INT, true);
  VerifyFunctionPostconditions(fd, TYPE_DOUBLE, true);
  VerifyFunctionPostconditions(fs, TYPE_STRING, true);
}

TEST_F(ReturnTypeResolution, ExplicitDoubleEndsWithIntExprWidensInPlace) {
  ExprNode* orig_int = make_int_expr(42);
  StmtNode* final_stmt = make_expr_stmt(orig_int);
  FuncDef* fd = make_func("f", false, {}, TYPE_DOUBLE, make_block({final_stmt}));

  AddFunc(make_minimal_main());
  AddFunc(fd);

  ExpectSemanticOk();
  VerifyIntToDoubleWrap(final_stmt->data.stmt_expr.expr, orig_int);
  VerifyFunctionPostconditions(fd, TYPE_DOUBLE, true);
}

TEST_F(ReturnTypeResolution, ExplicitDoubleEndsWithIntBinaryExprWidensInPlace) {
  ExprNode* sum = make_binary_expr(OP_ADD, make_var_expr("a"), make_var_expr("b"));
  StmtNode* final_stmt = make_expr_stmt(sum);
  FuncDef* fd = make_func("addAsDouble", false, {{"a", TYPE_INT}, {"b", TYPE_INT}}, TYPE_DOUBLE,
                          make_block({final_stmt}));

  AddFunc(make_minimal_main());
  AddFunc(fd);

  ExpectSemanticOk();
  EXPECT_EQ(sum->type, TYPE_INT);
  VerifyIntToDoubleWrap(final_stmt->data.stmt_expr.expr, sum);
  VerifyFunctionPostconditions(fd, TYPE_DOUBLE, true);
}

TEST_F(ReturnTypeResolution, ExplicitIntEndsWithDoubleExprReturnsTypeError) {
  AddFunc(make_minimal_main());
  AddFunc(make_func("f", false, {}, TYPE_INT, make_block({make_expr_stmt(make_double_expr(1.5))})));
  ExpectSemanticError(ERR_TYPE);
}

TEST_F(ReturnTypeResolution, ExplicitStringEndsWithIntExprReturnsTypeError) {
  AddFunc(make_minimal_main());
  AddFunc(make_func("f", false, {}, TYPE_STRING, make_block({make_expr_stmt(make_int_expr(1))})));
  ExpectSemanticError(ERR_TYPE);
}

TEST_F(ReturnTypeResolution, ExplicitNonUnitEndsWithIfWhereAllBranchesReturn) {
  ExprNode* widened_int = make_int_expr(10);
  StmtNode* then_ret = make_return(widened_int);
  StmtNode* else_ret = make_return(make_double_expr(2.5));

  StmtNode* if_stmt = make_if(make_bool_cond(), make_block({then_ret}), make_block({else_ret}));
  FuncDef* fd = make_func("f", false, {}, TYPE_DOUBLE, make_block({if_stmt}));

  AddFunc(make_minimal_main());
  AddFunc(fd);

  ExpectSemanticOk();
  VerifyIntToDoubleWrap(then_ret->data.stmt_return.value, widened_int);
  VerifyFunctionPostconditions(fd, TYPE_DOUBLE, true);
}

TEST_F(ReturnTypeResolution, ExplicitNonUnitEndsWithNestedIfAllBranchesReturn) {
  StmtNode* nested_if = make_if(make_bool_cond(), make_block({make_return(make_int_expr(1))}),
                                make_block({make_return(make_int_expr(2))}));
  StmtNode* else_if = make_if(make_bool_cond(), make_block({make_return(make_int_expr(3))}),
                              make_block({make_return(make_int_expr(4))}));
  StmtNode* outer_if = make_if(make_bool_cond(), make_block({nested_if}), make_block({else_if}));

  FuncDef* fi = make_func("f", false, {}, TYPE_INT, make_block({outer_if}));
  AddFunc(make_minimal_main());
  AddFunc(fi);

  ExpectSemanticOk();
  VerifyFunctionPostconditions(fi, TYPE_INT, true);
}

TEST_F(ReturnTypeResolution, ExplicitNonUnitEndsWithIfMissingReturnInThenReturnsTypeError) {
  AddFunc(make_minimal_main());
  StmtNode* if_stmt = make_if(make_bool_cond(), make_block({make_expr_stmt(make_int_expr(1))}),
                              make_block({make_return(make_int_expr(2))}));
  AddFunc(make_func("f", false, {}, TYPE_INT, make_block({if_stmt})));

  ExpectSemanticError(ERR_TYPE);
}

TEST_F(ReturnTypeResolution, ExplicitNonUnitEndsWithIfMissingReturnInElseReturnsTypeError) {
  AddFunc(make_minimal_main());
  StmtNode* if_stmt = make_if(make_bool_cond(), make_block({make_return(make_int_expr(1))}),
                              make_block({make_expr_stmt(make_int_expr(2))}));
  AddFunc(make_func("f", false, {}, TYPE_INT, make_block({if_stmt})));

  ExpectSemanticError(ERR_TYPE);
}

TEST_F(ReturnTypeResolution, ExplicitNonUnitEndsWithIfReturningExprsOnlyReturnsTypeError) {
  AddFunc(make_minimal_main());
  // Base assignment does not treat `if` as a value-producing expression.
  StmtNode* if_stmt = make_if(make_bool_cond(), make_block({make_expr_stmt(make_int_expr(1))}),
                              make_block({make_expr_stmt(make_int_expr(2))}));
  AddFunc(make_func("f", false, {}, TYPE_INT, make_block({if_stmt})));

  ExpectSemanticError(ERR_TYPE);
}

TEST_F(ReturnTypeResolution, ExplicitNonUnitEndsWithNestedIfMissingLeafReturnReturnsTypeError) {
  AddFunc(make_minimal_main());
  StmtNode* nested = make_if(make_bool_cond(), make_block({make_return(make_int_expr(1))}),
                             make_block({make_expr_stmt(make_int_expr(2))}));
  StmtNode* outer =
      make_if(make_bool_cond(), make_block({nested}), make_block({make_return(make_int_expr(3))}));
  AddFunc(make_func("f", false, {}, TYPE_INT, make_block({outer})));

  ExpectSemanticError(ERR_TYPE);
}

TEST_F(ReturnTypeResolution, ExplicitNonUnitEndsWithVarDefReturnsTypeError) {
  AddFunc(make_minimal_main());
  AddFunc(make_func("f", false, {}, TYPE_INT,
                    make_block({make_var_def(false, "x", TYPE_INT, make_int_expr(1))})));
  ExpectSemanticError(ERR_TYPE);
}

TEST_F(ReturnTypeResolution, ExplicitNonUnitEndsWithAssignReturnsTypeError) {
  AddFunc(make_minimal_main());
  AddFunc(make_func("f", false, {}, TYPE_INT,
                    make_block({make_var_def(true, "x", TYPE_INT, make_int_expr(1)),
                                make_assign("x", make_int_expr(2))})));
  ExpectSemanticError(ERR_TYPE);
}

TEST_F(ReturnTypeResolution, ImplicitFuncInfersFromFinalExprAllBaseTypes) {
  FuncDef* fi =
      make_func("fi", false, {}, TYPE_UNKNOWN, make_block({make_expr_stmt(make_int_expr(1))}));
  FuncDef* fd =
      make_func("fd", false, {}, TYPE_UNKNOWN, make_block({make_expr_stmt(make_double_expr(2.5))}));
  FuncDef* fs = make_func("fs", false, {}, TYPE_UNKNOWN,
                          make_block({make_expr_stmt(make_string_expr("hi"))}));
  FuncDef* fu =
      make_func("fu", false, {}, TYPE_UNKNOWN, make_block({make_expr_stmt(make_unit_expr())}));

  AddFunc(make_minimal_main());
  AddFunc(fi);
  AddFunc(fd);
  AddFunc(fs);
  AddFunc(fu);

  ExpectSemanticOk();
  VerifyFunctionPostconditions(fi, TYPE_INT, false);
  VerifyFunctionPostconditions(fd, TYPE_DOUBLE, false);
  VerifyFunctionPostconditions(fs, TYPE_STRING, false);
  VerifyFunctionPostconditions(fu, TYPE_UNIT, false);
}

TEST_F(ReturnTypeResolution, ImplicitFuncInfersFromBinaryExpressions) {
  FuncDef* fi = make_func("sumInt", false, {{"a", TYPE_INT}, {"b", TYPE_INT}}, TYPE_UNKNOWN,
                          make_block({make_expr_stmt(
                              make_binary_expr(OP_ADD, make_var_expr("a"), make_var_expr("b")))}));
  FuncDef* fd = make_func("sumMixed", false, {{"a", TYPE_INT}, {"b", TYPE_DOUBLE}}, TYPE_UNKNOWN,
                          make_block({make_expr_stmt(
                              make_binary_expr(OP_ADD, make_var_expr("a"), make_var_expr("b")))}));
  FuncDef* fs = make_func(
      "concatStr", false, {{"a", TYPE_STRING}, {"b", TYPE_STRING}}, TYPE_UNKNOWN,
      make_block(
          {make_expr_stmt(make_binary_expr(OP_ADD, make_var_expr("a"), make_var_expr("b")))}));

  AddFunc(make_minimal_main());
  AddFunc(fi);
  AddFunc(fd);
  AddFunc(fs);

  ExpectSemanticOk();
  VerifyFunctionPostconditions(fi, TYPE_INT, false);
  VerifyFunctionPostconditions(fd, TYPE_DOUBLE, false);
  VerifyFunctionPostconditions(fs, TYPE_STRING, false);
}

TEST_F(ReturnTypeResolution, ImplicitFuncInfersUnitFromVarDefAssignWhile) {
  FuncDef* f_vd = make_func("fVd", false, {}, TYPE_UNKNOWN,
                            make_block({make_var_def(false, "x", TYPE_INT, make_int_expr(1))}));
  FuncDef* f_asgn = make_func("fAsgn", false, {}, TYPE_UNKNOWN,
                              make_block({make_var_def(true, "x", TYPE_INT, make_int_expr(1)),
                                          make_assign("x", make_int_expr(2))}));
  FuncDef* f_while = make_func(
      "fWhile", false, {}, TYPE_UNKNOWN,
      make_block({make_while(make_bool_cond(), make_block({make_expr_stmt(make_unit_expr())}))}));

  AddFunc(make_minimal_main());
  AddFunc(f_vd);
  AddFunc(f_asgn);
  AddFunc(f_while);

  ExpectSemanticOk();
  VerifyFunctionPostconditions(f_vd, TYPE_UNIT, false);
  VerifyFunctionPostconditions(f_asgn, TYPE_UNIT, false);
  VerifyFunctionPostconditions(f_while, TYPE_UNIT, false);
}

TEST_F(ReturnTypeResolution, ImplicitFuncInfersFromLastStatementOnly) {
  FuncDef* f_to_unit =
      make_func("fToUnit", false, {}, TYPE_UNKNOWN,
                make_block({make_expr_stmt(make_int_expr(1)),
                            make_var_def(false, "x", TYPE_STRING, make_string_expr("a"))}));
  FuncDef* f_to_str = make_func("fToStr", false, {}, TYPE_UNKNOWN,
                                make_block({make_var_def(false, "x", TYPE_INT, make_int_expr(1)),
                                            make_expr_stmt(make_string_expr("result"))}));

  AddFunc(make_minimal_main());
  AddFunc(f_to_unit);
  AddFunc(f_to_str);

  ExpectSemanticOk();
  VerifyFunctionPostconditions(f_to_unit, TYPE_UNIT, false);
  VerifyFunctionPostconditions(f_to_str, TYPE_STRING, false);
}

TEST_F(ReturnTypeResolution, ImplicitFuncEndsWithAllUnitIfInfersUnit) {
  StmtNode* if_stmt = make_if(
      make_bool_cond(), make_block({make_var_def(false, "a", TYPE_INT, make_int_expr(1))}),
      make_block({make_while(make_bool_cond(), make_block({make_expr_stmt(make_int_expr(2))}))}));
  FuncDef* fn = make_func("f", false, {}, TYPE_UNKNOWN, make_block({if_stmt}));

  AddFunc(make_minimal_main());
  AddFunc(fn);

  ExpectSemanticOk();
  VerifyFunctionPostconditions(fn, TYPE_UNIT, false);
}

TEST_F(ReturnTypeResolution, ImplicitFuncEndsWithNestedAllUnitIfInfersUnit) {
  StmtNode* nested = make_if(make_bool_cond(), make_block({make_expr_stmt(make_unit_expr())}),
                             make_block({make_var_def(true, "a", TYPE_INT, make_int_expr(1)),
                                         make_assign("a", make_int_expr(2))}));
  StmtNode* outer = make_if(make_bool_cond(), make_block({nested}),
                            make_block({make_expr_stmt(make_unit_expr())}));
  FuncDef* fn = make_func("f", false, {}, TYPE_UNKNOWN, make_block({outer}));

  AddFunc(make_minimal_main());
  AddFunc(fn);

  ExpectSemanticOk();
  VerifyFunctionPostconditions(fn, TYPE_UNIT, false);
}

TEST_F(ReturnTypeResolution, ImplicitFuncEndsWithIfThenNonUnitReturnsTypeError) {
  AddFunc(make_minimal_main());
  StmtNode* if_stmt = make_if(make_bool_cond(), make_block({make_expr_stmt(make_int_expr(1))}),
                              make_block({make_expr_stmt(make_unit_expr())}));
  AddFunc(make_func("f", false, {}, TYPE_UNKNOWN, make_block({if_stmt})));

  ExpectSemanticError(ERR_TYPE);
}

TEST_F(ReturnTypeResolution, ImplicitFuncEndsWithIfElseNonUnitReturnsTypeError) {
  AddFunc(make_minimal_main());
  StmtNode* if_stmt = make_if(make_bool_cond(), make_block({make_expr_stmt(make_unit_expr())}),
                              make_block({make_expr_stmt(make_string_expr("bad"))}));
  AddFunc(make_func("f", false, {}, TYPE_UNKNOWN, make_block({if_stmt})));

  ExpectSemanticError(ERR_TYPE);
}

TEST_F(ReturnTypeResolution, ImplicitFuncEndsWithIfBothBranchesIntReturnsTypeError) {
  AddFunc(make_minimal_main());
  // Even when both branches end with the same non-Unit type, base IFJ26 forbids this.
  StmtNode* if_stmt = make_if(make_bool_cond(), make_block({make_expr_stmt(make_int_expr(1))}),
                              make_block({make_expr_stmt(make_int_expr(2))}));
  AddFunc(make_func("f", false, {}, TYPE_UNKNOWN, make_block({if_stmt})));

  ExpectSemanticError(ERR_TYPE);
}

TEST_F(ReturnTypeResolution, ImplicitFuncEndsWithNestedIfNonUnitLeafReturnsTypeError) {
  AddFunc(make_minimal_main());
  StmtNode* nested = make_if(make_bool_cond(), make_block({make_expr_stmt(make_unit_expr())}),
                             make_block({make_expr_stmt(make_double_expr(3.14))}));
  StmtNode* outer = make_if(make_bool_cond(), make_block({nested}),
                            make_block({make_expr_stmt(make_unit_expr())}));
  AddFunc(make_func("f", false, {}, TYPE_UNKNOWN, make_block({outer})));

  ExpectSemanticError(ERR_TYPE);
}

TEST_F(ReturnTypeResolution, SpecFactorialFunctionEndToEndSucceeds) {
  // Mirrors the factorial function from IFJ26 spec section 2:
  //   def factorial(n: Int): Int =
  //     var result = 1
  //     var i: Int = n
  //     while i > 1 do
  //       result = result * i
  //       i = i - 1
  //     result
  StmtNode* v_result = make_var_def(true, "result", TYPE_UNKNOWN, make_int_expr(1));
  ExprNode* read_n = make_var_expr("n");
  StmtNode* v_i = make_var_def(true, "i", TYPE_INT, read_n);
  StmtNode* mul_assign =
      make_assign("result", make_binary_expr(OP_MUL, make_var_expr("result"), make_var_expr("i")));
  StmtNode* dec_assign =
      make_assign("i", make_binary_expr(OP_SUB, make_var_expr("i"), make_int_expr(1)));
  StmtNode* loop = make_while(make_binary_expr(OP_GT, make_var_expr("i"), make_int_expr(1)),
                              make_block({mul_assign, dec_assign}));
  ExprNode* final_result = make_var_expr("result");

  FuncDef* fact = make_func("factorial", false, {{"n", TYPE_INT}}, TYPE_INT,
                            make_block({v_result, v_i, loop, make_expr_stmt(final_result)}));
  AddFunc(fact);
  AddFunc(make_minimal_main());

  ExpectSemanticOk();
  VerifyFunctionPostconditions(fact, TYPE_INT, true);
  VerifyVarDefPostconditions(v_result, TYPE_INT, true);
  VerifyVarDefPostconditions(v_i, TYPE_INT, true);
  ASSERT_EQ(fact->sym->data.func.local_count, 3u);
  VerifyVarExpr(read_n, fact->sym->data.func.locals[0], TYPE_INT);
  VerifyVarExpr(final_result, v_result->data.stmt_var_def.sym, TYPE_INT);
  EXPECT_EQ(mul_assign->data.stmt_assign.sym, v_result->data.stmt_var_def.sym);
  EXPECT_EQ(dec_assign->data.stmt_assign.sym, v_i->data.stmt_var_def.sym);
}

// ============================================================================
// 9. ExpressionsInStatements (Base Spec Section 3)
// ============================================================================

TEST_F(ExpressionsInStatements, ArithmeticOperatorsAndIntToDoublePromotion) {
  ExprNode* add_ii = make_binary_expr(OP_ADD, make_int_expr(1), make_int_expr(2));
  ExprNode* sub_dd = make_binary_expr(OP_SUB, make_double_expr(5.0), make_double_expr(2.5));
  ExprNode* left_i = make_int_expr(3);
  ExprNode* mul_id = make_binary_expr(OP_MUL, left_i, make_double_expr(2.0));
  ExprNode* right_i = make_int_expr(4);
  ExprNode* div_di = make_binary_expr(OP_DIV, make_double_expr(8.0), right_i);
  ExprNode* div_ii = make_binary_expr(OP_DIV, make_int_expr(7), make_int_expr(2));

  StmtNode* s1 = make_var_def(false, "a", TYPE_UNKNOWN, add_ii);
  StmtNode* s2 = make_var_def(false, "b", TYPE_UNKNOWN, sub_dd);
  StmtNode* s3 = make_var_def(false, "c", TYPE_UNKNOWN, mul_id);
  StmtNode* s4 = make_var_def(false, "d", TYPE_UNKNOWN, div_di);
  StmtNode* s5 = make_var_def(false, "e", TYPE_UNKNOWN, div_ii);

  AddFunc(make_func("main", true, {}, TYPE_UNIT, make_block({s1, s2, s3, s4, s5})));

  ExpectSemanticOk();
  VerifyVarDefPostconditions(s1, TYPE_INT, false);
  VerifyVarDefPostconditions(s2, TYPE_DOUBLE, false);
  VerifyVarDefPostconditions(s3, TYPE_DOUBLE, false);
  VerifyVarDefPostconditions(s4, TYPE_DOUBLE, false);
  VerifyVarDefPostconditions(s5, TYPE_INT, false);
  VerifyIntToDoubleWrap(mul_id->data.kind_binary.left_operand, left_i);
  VerifyIntToDoubleWrap(div_di->data.kind_binary.right_operand, right_i);
}

TEST_F(ExpressionsInStatements, StringConcatenationSucceedsAndRejectsInvalidOps) {
  StmtNode* valid =
      make_var_def(false, "s", TYPE_UNKNOWN,
                   make_binary_expr(OP_ADD, make_string_expr("IFJ"), make_string_expr("26")));
  AddFunc(make_func("main", true, {}, TYPE_UNIT, make_block({valid})));

  ExpectSemanticOk();
  VerifyVarDefPostconditions(valid, TYPE_STRING, false);

  // Invalid string / unit / mixed arithmetic combinations must return ERR_TYPE.
  const struct {
    decltype(OP_ADD) op;
    DataType lhs;
    DataType rhs;
  } bad_cases[] = {
      {OP_ADD, TYPE_STRING, TYPE_INT},    {OP_ADD, TYPE_INT, TYPE_STRING},
      {OP_ADD, TYPE_STRING, TYPE_DOUBLE}, {OP_ADD, TYPE_STRING, TYPE_UNIT},
      {OP_SUB, TYPE_STRING, TYPE_STRING}, {OP_MUL, TYPE_STRING, TYPE_INT},
      {OP_DIV, TYPE_STRING, TYPE_STRING}, {OP_ADD, TYPE_UNIT, TYPE_INT},
      {OP_ADD, TYPE_UNIT, TYPE_UNIT},
  };

  for (const auto& c : bad_cases) {
    Program* prog = nullptr;
    ASSERT_EQ(ast_program_create(&prog), ERR_OK);
    ExprNode* expr = make_binary_expr(c.op, make_typed_expr(c.lhs), make_typed_expr(c.rhs));
    ASSERT_EQ(ast_program_add_func(
                  prog, make_func("main", true, {}, TYPE_UNIT, make_block({make_expr_stmt(expr)}))),
              ERR_OK);

    SymTable* out = nullptr;
    EXPECT_EQ(statement_semantic(prog, &out), ERR_TYPE);
    EXPECT_EQ(out, nullptr);
    if (out != nullptr) symtable_destroy(out);
    ast_program_destroy(prog);
  }
}

TEST_F(ExpressionsInStatements, RelationalAndEqualityOperatorsValidCombinations) {
  ExprNode* int_lhs = make_int_expr(1);
  ExprNode* mixed_lt = make_binary_expr(OP_LT, int_lhs, make_double_expr(2.5));
  ExprNode* str_ge = make_binary_expr(OP_GE, make_string_expr("b"), make_string_expr("a"));
  ExprNode* unit_eq = make_binary_expr(OP_EQ, make_unit_expr(), make_unit_expr());
  ExprNode* int_rhs = make_int_expr(3);
  ExprNode* mixed_ne = make_binary_expr(OP_NE, make_double_expr(3.0), int_rhs);
  ExprNode* str_eq = make_binary_expr(OP_EQ, make_string_expr("x"), make_string_expr("x"));

  auto unit_if = [](ExprNode* cond) {
    return make_if(cond, make_block({make_expr_stmt(make_unit_expr())}),
                   make_block({make_expr_stmt(make_unit_expr())}));
  };

  AddFunc(make_func("main", true, {}, TYPE_UNIT,
                    make_block({unit_if(mixed_lt), unit_if(str_ge), unit_if(unit_eq),
                                unit_if(mixed_ne), unit_if(str_eq)})));

  ExpectSemanticOk();
  EXPECT_EQ(mixed_lt->type, TYPE_BOOLEAN);
  EXPECT_EQ(str_ge->type, TYPE_BOOLEAN);
  EXPECT_EQ(unit_eq->type, TYPE_BOOLEAN);
  EXPECT_EQ(mixed_ne->type, TYPE_BOOLEAN);
  EXPECT_EQ(str_eq->type, TYPE_BOOLEAN);
  VerifyIntToDoubleWrap(mixed_lt->data.kind_binary.left_operand, int_lhs);
  VerifyIntToDoubleWrap(mixed_ne->data.kind_binary.right_operand, int_rhs);
}

TEST_F(ExpressionsInStatements, RelationalAndEqualityOperatorsRejectIncompatibleTypes) {
  const struct {
    decltype(OP_LT) op;
    DataType lhs;
    DataType rhs;
  } bad_cases[] = {
      {OP_LT, TYPE_INT, TYPE_STRING},      {OP_LE, TYPE_STRING, TYPE_DOUBLE},
      {OP_GT, TYPE_UNIT, TYPE_UNIT},       {OP_GE, TYPE_BOOLEAN, TYPE_INT},
      {OP_LT, TYPE_BOOLEAN, TYPE_BOOLEAN}, {OP_EQ, TYPE_INT, TYPE_STRING},
      {OP_NE, TYPE_STRING, TYPE_UNIT},     {OP_EQ, TYPE_DOUBLE, TYPE_UNIT},
      {OP_EQ, TYPE_BOOLEAN, TYPE_INT},
  };

  for (const auto& c : bad_cases) {
    Program* prog = nullptr;
    ASSERT_EQ(ast_program_create(&prog), ERR_OK);
    ExprNode* cond = make_binary_expr(c.op, make_typed_expr(c.lhs), make_typed_expr(c.rhs));
    StmtNode* if_stmt = make_if(cond, make_block({make_expr_stmt(make_unit_expr())}),
                                make_block({make_expr_stmt(make_unit_expr())}));
    ASSERT_EQ(
        ast_program_add_func(prog, make_func("main", true, {}, TYPE_UNIT, make_block({if_stmt}))),
        ERR_OK);

    SymTable* out = nullptr;
    EXPECT_EQ(statement_semantic(prog, &out), ERR_TYPE);
    EXPECT_EQ(out, nullptr);
    if (out != nullptr) symtable_destroy(out);
    ast_program_destroy(prog);
  }
}

TEST_F(ExpressionsInStatements, EqualityOperatorsAcceptBooleans) {
  for (auto op : {OP_EQ, OP_NE}) {
    Program* prog = nullptr;
    ASSERT_EQ(ast_program_create(&prog), ERR_OK);
    ExprNode* cond =
        make_binary_expr(op, make_typed_expr(TYPE_BOOLEAN), make_typed_expr(TYPE_BOOLEAN));
    StmtNode* if_stmt = make_if(cond, make_block({make_expr_stmt(make_unit_expr())}),
                                make_block({make_expr_stmt(make_unit_expr())}));
    ASSERT_EQ(
        ast_program_add_func(prog, make_func("main", true, {}, TYPE_UNIT, make_block({if_stmt}))),
        ERR_OK);

    SymTable* out = nullptr;
    EXPECT_EQ(statement_semantic(prog, &out), ERR_OK);
    EXPECT_NE(out, nullptr);
    EXPECT_EQ(cond->type, TYPE_BOOLEAN);
    if (out != nullptr) symtable_destroy(out);
    ast_program_destroy(prog);
  }
}

// ============================================================================
// 10. OnDemandResolveFunc
// ============================================================================

TEST_F(OnDemandResolveFunc, NullFuncSymReturnsInternal) {
  EnsureSymtable();
  EXPECT_EQ(sem_resolve_func(nullptr, symtable_), ERR_INTERNAL);
}

TEST_F(OnDemandResolveFunc, NullSymtableReturnsInternal) {
  FuncDef* fn =
      make_func("f", false, {}, TYPE_UNKNOWN, make_block({make_expr_stmt(make_int_expr(1))}));
  Symbol* sym = RegisterManualFunc(fn, false, ANALYSIS_NONE);
  ASSERT_NE(sym, nullptr);

  EXPECT_EQ(sem_resolve_func(sym, nullptr), ERR_INTERNAL);
}

TEST_F(OnDemandResolveFunc, BothArgsNullReturnsInternal) {
  EXPECT_EQ(sem_resolve_func(nullptr, nullptr), ERR_INTERNAL);
}

TEST_F(OnDemandResolveFunc, NonFuncSymbolReturnsInternal) {
  FuncDef* fn = make_minimal_main();
  Symbol* fn_sym = RegisterManualFunc(fn, true, ANALYSIS_NONE);
  ASSERT_NE(fn_sym, nullptr);

  ASSERT_EQ(symtable_enter_func(symtable_, fn_sym), ERR_OK);
  Symbol* var_sym = nullptr;
  ASSERT_EQ(symtable_insert_var(symtable_, "v", TYPE_INT, true, &var_sym), ERR_OK);
  ASSERT_NE(var_sym, nullptr);

  EXPECT_EQ(sem_resolve_func(var_sym, symtable_), ERR_INTERNAL);

  symtable_leave_func(symtable_);
}

TEST_F(OnDemandResolveFunc, NullAstNodeWhenAnalysisNoneReturnsInternal) {
  EnsureSymtable();
  Symbol* sym = nullptr;
  ASSERT_EQ(symtable_insert_func(symtable_, "orphan", TYPE_UNKNOWN, false, &sym), ERR_OK);
  ASSERT_NE(sym, nullptr);
  sym->data.func.return_explicit = false;
  sym->data.func.analysis_state = ANALYSIS_NONE;
  sym->data.func.node = nullptr;

  EXPECT_EQ(sem_resolve_func(sym, symtable_), ERR_INTERNAL);
}

TEST_F(OnDemandResolveFunc, AlreadyAnalysisDoneReturnsOkImmediately) {
  EnsureSymtable();
  Symbol* sym = nullptr;
  ASSERT_EQ(symtable_insert_func(symtable_, "doneFn", TYPE_INT, false, &sym), ERR_OK);
  ASSERT_NE(sym, nullptr);
  sym->data.func.return_explicit = false;
  sym->data.func.analysis_state = ANALYSIS_DONE;
  sym->data.func.node = nullptr;  // Would fail if re-analyzed.

  EXPECT_EQ(sem_resolve_func(sym, symtable_), ERR_OK);
  EXPECT_EQ(sym->data.func.return_type, TYPE_INT);
  EXPECT_EQ(sym->data.func.analysis_state, ANALYSIS_DONE);
}

TEST_F(OnDemandResolveFunc, ExplicitReturnFuncReturnsOkImmediatelyWithoutAnalyzingBody) {
  // Body contains an intentional semantic error; explicit return should short-circuit.
  FuncDef* fn = make_func(
      "explicitFn", false, {}, TYPE_INT,
      make_block({make_assign("undef", make_int_expr(1)), make_expr_stmt(make_int_expr(2))}));
  Symbol* sym = RegisterManualFunc(fn, true, ANALYSIS_NONE);
  ASSERT_NE(sym, nullptr);

  EXPECT_EQ(sem_resolve_func(sym, symtable_), ERR_OK);
  EXPECT_EQ(sym->data.func.return_type, TYPE_INT);
}

TEST_F(OnDemandResolveFunc, AnalysisInProgressReturnsTypeError) {
  FuncDef* fn = make_func("recursiveImplicit", false, {}, TYPE_UNKNOWN,
                          make_block({make_expr_stmt(make_int_expr(1))}));
  Symbol* sym = RegisterManualFunc(fn, false, ANALYSIS_IN_PROGRESS);
  ASSERT_NE(sym, nullptr);

  EXPECT_EQ(sem_resolve_func(sym, symtable_), ERR_TYPE);
}

TEST_F(OnDemandResolveFunc, ResolvesImplicitFuncOnDemandAndUpdatesAstAndSymtable) {
  ExprNode* orig_int = make_int_expr(5);
  StmtNode* vd = make_var_def(true, "d", TYPE_DOUBLE, orig_int);
  StmtNode* asgn = make_assign("d", make_double_expr(9.5));
  FuncDef* fn = make_func("compute", false, {{"p", TYPE_INT}}, TYPE_UNKNOWN,
                          make_block({vd, asgn, make_expr_stmt(make_string_expr("done"))}));

  Symbol* sym = RegisterManualFunc(fn, false, ANALYSIS_NONE);
  ASSERT_NE(sym, nullptr);

  ASSERT_EQ(sem_resolve_func(sym, symtable_), ERR_OK);
  EXPECT_EQ(sym->data.func.analysis_state, ANALYSIS_DONE);
  EXPECT_EQ(sym->data.func.return_type, TYPE_STRING);
  EXPECT_EQ(fn->return_type, TYPE_STRING);
  VerifyVarDefPostconditions(vd, TYPE_DOUBLE, true);
  VerifyIntToDoubleWrap(vd->data.stmt_var_def.init, orig_int);
  EXPECT_EQ(asgn->data.stmt_assign.sym, vd->data.stmt_var_def.sym);
}

TEST_F(OnDemandResolveFunc, ResolvesImplicitFuncUsingParamsAndBinaryExpr) {
  ExprNode* read_a = make_var_expr("a");
  ExprNode* read_b = make_var_expr("b");
  ExprNode* sum = make_binary_expr(OP_ADD, read_a, read_b);
  FuncDef* fn = make_func("mix", false, {{"a", TYPE_INT}, {"b", TYPE_DOUBLE}}, TYPE_UNKNOWN,
                          make_block({make_expr_stmt(sum)}));

  Symbol* sym = RegisterManualFunc(fn, false, ANALYSIS_NONE);
  ASSERT_NE(sym, nullptr);

  ASSERT_EQ(sem_resolve_func(sym, symtable_), ERR_OK);
  EXPECT_EQ(sym->data.func.analysis_state, ANALYSIS_DONE);
  EXPECT_EQ(sym->data.func.return_type, TYPE_DOUBLE);
  EXPECT_EQ(fn->return_type, TYPE_DOUBLE);
  ASSERT_EQ(sym->data.func.local_count, 2u);
  VerifyVarExpr(read_a, sym->data.func.locals[0], TYPE_INT);
  VerifyVarExpr(read_b, sym->data.func.locals[1], TYPE_DOUBLE);
  VerifyIntToDoubleWrap(sum->data.kind_binary.left_operand, read_a);
}

TEST_F(OnDemandResolveFunc, PreservesCallerFunctionAndNestedScopeDuringResolution) {
  FuncDef* caller_fn = make_minimal_main("caller", TYPE_UNIT);
  Symbol* caller_sym = RegisterManualFunc(caller_fn, true, ANALYSIS_IN_PROGRESS);
  ASSERT_NE(caller_sym, nullptr);

  StmtNode* callee_x = make_var_def(false, "x", TYPE_STRING, make_string_expr("callee"));
  StmtNode* callee_only = make_var_def(false, "calleeOnly", TYPE_INT, make_int_expr(7));
  FuncDef* callee_fn =
      make_func("callee", false, {{"arg", TYPE_INT}}, TYPE_UNKNOWN,
                make_block({callee_x, callee_only, make_expr_stmt(make_double_expr(4.25))}));
  Symbol* callee_sym = RegisterManualFunc(callee_fn, false, ANALYSIS_NONE);
  ASSERT_NE(callee_sym, nullptr);

  // Simulate caller currently executing inside a nested scope with its own `x`.
  ASSERT_EQ(symtable_enter_func(symtable_, caller_sym), ERR_OK);
  ASSERT_EQ(symtable_scope_push(symtable_), ERR_OK);
  Symbol* caller_x = nullptr;
  ASSERT_EQ(symtable_insert_var(symtable_, "x", TYPE_INT, true, &caller_x), ERR_OK);
  ASSERT_NE(caller_x, nullptr);

  ASSERT_EQ(sem_resolve_func(callee_sym, symtable_), ERR_OK);

  // Callee resolved cleanly.
  EXPECT_EQ(callee_sym->data.func.analysis_state, ANALYSIS_DONE);
  EXPECT_EQ(callee_sym->data.func.return_type, TYPE_DOUBLE);
  EXPECT_EQ(callee_fn->return_type, TYPE_DOUBLE);
  VerifyVarDefPostconditions(callee_x, TYPE_STRING, false);

  // Caller function and nested scope are completely preserved.
  EXPECT_EQ(symtable_current_func(symtable_), caller_sym);
  Symbol* found_x = nullptr;
  ASSERT_EQ(symtable_lookup_var(symtable_, "x", &found_x), ERR_OK);
  EXPECT_EQ(found_x, caller_x);
  EXPECT_EQ(found_x->data.var.type, TYPE_INT);
  EXPECT_TRUE(found_x->data.var.is_mutable);

  Symbol* leaked = nullptr;
  EXPECT_EQ(symtable_lookup_var(symtable_, "calleeOnly", &leaked), ERR_UNDEF);

  ASSERT_EQ(symtable_scope_pop(symtable_), ERR_OK);
  symtable_leave_func(symtable_);
}

TEST_F(OnDemandResolveFunc, PropagatesUndefErrorFromResolvedBody) {
  FuncDef* fn = make_func("badUndef", false, {}, TYPE_UNKNOWN,
                          make_block({make_assign("missing", make_int_expr(1))}));
  Symbol* sym = RegisterManualFunc(fn, false, ANALYSIS_NONE);
  ASSERT_NE(sym, nullptr);

  EXPECT_EQ(sem_resolve_func(sym, symtable_), ERR_UNDEF);
}

TEST_F(OnDemandResolveFunc, PropagatesImmutableErrorFromResolvedBody) {
  FuncDef* fn = make_func("badImmut", false, {{"p", TYPE_INT}}, TYPE_UNIT,
                          make_block({make_assign("p", make_int_expr(2))}));
  Symbol* sym = RegisterManualFunc(fn, false, ANALYSIS_NONE);
  ASSERT_NE(sym, nullptr);

  EXPECT_EQ(sem_resolve_func(sym, symtable_), ERR_IMMUTABLE);
}

TEST_F(OnDemandResolveFunc, PropagatesRedefErrorFromResolvedBody) {
  FuncDef* fn = make_func("badRedef", false, {}, TYPE_UNKNOWN,
                          make_block({make_var_def(false, "a", TYPE_INT, make_int_expr(1)),
                                      make_var_def(false, "a", TYPE_INT, make_int_expr(2))}));
  Symbol* sym = RegisterManualFunc(fn, false, ANALYSIS_NONE);
  ASSERT_NE(sym, nullptr);

  EXPECT_EQ(sem_resolve_func(sym, symtable_), ERR_REDEF);
}

TEST_F(OnDemandResolveFunc, PropagatesTypeErrorFromReturnInImplicitBody) {
  FuncDef* fn =
      make_func("badRet", false, {}, TYPE_UNKNOWN, make_block({make_return(make_int_expr(1))}));
  Symbol* sym = RegisterManualFunc(fn, false, ANALYSIS_NONE);
  ASSERT_NE(sym, nullptr);

  EXPECT_EQ(sem_resolve_func(sym, symtable_), ERR_TYPE);
}

}  // namespace