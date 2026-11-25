/**
 * IFJ26
 * @file test_statement_core.cpp
 *
 * @brief GoogleTest unit tests of statement, block, paramlist, function, and program AST functions
 */
#include <gtest/gtest.h>

#include <cstddef>
#include <cstdlib>
#include <memory>
#include <string>
#include <utility>
#include <vector>

extern "C" {
#include "ast.h"
}

// Deleters and smart pointer aliases

struct ExprDeleter {
  void operator()(ExprNode* node) const { ast_expr_destroy(node); }
};

struct StmtDeleter {
  void operator()(StmtNode* node) const { ast_stmt_destroy(node); }
};

struct BlockDeleter {
  void operator()(Block* block) const { ast_block_destroy(block); }
};

struct FuncDeleter {
  void operator()(FuncDef* func) const { ast_func_destroy(func); }
};

struct ProgramDeleter {
  void operator()(Program* program) const { ast_program_destroy(program); }
};

using ExprPtr = std::unique_ptr<ExprNode, ExprDeleter>;
using StmtPtr = std::unique_ptr<StmtNode, StmtDeleter>;
using BlockPtr = std::unique_ptr<Block, BlockDeleter>;
using FuncPtr = std::unique_ptr<FuncDef, FuncDeleter>;
using ProgramPtr = std::unique_ptr<Program, ProgramDeleter>;

/**
 * @brief owns a malloc-allocated array of ExprNode* guards until transferred to a for-statement
 *
 * Ensures that guards and their array are freed cleanly on test failure or when
 * ast_stmt_create_for returns an error without taking ownership.
 */
class GuardArray {
 public:
  explicit GuardArray(int count) : count_(count) {
    if (count > 0) {
      data_ = static_cast<ExprNode**>(std::malloc(static_cast<size_t>(count) * sizeof(ExprNode*)));
      EXPECT_NE(nullptr, data_);
      if (data_ != nullptr) {
        for (int i = 0; i < count; ++i) {
          data_[i] = nullptr;
        }
      }
    }
  }

  ~GuardArray() {
    if (data_ != nullptr) {
      for (int i = 0; i < count_; ++i) {
        ast_expr_destroy(data_[i]);
      }
      std::free(data_);
    }
  }

  GuardArray(const GuardArray&) = delete;
  GuardArray& operator=(const GuardArray&) = delete;

  void set(int index, ExprPtr expr) {
    if (data_ != nullptr && index >= 0 && index < count_) {
      ast_expr_destroy(data_[index]);
      data_[index] = expr.release();
    }
  }

  ExprNode** get() const { return data_; }
  int count() const { return count_; }

  ExprNode** release() {
    ExprNode** raw = data_;
    data_ = nullptr;
    count_ = 0;
    return raw;
  }

 private:
  ExprNode** data_ = nullptr;
  int count_ = 0;
};

/** @brief owns a single ParamList value until moved into a ParamList array */
class ParamListGuard {
 public:
  ParamListGuard() : list_{nullptr, 0, 0} {}
  ~ParamListGuard() { ast_paramlist_destroy(&list_); }

  ParamListGuard(const ParamListGuard&) = delete;
  ParamListGuard& operator=(const ParamListGuard&) = delete;

  ParamList* get() { return &list_; }
  const ParamList* get() const { return &list_; }
  ParamList value() const { return list_; }

  void release() {
    list_.params = nullptr;
    list_.param_capacity = 0;
    list_.param_count = 0;
  }

 private:
  ParamList list_;
};

/** @brief owns a dynamic array of ParamList values until transferred to a FuncDef */
class ParamListsGuard {
 public:
  ParamListsGuard() = default;
  ~ParamListsGuard() { ast_paramlists_destroy(lists_, count_); }

  ParamListsGuard(const ParamListsGuard&) = delete;
  ParamListsGuard& operator=(const ParamListsGuard&) = delete;

  ParamList* get() const { return lists_; }
  ParamList** lists_ptr() { return &lists_; }
  int capacity() const { return capacity_; }
  int* capacity_ptr() { return &capacity_; }
  int count() const { return count_; }
  int* count_ptr() { return &count_; }

  ParamList* release() {
    ParamList* raw = lists_;
    lists_ = nullptr;
    capacity_ = 0;
    count_ = 0;
    return raw;
  }

 private:
  ParamList* lists_ = nullptr;
  int capacity_ = 0;
  int count_ = 0;
};

// Expression construction helpers (already unit-tested in test_expression_core.cpp)

static ExprPtr make_int(long long value, int line = 1) {
  ExprNode* node = nullptr;
  EXPECT_EQ(ERR_OK, ast_expr_create_int(value, line, &node));
  return ExprPtr(node);
}

static ExprPtr make_double(double value, int line = 1) {
  ExprNode* node = nullptr;
  EXPECT_EQ(ERR_OK, ast_expr_create_double(value, line, &node));
  return ExprPtr(node);
}

static ExprPtr make_string(const char* text, int line = 1) {
  ExprNode* node = nullptr;
  EXPECT_EQ(ERR_OK, ast_expr_create_string(text, line, &node));
  return ExprPtr(node);
}

static ExprPtr make_unit(int line = 1) {
  ExprNode* node = nullptr;
  EXPECT_EQ(ERR_OK, ast_expr_create_unit(line, &node));
  return ExprPtr(node);
}

static ExprPtr make_variable(const char* name, int line = 1) {
  ExprNode* node = nullptr;
  EXPECT_EQ(ERR_OK, ast_expr_create_variable(name, line, &node));
  return ExprPtr(node);
}

static ExprPtr make_unary(Operator op, ExprPtr operand, int line = 1) {
  ExprNode* node = nullptr;
  ErrorCode err = ast_expr_create_unary(op, operand.get(), line, &node);
  EXPECT_EQ(ERR_OK, err);
  if (err == ERR_OK) {
    operand.release();
  }
  return ExprPtr(node);
}

static ExprPtr make_binary(Operator op, ExprPtr left, ExprPtr right, int line = 1) {
  ExprNode* node = nullptr;
  ErrorCode err = ast_expr_create_binary(op, left.get(), right.get(), line, &node);
  EXPECT_EQ(ERR_OK, err);
  if (err == ERR_OK) {
    left.release();
    right.release();
  }
  return ExprPtr(node);
}

static ExprPtr make_condition(const char* var_name, Operator op, long long rhs, int line = 1) {
  return make_binary(op, make_variable(var_name, line), make_int(rhs, line), line);
}

// Statement, block, paramlist, function, and program factory helpers

static BlockPtr make_block() {
  Block* block = nullptr;
  EXPECT_EQ(ERR_OK, ast_block_create(&block));
  return BlockPtr(block);
}

static void add_stmt(Block* block, StmtPtr stmt) {
  ErrorCode err = ast_block_add(block, stmt.get());
  EXPECT_EQ(ERR_OK, err);
  if (err == ERR_OK) {
    stmt.release();
  }
}

static StmtPtr make_expr_stmt(ExprPtr expr, int line = 1) {
  StmtNode* node = nullptr;
  ErrorCode err = ast_stmt_create_expr(expr.get(), line, &node);
  EXPECT_EQ(ERR_OK, err);
  if (err == ERR_OK) {
    expr.release();
  }
  return StmtPtr(node);
}

static BlockPtr make_unit_block(int line = 1) {
  BlockPtr block = make_block();
  add_stmt(block.get(), make_expr_stmt(make_unit(line), line));
  return block;
}

static StmtPtr make_var_def(bool is_mutable, const char* name, DataType type, ExprPtr init,
                            int line = 1) {
  StmtNode* node = nullptr;
  ErrorCode err = ast_stmt_create_var_def(is_mutable, name, type, init.get(), line, &node);
  EXPECT_EQ(ERR_OK, err);
  if (err == ERR_OK) {
    init.release();
  }
  return StmtPtr(node);
}

static StmtPtr make_assign(const char* name, ExprPtr value, int line = 1) {
  StmtNode* node = nullptr;
  ErrorCode err = ast_stmt_create_assign(name, value.get(), line, &node);
  EXPECT_EQ(ERR_OK, err);
  if (err == ERR_OK) {
    value.release();
  }
  return StmtPtr(node);
}

static StmtPtr make_return(ExprPtr value, int line = 1) {
  StmtNode* node = nullptr;
  ErrorCode err = ast_stmt_create_return(value.get(), line, &node);
  EXPECT_EQ(ERR_OK, err);
  if (err == ERR_OK) {
    value.release();
  }
  return StmtPtr(node);
}

static StmtPtr make_if(ExprPtr condition, BlockPtr then_block, BlockPtr else_block, int line = 1) {
  StmtNode* node = nullptr;
  ErrorCode err =
      ast_stmt_create_if(condition.get(), then_block.get(), else_block.get(), line, &node);
  EXPECT_EQ(ERR_OK, err);
  if (err == ERR_OK) {
    condition.release();
    then_block.release();
    else_block.release();
  }
  return StmtPtr(node);
}

static StmtPtr make_while(ExprPtr condition, BlockPtr body, int line = 1) {
  StmtNode* node = nullptr;
  ErrorCode err = ast_stmt_create_while(condition.get(), body.get(), line, &node);
  EXPECT_EQ(ERR_OK, err);
  if (err == ERR_OK) {
    condition.release();
    body.release();
  }
  return StmtPtr(node);
}

static void add_param(ParamListGuard& list, const char* name, DataType type) {
  EXPECT_EQ(ERR_OK, ast_paramlist_add(list.get(), name, type));
}

static void add_param_list(ParamListsGuard& lists, ParamListGuard& list) {
  ErrorCode err =
      ast_paramlists_add(lists.lists_ptr(), lists.capacity_ptr(), lists.count_ptr(), list.value());
  EXPECT_EQ(ERR_OK, err);
  if (err == ERR_OK) {
    list.release();
  }
}

static FuncPtr make_func(const char* name, bool is_main, const Param* receiver,
                         DataType return_type, BlockPtr body, int line = 1) {
  FuncDef* func = nullptr;
  ErrorCode err =
      ast_func_create(name, is_main, receiver, nullptr, 0, return_type, body.get(), line, &func);
  EXPECT_EQ(ERR_OK, err);
  if (err == ERR_OK) {
    body.release();
  }
  return FuncPtr(func);
}

static FuncPtr make_func_with_params(const char* name, bool is_main, const Param* receiver,
                                     ParamListsGuard& param_lists, DataType return_type,
                                     BlockPtr body, int line = 1) {
  FuncDef* func = nullptr;
  ErrorCode err = ast_func_create(name, is_main, receiver, param_lists.get(), param_lists.count(),
                                  return_type, body.get(), line, &func);
  EXPECT_EQ(ERR_OK, err);
  if (err == ERR_OK) {
    param_lists.release();
    body.release();
  }
  return FuncPtr(func);
}

static ProgramPtr make_program() {
  Program* program = nullptr;
  EXPECT_EQ(ERR_OK, ast_program_create(&program));
  return ProgramPtr(program);
}

static void add_func(Program* program, FuncPtr func) {
  ErrorCode err = ast_program_add_func(program, func.get());
  EXPECT_EQ(ERR_OK, err);
  if (err == ERR_OK) {
    func.release();
  }
}

// ============================================================================
// Statements: STMT_VAR_DEF
// ============================================================================

TEST(AstStmtVarDef, MutableVarWithExplicitType) {
  ExprPtr init = make_int(10, 4);
  ExprNode* init_raw = init.get();

  StmtNode* node = nullptr;
  ASSERT_EQ(ERR_OK, ast_stmt_create_var_def(true, "counter", TYPE_INT, init.get(), 4, &node));
  init.release();
  StmtPtr guard(node);

  EXPECT_EQ(STMT_VAR_DEF, node->kind);
  EXPECT_EQ(4, node->line);
  EXPECT_TRUE(node->data.stmt_var_def.is_mutable);
  EXPECT_STREQ("counter", node->data.stmt_var_def.name);
  EXPECT_EQ(TYPE_INT, node->data.stmt_var_def.type);
  EXPECT_EQ(init_raw, node->data.stmt_var_def.init);
  EXPECT_EQ(nullptr, node->data.stmt_var_def.sym);
}

TEST(AstStmtVarDef, ImmutableValWithUnknownType) {
  ExprPtr init = make_string("hello", 9);
  ExprNode* init_raw = init.get();

  StmtNode* node = nullptr;
  ASSERT_EQ(ERR_OK, ast_stmt_create_var_def(false, "greeting", TYPE_UNKNOWN, init.get(), 9, &node));
  init.release();
  StmtPtr guard(node);

  EXPECT_EQ(STMT_VAR_DEF, node->kind);
  EXPECT_EQ(9, node->line);
  EXPECT_FALSE(node->data.stmt_var_def.is_mutable);
  EXPECT_STREQ("greeting", node->data.stmt_var_def.name);
  EXPECT_EQ(TYPE_UNKNOWN, node->data.stmt_var_def.type);
  EXPECT_EQ(init_raw, node->data.stmt_var_def.init);
  EXPECT_EQ(nullptr, node->data.stmt_var_def.sym);
}

TEST(AstStmtVarDef, StoresAllDeclaredDataTypes) {
  const DataType types[] = {TYPE_UNKNOWN, TYPE_INT,  TYPE_DOUBLE,
                            TYPE_STRING,  TYPE_UNIT, TYPE_BOOLEAN};

  for (DataType type : types) {
    SCOPED_TRACE(type);
    StmtPtr stmt = make_var_def(false, "v", type, make_int(1), 2);
    ASSERT_NE(nullptr, stmt);
    EXPECT_EQ(type, stmt->data.stmt_var_def.type);
    EXPECT_EQ(nullptr, stmt->data.stmt_var_def.sym);
  }
}

TEST(AstStmtVarDef, NameIsCopiedNotShared) {
  std::string source = "total";
  StmtPtr stmt = make_var_def(true, source.c_str(), TYPE_INT, make_int(0), 1);

  source[0] = 'X';

  EXPECT_NE(source.c_str(), stmt->data.stmt_var_def.name);
  EXPECT_STREQ("total", stmt->data.stmt_var_def.name);
}

// ============================================================================
// Statements: STMT_ASSIGN
// ============================================================================

TEST(AstStmtAssign, FillsKindNameValueLineAndNullSym) {
  ExprPtr value = make_binary(OP_ADD, make_variable("x", 6), make_int(1, 6), 6);
  ExprNode* value_raw = value.get();

  StmtNode* node = nullptr;
  ASSERT_EQ(ERR_OK, ast_stmt_create_assign("x", value.get(), 6, &node));
  value.release();
  StmtPtr guard(node);

  EXPECT_EQ(STMT_ASSIGN, node->kind);
  EXPECT_EQ(6, node->line);
  EXPECT_STREQ("x", node->data.stmt_assign.name);
  EXPECT_EQ(value_raw, node->data.stmt_assign.value);
  EXPECT_EQ(nullptr, node->data.stmt_assign.sym);
}

TEST(AstStmtAssign, NameIsCopiedNotShared) {
  std::string source = "index";
  StmtPtr stmt = make_assign(source.c_str(), make_int(5), 3);

  source[0] = 'Z';

  EXPECT_NE(source.c_str(), stmt->data.stmt_assign.name);
  EXPECT_STREQ("index", stmt->data.stmt_assign.name);
}

// ============================================================================
// Statements: STMT_EXPR
// ============================================================================

TEST(AstStmtExpr, FillsKindExprAndLine) {
  ExprPtr expr = make_binary(OP_MUL, make_int(2, 11), make_int(3, 11), 11);
  ExprNode* expr_raw = expr.get();

  StmtNode* node = nullptr;
  ASSERT_EQ(ERR_OK, ast_stmt_create_expr(expr.get(), 11, &node));
  expr.release();
  StmtPtr guard(node);

  EXPECT_EQ(STMT_EXPR, node->kind);
  EXPECT_EQ(11, node->line);
  EXPECT_EQ(expr_raw, node->data.stmt_expr.expr);
}

TEST(AstStmtExpr, AcceptsUnitExpression) {
  ExprPtr unit = make_unit(15);
  ExprNode* unit_raw = unit.get();

  StmtPtr stmt = make_expr_stmt(std::move(unit), 15);

  EXPECT_EQ(STMT_EXPR, stmt->kind);
  EXPECT_EQ(15, stmt->line);
  EXPECT_EQ(unit_raw, stmt->data.stmt_expr.expr);
}

// ============================================================================
// Statements: STMT_RETURN
// ============================================================================

TEST(AstStmtReturn, WithExpressionFillsKindValueAndLine) {
  ExprPtr value = make_variable("result", 20);
  ExprNode* value_raw = value.get();

  StmtNode* node = nullptr;
  ASSERT_EQ(ERR_OK, ast_stmt_create_return(value.get(), 20, &node));
  value.release();
  StmtPtr guard(node);

  EXPECT_EQ(STMT_RETURN, node->kind);
  EXPECT_EQ(20, node->line);
  EXPECT_EQ(value_raw, node->data.stmt_return.value);
}

TEST(AstStmtReturn, StandaloneReturnHasNullValue) {
  StmtNode* node = nullptr;
  ASSERT_EQ(ERR_OK, ast_stmt_create_return(nullptr, 21, &node));
  StmtPtr guard(node);

  EXPECT_EQ(STMT_RETURN, node->kind);
  EXPECT_EQ(21, node->line);
  EXPECT_EQ(nullptr, node->data.stmt_return.value);
}

// ============================================================================
// Statements: STMT_IF
// ============================================================================

TEST(AstStmtIf, WithoutElseBlock) {
  ExprPtr cond = make_condition("x", OP_GT, 0, 10);
  BlockPtr then_block = make_unit_block(11);
  ExprNode* cond_raw = cond.get();
  Block* then_raw = then_block.get();

  StmtNode* node = nullptr;
  ASSERT_EQ(ERR_OK, ast_stmt_create_if(cond.get(), then_block.get(), nullptr, 10, &node));
  cond.release();
  then_block.release();
  StmtPtr guard(node);

  EXPECT_EQ(STMT_IF, node->kind);
  EXPECT_EQ(10, node->line);
  EXPECT_EQ(cond_raw, node->data.stmt_if.condition);
  EXPECT_EQ(then_raw, node->data.stmt_if.then_block);
  EXPECT_EQ(nullptr, node->data.stmt_if.else_block);
}

TEST(AstStmtIf, WithElseBlock) {
  ExprPtr cond = make_condition("x", OP_EQ, 0, 12);
  BlockPtr then_block = make_block();
  add_stmt(then_block.get(), make_return(make_int(1, 13), 13));
  BlockPtr else_block = make_block();
  add_stmt(else_block.get(), make_return(make_int(2, 15), 15));

  ExprNode* cond_raw = cond.get();
  Block* then_raw = then_block.get();
  Block* else_raw = else_block.get();

  StmtNode* node = nullptr;
  ASSERT_EQ(ERR_OK, ast_stmt_create_if(cond.get(), then_block.get(), else_block.get(), 12, &node));
  cond.release();
  then_block.release();
  else_block.release();
  StmtPtr guard(node);

  EXPECT_EQ(STMT_IF, node->kind);
  EXPECT_EQ(12, node->line);
  EXPECT_EQ(cond_raw, node->data.stmt_if.condition);
  EXPECT_EQ(then_raw, node->data.stmt_if.then_block);
  EXPECT_EQ(else_raw, node->data.stmt_if.else_block);
}

TEST(AstStmtIf, NestedElseIfChain) {
  // if (x < 0) then return -1 else if (x == 0) then return 0 else return 1
  BlockPtr final_else = make_block();
  add_stmt(final_else.get(), make_return(make_int(1, 16), 16));

  BlockPtr mid_then = make_block();
  add_stmt(mid_then.get(), make_return(make_int(0, 14), 14));

  StmtPtr inner_if =
      make_if(make_condition("x", OP_EQ, 0, 13), std::move(mid_then), std::move(final_else), 13);
  StmtNode* inner_if_raw = inner_if.get();

  BlockPtr outer_else = make_block();
  add_stmt(outer_else.get(), std::move(inner_if));

  BlockPtr outer_then = make_block();
  add_stmt(outer_then.get(), make_return(make_unary(OP_NEG, make_int(1, 11), 11), 11));

  StmtPtr outer_if =
      make_if(make_condition("x", OP_LT, 0, 10), std::move(outer_then), std::move(outer_else), 10);

  ASSERT_EQ(STMT_IF, outer_if->kind);
  ASSERT_NE(nullptr, outer_if->data.stmt_if.else_block);
  ASSERT_EQ(1, outer_if->data.stmt_if.else_block->statement_count);
  EXPECT_EQ(inner_if_raw, outer_if->data.stmt_if.else_block->statements[0]);
  EXPECT_EQ(STMT_IF, inner_if_raw->kind);
  ASSERT_NE(nullptr, inner_if_raw->data.stmt_if.else_block);
  EXPECT_EQ(1, inner_if_raw->data.stmt_if.else_block->statement_count);
}

// ============================================================================
// Statements: STMT_WHILE
// ============================================================================

TEST(AstStmtWhile, FillsKindConditionBodyAndLine) {
  ExprPtr cond = make_condition("i", OP_LT, 10, 30);
  BlockPtr body = make_block();
  add_stmt(body.get(),
           make_assign("i", make_binary(OP_ADD, make_variable("i", 31), make_int(1, 31), 31), 31));

  ExprNode* cond_raw = cond.get();
  Block* body_raw = body.get();

  StmtNode* node = nullptr;
  ASSERT_EQ(ERR_OK, ast_stmt_create_while(cond.get(), body.get(), 30, &node));
  cond.release();
  body.release();
  StmtPtr guard(node);

  EXPECT_EQ(STMT_WHILE, node->kind);
  EXPECT_EQ(30, node->line);
  EXPECT_EQ(cond_raw, node->data.stmt_while.condition);
  EXPECT_EQ(body_raw, node->data.stmt_while.body);
}

// ============================================================================
// Statements: STMT_FOR
// ============================================================================

TEST(AstStmtFor, InclusiveWithoutStepOrGuards) {
  ExprPtr from = make_int(0, 40);
  ExprPtr to = make_int(10, 40);
  BlockPtr body = make_unit_block(41);

  ExprNode* from_raw = from.get();
  ExprNode* to_raw = to.get();
  Block* body_raw = body.get();

  StmtNode* node = nullptr;
  ASSERT_EQ(ERR_OK, ast_stmt_create_for("i", from.get(), to.get(), true, nullptr, nullptr, 0,
                                        body.get(), 40, &node));
  from.release();
  to.release();
  body.release();
  StmtPtr guard(node);

  EXPECT_EQ(STMT_FOR, node->kind);
  EXPECT_EQ(40, node->line);
  EXPECT_STREQ("i", node->data.stmt_for.var_name);
  EXPECT_EQ(from_raw, node->data.stmt_for.from);
  EXPECT_EQ(to_raw, node->data.stmt_for.to);
  EXPECT_TRUE(node->data.stmt_for.inclusive);
  EXPECT_EQ(nullptr, node->data.stmt_for.step);
  EXPECT_EQ(nullptr, node->data.stmt_for.guards);
  EXPECT_EQ(0, node->data.stmt_for.guard_count);
  EXPECT_EQ(body_raw, node->data.stmt_for.body);
  EXPECT_EQ(nullptr, node->data.stmt_for.sym);
}

TEST(AstStmtFor, ExclusiveWithStep) {
  ExprPtr from = make_int(1, 45);
  ExprPtr to = make_int(20, 45);
  ExprPtr step = make_int(2, 45);
  BlockPtr body = make_unit_block(46);

  ExprNode* from_raw = from.get();
  ExprNode* to_raw = to.get();
  ExprNode* step_raw = step.get();
  Block* body_raw = body.get();

  StmtNode* node = nullptr;
  ASSERT_EQ(ERR_OK, ast_stmt_create_for("k", from.get(), to.get(), false, step.get(), nullptr, 0,
                                        body.get(), 45, &node));
  from.release();
  to.release();
  step.release();
  body.release();
  StmtPtr guard(node);

  EXPECT_EQ(STMT_FOR, node->kind);
  EXPECT_EQ(45, node->line);
  EXPECT_STREQ("k", node->data.stmt_for.var_name);
  EXPECT_EQ(from_raw, node->data.stmt_for.from);
  EXPECT_EQ(to_raw, node->data.stmt_for.to);
  EXPECT_FALSE(node->data.stmt_for.inclusive);
  EXPECT_EQ(step_raw, node->data.stmt_for.step);
  EXPECT_EQ(nullptr, node->data.stmt_for.guards);
  EXPECT_EQ(0, node->data.stmt_for.guard_count);
  EXPECT_EQ(body_raw, node->data.stmt_for.body);
  EXPECT_EQ(nullptr, node->data.stmt_for.sym);
}

TEST(AstStmtFor, WithMultipleMallocAllocatedGuards) {
  ExprPtr from = make_int(0, 50);
  ExprPtr to = make_int(100, 50);
  ExprPtr step = make_int(3, 50);
  BlockPtr body = make_unit_block(51);

  GuardArray guards(2);
  ExprPtr g0 = make_condition("idx", OP_NE, 9, 50);
  ExprPtr g1 = make_condition("idx", OP_LT, 50, 50);
  ExprNode* g0_raw = g0.get();
  ExprNode* g1_raw = g1.get();
  guards.set(0, std::move(g0));
  guards.set(1, std::move(g1));
  ExprNode** guards_raw = guards.get();

  StmtNode* node = nullptr;
  ASSERT_EQ(ERR_OK, ast_stmt_create_for("idx", from.get(), to.get(), true, step.get(), guards.get(),
                                        guards.count(), body.get(), 50, &node));
  from.release();
  to.release();
  step.release();
  guards.release();
  body.release();
  StmtPtr guard(node);

  EXPECT_EQ(STMT_FOR, node->kind);
  EXPECT_EQ(50, node->line);
  EXPECT_EQ(guards_raw, node->data.stmt_for.guards);
  ASSERT_EQ(2, node->data.stmt_for.guard_count);
  EXPECT_EQ(g0_raw, node->data.stmt_for.guards[0]);
  EXPECT_EQ(g1_raw, node->data.stmt_for.guards[1]);
  EXPECT_EQ(nullptr, node->data.stmt_for.sym);
}

TEST(AstStmtFor, VarNameIsCopiedNotShared) {
  std::string source = "iter";
  ExprPtr from = make_int(0);
  ExprPtr to = make_int(5);
  BlockPtr body = make_unit_block();

  StmtNode* node = nullptr;
  ASSERT_EQ(ERR_OK, ast_stmt_create_for(source.c_str(), from.get(), to.get(), true, nullptr,
                                        nullptr, 0, body.get(), 1, &node));
  from.release();
  to.release();
  body.release();
  StmtPtr guard(node);

  source[0] = 'X';

  EXPECT_NE(source.c_str(), node->data.stmt_for.var_name);
  EXPECT_STREQ("iter", node->data.stmt_for.var_name);
}

// ============================================================================
// Blocks
// ============================================================================

TEST(AstBlock, CreateReturnsEmptyBlock) {
  Block* block = nullptr;
  ASSERT_EQ(ERR_OK, ast_block_create(&block));
  BlockPtr guard(block);

  EXPECT_EQ(0, block->statement_count);
  EXPECT_GE(block->statement_capacity, 0);
}

TEST(AstBlock, AddSingleStatement) {
  BlockPtr block = make_block();
  StmtPtr stmt = make_return(make_int(7, 2), 2);
  StmtNode* stmt_raw = stmt.get();

  ASSERT_EQ(ERR_OK, ast_block_add(block.get(), stmt.get()));
  stmt.release();

  ASSERT_EQ(1, block->statement_count);
  EXPECT_GE(block->statement_capacity, 1);
  EXPECT_EQ(stmt_raw, block->statements[0]);
}

TEST(AstBlock, AddManyStatementsGrowsCapacityAndPreservesOrder) {
  constexpr int kStatementCount = 25;
  BlockPtr block = make_block();
  std::vector<StmtNode*> expected;
  expected.reserve(kStatementCount);

  for (int i = 0; i < kStatementCount; ++i) {
    std::string var_name = "v_" + std::to_string(i);
    StmtPtr stmt =
        make_var_def((i % 2) == 0, var_name.c_str(), TYPE_INT, make_int(i, i + 1), i + 1);
    expected.push_back(stmt.get());
    ASSERT_EQ(ERR_OK, ast_block_add(block.get(), stmt.get()));
    stmt.release();
  }

  ASSERT_EQ(kStatementCount, block->statement_count);
  EXPECT_GE(block->statement_capacity, kStatementCount);

  for (int i = 0; i < kStatementCount; ++i) {
    EXPECT_EQ(expected[i], block->statements[i]);
    EXPECT_EQ(i + 1, block->statements[i]->line);
    EXPECT_EQ(STMT_VAR_DEF, block->statements[i]->kind);
  }
}

TEST(AstBlock, NestedBlocksInsideControlFlow) {
  BlockPtr inner_then = make_block();
  add_stmt(inner_then.get(), make_assign("acc", make_int(1, 5), 5));

  BlockPtr while_body = make_block();
  add_stmt(while_body.get(),
           make_if(make_condition("acc", OP_LT, 10, 4), std::move(inner_then), nullptr, 4));

  BlockPtr outer = make_block();
  add_stmt(outer.get(), make_var_def(true, "acc", TYPE_INT, make_int(0, 2), 2));
  add_stmt(outer.get(), make_while(make_condition("acc", OP_NE, 10, 3), std::move(while_body), 3));
  add_stmt(outer.get(), make_return(make_variable("acc", 6), 6));

  ASSERT_EQ(3, outer->statement_count);
  EXPECT_EQ(STMT_VAR_DEF, outer->statements[0]->kind);
  ASSERT_EQ(STMT_WHILE, outer->statements[1]->kind);
  EXPECT_EQ(STMT_RETURN, outer->statements[2]->kind);

  Block* nested_while_body = outer->statements[1]->data.stmt_while.body;
  ASSERT_EQ(1, nested_while_body->statement_count);
  ASSERT_EQ(STMT_IF, nested_while_body->statements[0]->kind);
  EXPECT_EQ(1, nested_while_body->statements[0]->data.stmt_if.then_block->statement_count);
}

// ============================================================================
// Parameter lists (ParamList & ParamList arrays)
// ============================================================================

TEST(AstParamList, AddSingleParameter) {
  ParamListGuard list;

  ASSERT_EQ(ERR_OK, ast_paramlist_add(list.get(), "count", TYPE_INT));

  ASSERT_EQ(1u, list.get()->param_count);
  EXPECT_GE(list.get()->param_capacity, 1u);
  ASSERT_NE(nullptr, list.get()->params);
  EXPECT_STREQ("count", list.get()->params[0].name);
  EXPECT_EQ(TYPE_INT, list.get()->params[0].type);
}

TEST(AstParamList, NameIsCopiedNotShared) {
  std::string source = "amount";
  ParamListGuard list;

  ASSERT_EQ(ERR_OK, ast_paramlist_add(list.get(), source.c_str(), TYPE_DOUBLE));
  source[0] = 'X';

  ASSERT_EQ(1u, list.get()->param_count);
  EXPECT_NE(source.c_str(), list.get()->params[0].name);
  EXPECT_STREQ("amount", list.get()->params[0].name);
}

TEST(AstParamList, AddManyParametersGrowsCapacityAndPreservesOrder) {
  const DataType types[] = {TYPE_INT, TYPE_DOUBLE, TYPE_STRING, TYPE_UNIT, TYPE_BOOLEAN, TYPE_ANY};
  constexpr size_t kTypeCount = sizeof(types) / sizeof(types[0]);
  constexpr size_t kParamCount = 24;

  ParamListGuard list;
  for (size_t i = 0; i < kParamCount; ++i) {
    std::string name = "p_" + std::to_string(i);
    ASSERT_EQ(ERR_OK, ast_paramlist_add(list.get(), name.c_str(), types[i % kTypeCount]));
  }

  ASSERT_EQ(kParamCount, list.get()->param_count);
  EXPECT_GE(list.get()->param_capacity, kParamCount);

  for (size_t i = 0; i < kParamCount; ++i) {
    EXPECT_EQ("p_" + std::to_string(i), std::string(list.get()->params[i].name));
    EXPECT_EQ(types[i % kTypeCount], list.get()->params[i].type);
  }
}

TEST(AstParamList, DestroyFreesContentsAndZeroesStruct) {
  ParamList list = {nullptr, 0, 0};
  ASSERT_EQ(ERR_OK, ast_paramlist_add(&list, "a", TYPE_INT));
  ASSERT_EQ(ERR_OK, ast_paramlist_add(&list, "b", TYPE_STRING));

  ast_paramlist_destroy(&list);

  EXPECT_EQ(nullptr, list.params);
  EXPECT_EQ(0u, list.param_count);
  EXPECT_EQ(0u, list.param_capacity);

  // Destroying an already-zeroed ParamList again is safe.
  ast_paramlist_destroy(&list);
  EXPECT_EQ(nullptr, list.params);
  EXPECT_EQ(0u, list.param_count);
  EXPECT_EQ(0u, list.param_capacity);
}

TEST(AstParamLists, AddEmptyAndPopulatedLists) {
  ParamListsGuard lists;

  // First list: empty "()"
  ParamListGuard empty_list;
  ASSERT_EQ(ERR_OK, ast_paramlists_add(lists.lists_ptr(), lists.capacity_ptr(), lists.count_ptr(),
                                       empty_list.value()));
  empty_list.release();

  // Second list: "(x: Int, label: String)"
  ParamListGuard second_list;
  add_param(second_list, "x", TYPE_INT);
  add_param(second_list, "label", TYPE_STRING);
  ASSERT_EQ(ERR_OK, ast_paramlists_add(lists.lists_ptr(), lists.capacity_ptr(), lists.count_ptr(),
                                       second_list.value()));
  second_list.release();

  ASSERT_EQ(2, lists.count());
  EXPECT_GE(lists.capacity(), 2);
  ASSERT_NE(nullptr, lists.get());

  EXPECT_EQ(0u, lists.get()[0].param_count);
  ASSERT_EQ(2u, lists.get()[1].param_count);
  EXPECT_STREQ("x", lists.get()[1].params[0].name);
  EXPECT_EQ(TYPE_INT, lists.get()[1].params[0].type);
  EXPECT_STREQ("label", lists.get()[1].params[1].name);
  EXPECT_EQ(TYPE_STRING, lists.get()[1].params[1].type);
}

TEST(AstParamLists, AddManyListsGrowsCapacityAndPreservesOrder) {
  constexpr int kListCount = 18;
  ParamListsGuard lists;

  for (int i = 0; i < kListCount; ++i) {
    ParamListGuard current;
    if ((i % 3) != 0) {
      std::string p0 = "list" + std::to_string(i) + "_a";
      add_param(current, p0.c_str(), TYPE_INT);
      if ((i % 3) == 2) {
        std::string p1 = "list" + std::to_string(i) + "_b";
        add_param(current, p1.c_str(), TYPE_DOUBLE);
      }
    }
    ASSERT_EQ(ERR_OK, ast_paramlists_add(lists.lists_ptr(), lists.capacity_ptr(), lists.count_ptr(),
                                         current.value()));
    current.release();
  }

  ASSERT_EQ(kListCount, lists.count());
  EXPECT_GE(lists.capacity(), kListCount);

  for (int i = 0; i < kListCount; ++i) {
    size_t expected_params = static_cast<size_t>(i % 3);
    ASSERT_EQ(expected_params, lists.get()[i].param_count);
    if (expected_params >= 1u) {
      EXPECT_EQ("list" + std::to_string(i) + "_a", std::string(lists.get()[i].params[0].name));
      EXPECT_EQ(TYPE_INT, lists.get()[i].params[0].type);
    }
    if (expected_params == 2u) {
      EXPECT_EQ("list" + std::to_string(i) + "_b", std::string(lists.get()[i].params[1].name));
      EXPECT_EQ(TYPE_DOUBLE, lists.get()[i].params[1].type);
    }
  }
}

// ============================================================================
// Functions
// ============================================================================

TEST(AstFunc, RegularFunctionWithExplicitReturnType) {
  BlockPtr body = make_block();
  add_stmt(body.get(), make_return(make_int(42, 8), 8));
  Block* body_raw = body.get();

  FuncDef* func = nullptr;
  ASSERT_EQ(ERR_OK,
            ast_func_create("answer", false, nullptr, nullptr, 0, TYPE_INT, body.get(), 7, &func));
  body.release();
  FuncPtr guard(func);

  EXPECT_STREQ("answer", func->name);
  EXPECT_EQ(7, func->line);
  EXPECT_FALSE(func->is_main);
  EXPECT_EQ(nullptr, func->sym);
  EXPECT_FALSE(func->has_receiver);
  EXPECT_EQ(nullptr, func->param_lists);
  EXPECT_EQ(0, func->param_list_count);
  EXPECT_EQ(TYPE_INT, func->return_type);
  EXPECT_EQ(body_raw, func->body);
}

TEST(AstFunc, FunctionWithUnknownReturnType) {
  BlockPtr body = make_block();
  add_stmt(body.get(), make_return(make_double(3.14, 12), 12));

  FuncPtr func = make_func("pi", false, nullptr, TYPE_UNKNOWN, std::move(body), 11);

  EXPECT_STREQ("pi", func->name);
  EXPECT_FALSE(func->is_main);
  EXPECT_FALSE(func->has_receiver);
  EXPECT_EQ(TYPE_UNKNOWN, func->return_type);
  EXPECT_EQ(nullptr, func->sym);
  EXPECT_EQ(nullptr, func->param_lists);
  EXPECT_EQ(0, func->param_list_count);
}

TEST(AstFunc, MainFunctionAnnotatedWithAtMain) {
  BlockPtr body = make_unit_block(2);
  Block* body_raw = body.get();

  FuncPtr func = make_func("main", true, nullptr, TYPE_UNIT, std::move(body), 1);

  EXPECT_STREQ("main", func->name);
  EXPECT_EQ(1, func->line);
  EXPECT_TRUE(func->is_main);
  EXPECT_FALSE(func->has_receiver);
  EXPECT_EQ(TYPE_UNIT, func->return_type);
  EXPECT_EQ(body_raw, func->body);
  EXPECT_EQ(nullptr, func->sym);
}

TEST(AstFunc, NameIsCopiedNotShared) {
  std::string source = "compute";
  FuncPtr func = make_func(source.c_str(), false, nullptr, TYPE_UNIT, make_unit_block(), 1);

  source[0] = 'X';

  EXPECT_NE(source.c_str(), func->name);
  EXPECT_STREQ("compute", func->name);
}

TEST(AstFunc, FunctionWithSingleEmptyParameterList) {
  ParamListsGuard param_lists;
  ParamListGuard empty_list;
  add_param_list(param_lists, empty_list);
  ParamList* param_lists_raw = param_lists.get();

  FuncPtr func =
      make_func_with_params("ping", false, nullptr, param_lists, TYPE_UNIT, make_unit_block(2), 1);

  EXPECT_EQ(param_lists_raw, func->param_lists);
  ASSERT_EQ(1, func->param_list_count);
  EXPECT_EQ(0u, func->param_lists[0].param_count);
}

TEST(AstFunc, FunctionWithSinglePopulatedParameterList) {
  ParamListsGuard param_lists;
  ParamListGuard list;
  add_param(list, "a", TYPE_INT);
  add_param(list, "b", TYPE_INT);
  add_param_list(param_lists, list);
  ParamList* param_lists_raw = param_lists.get();

  BlockPtr body = make_block();
  add_stmt(body.get(),
           make_return(make_binary(OP_ADD, make_variable("a", 5), make_variable("b", 5), 5), 5));

  FuncPtr func =
      make_func_with_params("add", false, nullptr, param_lists, TYPE_INT, std::move(body), 4);

  EXPECT_EQ(param_lists_raw, func->param_lists);
  ASSERT_EQ(1, func->param_list_count);
  ASSERT_EQ(2u, func->param_lists[0].param_count);
  EXPECT_STREQ("a", func->param_lists[0].params[0].name);
  EXPECT_EQ(TYPE_INT, func->param_lists[0].params[0].type);
  EXPECT_STREQ("b", func->param_lists[0].params[1].name);
  EXPECT_EQ(TYPE_INT, func->param_lists[0].params[1].type);
}

TEST(AstFunc, FunctionWithMultipleParameterLists) {
  // def format(prefix: String)(value: Int, scale: Double)(): String
  ParamListsGuard param_lists;

  ParamListGuard first;
  add_param(first, "prefix", TYPE_STRING);
  add_param_list(param_lists, first);

  ParamListGuard second;
  add_param(second, "value", TYPE_INT);
  add_param(second, "scale", TYPE_DOUBLE);
  add_param_list(param_lists, second);

  ParamListGuard third;
  add_param_list(param_lists, third);

  ParamList* param_lists_raw = param_lists.get();
  FuncPtr func = make_func_with_params("format", false, nullptr, param_lists, TYPE_STRING,
                                       make_unit_block(10), 9);

  EXPECT_EQ(param_lists_raw, func->param_lists);
  ASSERT_EQ(3, func->param_list_count);

  ASSERT_EQ(1u, func->param_lists[0].param_count);
  EXPECT_STREQ("prefix", func->param_lists[0].params[0].name);
  EXPECT_EQ(TYPE_STRING, func->param_lists[0].params[0].type);

  ASSERT_EQ(2u, func->param_lists[1].param_count);
  EXPECT_STREQ("value", func->param_lists[1].params[0].name);
  EXPECT_EQ(TYPE_INT, func->param_lists[1].params[0].type);
  EXPECT_STREQ("scale", func->param_lists[1].params[1].name);
  EXPECT_EQ(TYPE_DOUBLE, func->param_lists[1].params[1].type);

  EXPECT_EQ(0u, func->param_lists[2].param_count);
}

TEST(AstFunc, ExtensionMethodDeepCopiesReceiverAndName) {
  char recv_name[] = "self";
  Param receiver = {recv_name, TYPE_STRING};

  BlockPtr body = make_block();
  add_stmt(body.get(), make_return(make_int(0, 15), 15));

  FuncDef* func = nullptr;
  ASSERT_EQ(ERR_OK,
            ast_func_create("size", false, &receiver, nullptr, 0, TYPE_INT, body.get(), 14, &func));
  body.release();
  FuncPtr guard(func);

  // Mutating caller's Param and its name buffer must not affect the created FuncDef.
  recv_name[0] = 'X';
  receiver.type = TYPE_DOUBLE;

  EXPECT_TRUE(func->has_receiver);
  EXPECT_EQ(TYPE_STRING, func->receiver.type);
  ASSERT_NE(nullptr, func->receiver.name);
  EXPECT_NE(recv_name, func->receiver.name);
  EXPECT_STREQ("self", func->receiver.name);
  EXPECT_EQ(nullptr, func->sym);
}

TEST(AstFunc, ExtensionMethodWithMultipleParameterLists) {
  char recv_name[] = "s";
  Param receiver = {recv_name, TYPE_STRING};

  ParamListsGuard param_lists;
  ParamListGuard first;
  add_param(first, "from", TYPE_INT);
  add_param_list(param_lists, first);

  ParamListGuard second;
  add_param(second, "to", TYPE_INT);
  add_param_list(param_lists, second);

  FuncPtr func = make_func_with_params("slice", false, &receiver, param_lists, TYPE_STRING,
                                       make_unit_block(21), 20);

  recv_name[0] = 'Z';

  EXPECT_TRUE(func->has_receiver);
  EXPECT_STREQ("s", func->receiver.name);
  EXPECT_EQ(TYPE_STRING, func->receiver.type);
  ASSERT_EQ(2, func->param_list_count);
  ASSERT_EQ(1u, func->param_lists[0].param_count);
  EXPECT_STREQ("from", func->param_lists[0].params[0].name);
  ASSERT_EQ(1u, func->param_lists[1].param_count);
  EXPECT_STREQ("to", func->param_lists[1].params[0].name);
}

TEST(AstFunc, SingleReceiverCanBeReusedAcrossMultipleExtensionMethods) {
  char recv_name[] = "n";
  Param shared_receiver = {recv_name, TYPE_INT};

  FuncPtr f1 = make_func("doubled", false, &shared_receiver, TYPE_INT, make_unit_block(2), 1);
  FuncPtr f2 = make_func("squared", false, &shared_receiver, TYPE_INT, make_unit_block(5), 4);

  recv_name[0] = 'Q';

  EXPECT_TRUE(f1->has_receiver);
  EXPECT_TRUE(f2->has_receiver);
  EXPECT_EQ(TYPE_INT, f1->receiver.type);
  EXPECT_EQ(TYPE_INT, f2->receiver.type);
  EXPECT_STREQ("n", f1->receiver.name);
  EXPECT_STREQ("n", f2->receiver.name);
  EXPECT_NE(f1->receiver.name, f2->receiver.name);
}

// ============================================================================
// Programs
// ============================================================================

TEST(AstProgram, CreateReturnsEmptyProgram) {
  Program* program = nullptr;
  ASSERT_EQ(ERR_OK, ast_program_create(&program));
  ProgramPtr guard(program);

  EXPECT_EQ(0, program->function_count);
  EXPECT_GE(program->function_capacity, 0);
}

TEST(AstProgram, AddMultipleFunctionsGrowsCapacityAndPreservesOrder) {
  constexpr int kFuncCount = 20;
  ProgramPtr program = make_program();
  std::vector<FuncDef*> expected;
  expected.reserve(kFuncCount);

  char recv_name[] = "r";
  Param receiver = {recv_name, TYPE_INT};

  for (int i = 0; i < kFuncCount; ++i) {
    std::string fn_name = "fn_" + std::to_string(i);
    bool is_main = (i == 0);
    const Param* recv = ((i % 3) == 1) ? &receiver : nullptr;
    DataType ret_type = is_main ? TYPE_UNIT : TYPE_INT;

    FuncPtr fn = make_func(fn_name.c_str(), is_main, recv, ret_type, make_unit_block(i + 1), i + 1);
    expected.push_back(fn.get());
    ASSERT_EQ(ERR_OK, ast_program_add_func(program.get(), fn.get()));
    fn.release();
  }

  ASSERT_EQ(kFuncCount, program->function_count);
  EXPECT_GE(program->function_capacity, kFuncCount);

  for (int i = 0; i < kFuncCount; ++i) {
    EXPECT_EQ(expected[i], program->functions[i]);
    EXPECT_EQ("fn_" + std::to_string(i), std::string(program->functions[i]->name));
    EXPECT_EQ(i + 1, program->functions[i]->line);
  }
}

// ============================================================================
// Invalid arguments & ownership preservation on failure
// ============================================================================

TEST(AstInvalidArgs, VarDefRejectsNullRequiredArgsWithoutTakingOwnership) {
  ExprPtr init = make_int(1);
  StmtNode* out = nullptr;

  EXPECT_EQ(ERR_INTERNAL, ast_stmt_create_var_def(true, nullptr, TYPE_INT, init.get(), 1, &out));
  EXPECT_EQ(nullptr, out);
  EXPECT_EQ(KIND_INT, init->kind);

  EXPECT_EQ(ERR_INTERNAL, ast_stmt_create_var_def(true, "x", TYPE_INT, nullptr, 1, &out));
  EXPECT_EQ(nullptr, out);

  EXPECT_EQ(ERR_INTERNAL, ast_stmt_create_var_def(false, "x", TYPE_INT, init.get(), 1, nullptr));
  EXPECT_EQ(KIND_INT, init->kind);
}

TEST(AstInvalidArgs, AssignRejectsNullRequiredArgsWithoutTakingOwnership) {
  ExprPtr value = make_int(2);
  StmtNode* out = nullptr;

  EXPECT_EQ(ERR_INTERNAL, ast_stmt_create_assign(nullptr, value.get(), 1, &out));
  EXPECT_EQ(nullptr, out);
  EXPECT_EQ(KIND_INT, value->kind);

  EXPECT_EQ(ERR_INTERNAL, ast_stmt_create_assign("x", nullptr, 1, &out));
  EXPECT_EQ(nullptr, out);

  EXPECT_EQ(ERR_INTERNAL, ast_stmt_create_assign("x", value.get(), 1, nullptr));
  EXPECT_EQ(KIND_INT, value->kind);
}

TEST(AstInvalidArgs, ExprStmtRejectsNullRequiredArgsWithoutTakingOwnership) {
  ExprPtr expr = make_unit();
  StmtNode* out = nullptr;

  EXPECT_EQ(ERR_INTERNAL, ast_stmt_create_expr(nullptr, 1, &out));
  EXPECT_EQ(nullptr, out);

  EXPECT_EQ(ERR_INTERNAL, ast_stmt_create_expr(expr.get(), 1, nullptr));
  EXPECT_EQ(KIND_UNIT, expr->kind);
}

TEST(AstInvalidArgs, ReturnRejectsNullOutputWithoutTakingOwnership) {
  ExprPtr value = make_int(99);

  EXPECT_EQ(ERR_INTERNAL, ast_stmt_create_return(nullptr, 1, nullptr));
  EXPECT_EQ(ERR_INTERNAL, ast_stmt_create_return(value.get(), 1, nullptr));
  EXPECT_EQ(KIND_INT, value->kind);
}

TEST(AstInvalidArgs, IfRejectsNullRequiredArgsWithoutTakingOwnership) {
  ExprPtr cond = make_condition("a", OP_LT, 5);
  BlockPtr then_block = make_unit_block();
  BlockPtr else_block = make_unit_block();
  StmtNode* out = nullptr;

  EXPECT_EQ(ERR_INTERNAL, ast_stmt_create_if(nullptr, then_block.get(), else_block.get(), 1, &out));
  EXPECT_EQ(nullptr, out);
  EXPECT_EQ(1, then_block->statement_count);
  EXPECT_EQ(1, else_block->statement_count);

  EXPECT_EQ(ERR_INTERNAL, ast_stmt_create_if(cond.get(), nullptr, else_block.get(), 1, &out));
  EXPECT_EQ(nullptr, out);
  EXPECT_EQ(KIND_BINARY, cond->kind);
  EXPECT_EQ(1, else_block->statement_count);

  EXPECT_EQ(ERR_INTERNAL,
            ast_stmt_create_if(cond.get(), then_block.get(), else_block.get(), 1, nullptr));
  EXPECT_EQ(KIND_BINARY, cond->kind);
  EXPECT_EQ(1, then_block->statement_count);
  EXPECT_EQ(1, else_block->statement_count);
}

TEST(AstInvalidArgs, WhileRejectsNullRequiredArgsWithoutTakingOwnership) {
  ExprPtr cond = make_condition("a", OP_GT, 0);
  BlockPtr body = make_unit_block();
  StmtNode* out = nullptr;

  EXPECT_EQ(ERR_INTERNAL, ast_stmt_create_while(nullptr, body.get(), 1, &out));
  EXPECT_EQ(nullptr, out);
  EXPECT_EQ(1, body->statement_count);

  EXPECT_EQ(ERR_INTERNAL, ast_stmt_create_while(cond.get(), nullptr, 1, &out));
  EXPECT_EQ(nullptr, out);
  EXPECT_EQ(KIND_BINARY, cond->kind);

  EXPECT_EQ(ERR_INTERNAL, ast_stmt_create_while(cond.get(), body.get(), 1, nullptr));
  EXPECT_EQ(KIND_BINARY, cond->kind);
  EXPECT_EQ(1, body->statement_count);
}

TEST(AstInvalidArgs, ForRejectsNullRequiredArgsWithoutTakingOwnership) {
  ExprPtr from = make_int(0);
  ExprPtr to = make_int(10);
  ExprPtr step = make_int(2);
  BlockPtr body = make_unit_block();
  GuardArray guards(1);
  guards.set(0, make_condition("i", OP_NE, 5));
  StmtNode* out = nullptr;

  EXPECT_EQ(ERR_INTERNAL, ast_stmt_create_for(nullptr, from.get(), to.get(), true, step.get(),
                                              guards.get(), guards.count(), body.get(), 1, &out));
  EXPECT_EQ(nullptr, out);

  EXPECT_EQ(ERR_INTERNAL, ast_stmt_create_for("i", nullptr, to.get(), true, step.get(),
                                              guards.get(), guards.count(), body.get(), 1, &out));
  EXPECT_EQ(nullptr, out);

  EXPECT_EQ(ERR_INTERNAL, ast_stmt_create_for("i", from.get(), nullptr, true, step.get(),
                                              guards.get(), guards.count(), body.get(), 1, &out));
  EXPECT_EQ(nullptr, out);

  EXPECT_EQ(ERR_INTERNAL, ast_stmt_create_for("i", from.get(), to.get(), true, step.get(),
                                              guards.get(), guards.count(), nullptr, 1, &out));
  EXPECT_EQ(nullptr, out);

  EXPECT_EQ(ERR_INTERNAL,
            ast_stmt_create_for("i", from.get(), to.get(), true, step.get(), guards.get(),
                                guards.count(), body.get(), 1, nullptr));

  // Verify all caller-owned resources remain intact and can be freed safely by RAII.
  EXPECT_EQ(KIND_INT, from->kind);
  EXPECT_EQ(KIND_INT, to->kind);
  EXPECT_EQ(KIND_INT, step->kind);
  EXPECT_EQ(KIND_BINARY, guards.get()[0]->kind);
  EXPECT_EQ(1, body->statement_count);
}

TEST(AstInvalidArgs, ForRejectsInvalidGuardsWithoutTakingOwnership) {
  ExprPtr from = make_int(0);
  ExprPtr to = make_int(10);
  ExprPtr step = make_int(1);
  BlockPtr body = make_unit_block();
  GuardArray guards(1);
  guards.set(0, make_condition("i", OP_LT, 8));
  StmtNode* out = nullptr;

  // Negative guard_count with nullptr guards
  EXPECT_EQ(ERR_INTERNAL, ast_stmt_create_for("i", from.get(), to.get(), true, step.get(), nullptr,
                                              -1, body.get(), 1, &out));
  EXPECT_EQ(nullptr, out);

  // Negative guard_count with non-null guards
  EXPECT_EQ(ERR_INTERNAL, ast_stmt_create_for("i", from.get(), to.get(), true, step.get(),
                                              guards.get(), -2, body.get(), 1, &out));
  EXPECT_EQ(nullptr, out);

  // Positive guard_count with nullptr guards
  EXPECT_EQ(ERR_INTERNAL, ast_stmt_create_for("i", from.get(), to.get(), false, step.get(), nullptr,
                                              2, body.get(), 1, &out));
  EXPECT_EQ(nullptr, out);

  EXPECT_EQ(KIND_INT, from->kind);
  EXPECT_EQ(KIND_INT, to->kind);
  EXPECT_EQ(KIND_INT, step->kind);
  EXPECT_EQ(KIND_BINARY, guards.get()[0]->kind);
  EXPECT_EQ(1, body->statement_count);
}

TEST(AstInvalidArgs, BlockCreateAndAddRejectNullArgsWithoutTakingOwnership) {
  EXPECT_EQ(ERR_INTERNAL, ast_block_create(nullptr));

  BlockPtr block = make_block();
  StmtPtr stmt = make_return(nullptr, 1);

  EXPECT_EQ(ERR_INTERNAL, ast_block_add(nullptr, stmt.get()));
  EXPECT_EQ(STMT_RETURN, stmt->kind);

  EXPECT_EQ(ERR_INTERNAL, ast_block_add(block.get(), nullptr));
  EXPECT_EQ(0, block->statement_count);
}

TEST(AstInvalidArgs, ParamListAddRejectsNullArgs) {
  ParamListGuard list;
  add_param(list, "existing", TYPE_INT);

  EXPECT_EQ(ERR_INTERNAL, ast_paramlist_add(nullptr, "x", TYPE_INT));
  EXPECT_EQ(ERR_INTERNAL, ast_paramlist_add(list.get(), nullptr, TYPE_INT));

  ASSERT_EQ(1u, list.get()->param_count);
  EXPECT_STREQ("existing", list.get()->params[0].name);
}

TEST(AstInvalidArgs, ParamListsAddRejectsNullArgsWithoutTakingOwnership) {
  ParamListsGuard lists;
  ParamListGuard list;
  add_param(list, "x", TYPE_INT);

  EXPECT_EQ(ERR_INTERNAL,
            ast_paramlists_add(nullptr, lists.capacity_ptr(), lists.count_ptr(), list.value()));
  EXPECT_EQ(0, lists.count());
  EXPECT_EQ(1u, list.get()->param_count);
  EXPECT_STREQ("x", list.get()->params[0].name);

  EXPECT_EQ(ERR_INTERNAL,
            ast_paramlists_add(lists.lists_ptr(), nullptr, lists.count_ptr(), list.value()));
  EXPECT_EQ(0, lists.count());
  EXPECT_EQ(1u, list.get()->param_count);

  EXPECT_EQ(ERR_INTERNAL,
            ast_paramlists_add(lists.lists_ptr(), lists.capacity_ptr(), nullptr, list.value()));
  EXPECT_EQ(nullptr, lists.get());
  EXPECT_EQ(1u, list.get()->param_count);
  EXPECT_STREQ("x", list.get()->params[0].name);
}

TEST(AstInvalidArgs, FuncCreateRejectsNullRequiredArgsWithoutTakingOwnership) {
  BlockPtr body = make_unit_block();
  FuncDef* out = nullptr;

  EXPECT_EQ(ERR_INTERNAL,
            ast_func_create(nullptr, false, nullptr, nullptr, 0, TYPE_UNIT, body.get(), 1, &out));
  EXPECT_EQ(nullptr, out);

  EXPECT_EQ(ERR_INTERNAL,
            ast_func_create("f", false, nullptr, nullptr, 0, TYPE_UNIT, nullptr, 1, &out));
  EXPECT_EQ(nullptr, out);

  EXPECT_EQ(ERR_INTERNAL,
            ast_func_create("f", false, nullptr, nullptr, 0, TYPE_UNIT, body.get(), 1, nullptr));

  Param bad_receiver = {nullptr, TYPE_INT};
  EXPECT_EQ(ERR_INTERNAL, ast_func_create("ext", false, &bad_receiver, nullptr, 0, TYPE_UNIT,
                                          body.get(), 1, &out));
  EXPECT_EQ(nullptr, out);

  EXPECT_EQ(1, body->statement_count);
}

TEST(AstInvalidArgs, FuncCreateRejectsInvalidParamListsWithoutTakingOwnership) {
  BlockPtr body = make_unit_block();
  ParamListsGuard lists;
  ParamListGuard list;
  add_param(list, "a", TYPE_INT);
  add_param_list(lists, list);
  FuncDef* out = nullptr;

  // Negative param_list_count with nullptr
  EXPECT_EQ(ERR_INTERNAL,
            ast_func_create("f", false, nullptr, nullptr, -1, TYPE_UNIT, body.get(), 1, &out));
  EXPECT_EQ(nullptr, out);

  // Negative param_list_count with non-null param_lists
  EXPECT_EQ(ERR_INTERNAL,
            ast_func_create("f", false, nullptr, lists.get(), -1, TYPE_UNIT, body.get(), 1, &out));
  EXPECT_EQ(nullptr, out);

  // Positive param_list_count with nullptr param_lists
  EXPECT_EQ(ERR_INTERNAL,
            ast_func_create("f", false, nullptr, nullptr, 1, TYPE_UNIT, body.get(), 1, &out));
  EXPECT_EQ(nullptr, out);

  // Valid param_lists with invalid other arguments must not take ownership of param_lists
  EXPECT_EQ(ERR_INTERNAL, ast_func_create(nullptr, false, nullptr, lists.get(), lists.count(),
                                          TYPE_UNIT, body.get(), 1, &out));
  EXPECT_EQ(nullptr, out);

  EXPECT_EQ(ERR_INTERNAL, ast_func_create("f", false, nullptr, lists.get(), lists.count(),
                                          TYPE_UNIT, nullptr, 1, &out));
  EXPECT_EQ(nullptr, out);

  EXPECT_EQ(ERR_INTERNAL, ast_func_create("f", false, nullptr, lists.get(), lists.count(),
                                          TYPE_UNIT, body.get(), 1, nullptr));

  Param bad_receiver = {nullptr, TYPE_INT};
  EXPECT_EQ(ERR_INTERNAL, ast_func_create("ext", false, &bad_receiver, lists.get(), lists.count(),
                                          TYPE_UNIT, body.get(), 1, &out));
  EXPECT_EQ(nullptr, out);

  EXPECT_EQ(1, body->statement_count);
  ASSERT_EQ(1, lists.count());
  EXPECT_EQ(1u, lists.get()[0].param_count);
  EXPECT_STREQ("a", lists.get()[0].params[0].name);
}

TEST(AstInvalidArgs, ProgramCreateAndAddRejectNullArgsWithoutTakingOwnership) {
  EXPECT_EQ(ERR_INTERNAL, ast_program_create(nullptr));

  ProgramPtr program = make_program();
  FuncPtr func = make_func("f", false, nullptr, TYPE_UNIT, make_unit_block(), 1);

  EXPECT_EQ(ERR_INTERNAL, ast_program_add_func(nullptr, func.get()));
  EXPECT_STREQ("f", func->name);

  EXPECT_EQ(ERR_INTERNAL, ast_program_add_func(program.get(), nullptr));
  EXPECT_EQ(0, program->function_count);
}

// ============================================================================
// Destruction & memory safety
// ============================================================================

TEST(AstDestroy, NullPointersAreAllowed) {
  ast_stmt_destroy(nullptr);
  ast_block_destroy(nullptr);
  ast_paramlist_destroy(nullptr);
  ast_paramlists_destroy(nullptr, 0);
  ast_func_destroy(nullptr);
  ast_program_destroy(nullptr);
  SUCCEED();
}

TEST(AstDestroy, DeeplyNestedProgramFreesAllOwnedMemoryCleanly) {
  // Run under AddressSanitizer or Valgrind to verify absence of leaks and double-frees.
  ProgramPtr program = make_program();

  // Function 1: regular function with multiple param lists, var_def, assign, for, while, if/else
  ParamListsGuard helper_params;
  ParamListGuard hp0;
  add_param(hp0, "seed", TYPE_INT);
  add_param(hp0, "offset", TYPE_DOUBLE);
  add_param_list(helper_params, hp0);
  ParamListGuard hp1;
  add_param(hp1, "tag", TYPE_STRING);
  add_param_list(helper_params, hp1);

  BlockPtr helper_body = make_block();

  ExprPtr converted_raw_int = make_int(5, 2);
  ExprNode* converted_node = nullptr;
  ASSERT_EQ(ERR_OK, ast_expr_create_int_to_double(converted_raw_int.get(), &converted_node));
  converted_raw_int.release();

  add_stmt(helper_body.get(),
           make_var_def(true, "d", TYPE_DOUBLE,
                        make_binary(OP_ADD, ExprPtr(converted_node), make_double(2.5, 2), 2), 2));
  add_stmt(helper_body.get(), make_var_def(false, "label", TYPE_STRING, make_string("loop", 3), 3));

  // Inner while inside for
  BlockPtr if_then = make_block();
  add_stmt(if_then.get(), make_assign("d", make_double(0.0, 7), 7));
  BlockPtr if_else = make_block();
  add_stmt(if_else.get(), make_expr_stmt(make_unit(9), 9));

  BlockPtr while_body = make_block();
  add_stmt(while_body.get(),
           make_if(make_condition("i", OP_GE, 3, 6), std::move(if_then), std::move(if_else), 6));

  BlockPtr for_body = make_block();
  add_stmt(for_body.get(), make_while(make_condition("i", OP_LT, 10, 5), std::move(while_body), 5));

  GuardArray guards(2);
  guards.set(0, make_condition("i", OP_NE, 2, 4));
  guards.set(1, make_condition("i", OP_LE, 8, 4));

  ExprPtr from = make_int(0, 4);
  ExprPtr to = make_int(10, 4);
  ExprPtr step = make_int(1, 4);
  StmtNode* for_stmt = nullptr;
  ASSERT_EQ(ERR_OK, ast_stmt_create_for("i", from.get(), to.get(), true, step.get(), guards.get(),
                                        guards.count(), for_body.get(), 4, &for_stmt));
  from.release();
  to.release();
  step.release();
  guards.release();
  for_body.release();
  add_stmt(helper_body.get(), StmtPtr(for_stmt));
  add_stmt(helper_body.get(), make_return(make_variable("d", 11), 11));

  add_func(program.get(), make_func_with_params("helper", false, nullptr, helper_params,
                                                TYPE_DOUBLE, std::move(helper_body), 1));

  // Function 2: extension method with parameter list
  char recv_name[] = "self";
  Param receiver = {recv_name, TYPE_STRING};
  ParamListsGuard ext_params;
  ParamListGuard ep0;
  add_param(ep0, "times", TYPE_INT);
  add_param_list(ext_params, ep0);

  BlockPtr ext_body = make_block();
  add_stmt(ext_body.get(), make_return(nullptr, 15));
  add_func(program.get(), make_func_with_params("repeat", false, &receiver, ext_params, TYPE_UNIT,
                                                std::move(ext_body), 14));

  // Function 3: @main with empty parameter list "()"
  ParamListsGuard main_params;
  ParamListGuard mp0;
  add_param_list(main_params, mp0);
  add_func(program.get(), make_func_with_params("main", true, nullptr, main_params, TYPE_UNIT,
                                                make_unit_block(18), 17));

  EXPECT_EQ(3, program->function_count);
}

TEST(AstDestroy, NonOwnedSymbolsAreNeverFreed) {
  // Stack-allocated dummy symbols: attempting to free any of them would trigger an immediate crash
  // or sanitizer error.
  Symbol var_sym{};
  var_sym.kind = SYM_VAR;
  var_sym.data.var.type = TYPE_INT;

  Symbol assign_sym{};
  assign_sym.kind = SYM_VAR;
  assign_sym.data.var.type = TYPE_INT;

  Symbol for_sym{};
  for_sym.kind = SYM_VAR;
  for_sym.data.var.type = TYPE_INT;

  Symbol func_sym{};
  func_sym.kind = SYM_FUNC;
  func_sym.data.func.return_type = TYPE_UNIT;

  {
    ProgramPtr program = make_program();
    BlockPtr body = make_block();

    StmtPtr var_def = make_var_def(true, "x", TYPE_INT, make_int(1, 2), 2);
    var_def->data.stmt_var_def.sym = &var_sym;
    add_stmt(body.get(), std::move(var_def));

    StmtPtr assign = make_assign("x", make_int(2, 3), 3);
    assign->data.stmt_assign.sym = &assign_sym;
    add_stmt(body.get(), std::move(assign));

    ExprPtr from = make_int(0, 4);
    ExprPtr to = make_int(3, 4);
    BlockPtr for_body = make_unit_block(5);
    StmtNode* for_node = nullptr;
    ASSERT_EQ(ERR_OK, ast_stmt_create_for("i", from.get(), to.get(), false, nullptr, nullptr, 0,
                                          for_body.get(), 4, &for_node));
    from.release();
    to.release();
    for_body.release();
    StmtPtr for_stmt(for_node);
    for_stmt->data.stmt_for.sym = &for_sym;
    add_stmt(body.get(), std::move(for_stmt));

    FuncPtr func = make_func("main", true, nullptr, TYPE_UNIT, std::move(body), 1);
    func->sym = &func_sym;
    add_func(program.get(), std::move(func));
  }

  // Stack symbols remain intact after the entire Program AST has been destroyed.
  EXPECT_EQ(SYM_VAR, var_sym.kind);
  EXPECT_EQ(SYM_VAR, assign_sym.kind);
  EXPECT_EQ(SYM_VAR, for_sym.kind);
  EXPECT_EQ(SYM_FUNC, func_sym.kind);
}