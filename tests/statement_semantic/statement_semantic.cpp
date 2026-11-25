#include <gtest/gtest.h>

#include <deque>
#include <string>
#include <utility>
#include <vector>

extern "C" {
#include "statement_semantic.h"
}

namespace {

using ParamSpec = std::pair<const char*, DataType>;
using ParamListsSpec = std::vector<std::vector<ParamSpec>>;

// Minimal RAII builder for a skeleton Program AST without relying on ast_*_create().
class MockProgram {
 public:
  MockProgram() {
    unit_expr_.kind = KIND_UNIT;
    unit_expr_.type = TYPE_UNKNOWN;
    unit_expr_.line = 1;

    unit_stmt_.kind = STMT_EXPR;
    unit_stmt_.line = 1;
    unit_stmt_.data.stmt_expr.expr = &unit_expr_;

    unit_stmt_ptr_ = &unit_stmt_;
    dummy_body_.statements = &unit_stmt_ptr_;
    dummy_body_.statement_count = 1;
  }

  FuncDef* addMain(const char* name = "main", DataType ret = TYPE_UNIT,
                   const ParamListsSpec& param_lists = {{}}) {
    return addFuncInternal(name, /*is_main=*/true, /*has_recv=*/false, nullptr, TYPE_UNKNOWN,
                           param_lists, ret);
  }

  FuncDef* addFunc(const char* name, DataType ret, const ParamListsSpec& param_lists = {{}}) {
    return addFuncInternal(name, /*is_main=*/false, /*has_recv=*/false, nullptr, TYPE_UNKNOWN,
                           param_lists, ret);
  }

  FuncDef* addExt(const char* recv_name, DataType recv_type, const char* name, DataType ret,
                  const ParamListsSpec& param_lists = {}) {
    return addFuncInternal(name, /*is_main=*/false, /*has_recv=*/true, recv_name, recv_type,
                           param_lists, ret);
  }

  Program* get() {
    program_.functions = func_ptrs_.empty() ? nullptr : func_ptrs_.data();
    program_.function_count = static_cast<int>(func_ptrs_.size());
    return &program_;
  }

 private:
  char* intern(const char* s) {
    strings_.emplace_back(s);
    return strings_.back().data();
  }

  FuncDef* addFuncInternal(const char* name, bool is_main, bool has_recv, const char* recv_name,
                           DataType recv_type, const ParamListsSpec& param_lists, DataType ret) {
    FuncDef fn{};
    fn.name = intern(name);
    fn.line = next_line_++;
    fn.is_main = is_main;
    fn.sym = nullptr;
    fn.has_receiver = has_recv;
    if (has_recv) {
      fn.receiver.name = intern(recv_name);
      fn.receiver.type = recv_type;
    }
    fn.return_type = ret;
    fn.body = &dummy_body_;

    if (!param_lists.empty()) {
      auto& lists_vec = param_list_storage_.emplace_back();
      lists_vec.reserve(param_lists.size());
      for (const auto& list_spec : param_lists) {
        auto& params_vec = param_storage_.emplace_back();
        params_vec.reserve(list_spec.size());
        for (const auto& [p_name, p_type] : list_spec) {
          params_vec.push_back(Param{intern(p_name), p_type});
        }
        ParamList pl{};
        pl.params = params_vec.empty() ? nullptr : params_vec.data();
        pl.param_count = params_vec.size();
        pl.param_capacity = params_vec.size();
        lists_vec.push_back(pl);
      }
      fn.param_lists = lists_vec.data();
      fn.param_list_count = static_cast<int>(lists_vec.size());
    }

    funcs_.push_back(fn);
    FuncDef* ptr = &funcs_.back();
    func_ptrs_.push_back(ptr);
    return ptr;
  }

  ExprNode unit_expr_{};
  StmtNode unit_stmt_{};
  StmtNode* unit_stmt_ptr_ = nullptr;
  Block dummy_body_{};

  std::deque<std::string> strings_;
  std::deque<std::vector<Param>> param_storage_;
  std::deque<std::vector<ParamList>> param_list_storage_;
  std::deque<FuncDef> funcs_;
  std::vector<FuncDef*> func_ptrs_;
  Program program_{};
  int next_line_ = 1;
};

class StatementSemanticTest : public ::testing::Test {
 protected:
  SymTable* table = nullptr;

  void TearDown() override {
    if (table != nullptr) {
      symtable_destroy(table);
      table = nullptr;
    }
  }

  ErrorCode run(MockProgram& prog) {
    if (table != nullptr) {
      symtable_destroy(table);
      table = nullptr;
    }
    return statement_semantic(prog.get(), &table);
  }
};

// ---- Invalid API arguments ----

TEST_F(StatementSemanticTest, InvalidArgsReturnInternal) {
  MockProgram prog;
  prog.addMain();

  EXPECT_EQ(statement_semantic(nullptr, &table), ERR_INTERNAL);
  EXPECT_EQ(statement_semantic(prog.get(), nullptr), ERR_INTERNAL);
}

// ---- Valid signatures & symtable insertion ----

TEST_F(StatementSemanticTest, ValidMainAndRegularFunctionsInserted) {
  MockProgram prog;
  FuncDef* main_fn = prog.addMain("run");
  FuncDef* add_fn = prog.addFunc("add", TYPE_DOUBLE, {{{"a", TYPE_INT}, {"b", TYPE_DOUBLE}}});
  FuncDef* inferred_fn = prog.addFunc("inferred", TYPE_UNKNOWN, {{{"text", TYPE_STRING}}});

  ASSERT_EQ(run(prog), ERR_OK);
  ASSERT_NE(table, nullptr);

  Symbol* sym = nullptr;
  ASSERT_EQ(symtable_lookup_func(table, "run", &sym), ERR_OK);
  EXPECT_EQ(main_fn->sym, sym);
  EXPECT_EQ(sym->kind, SYM_FUNC);
  EXPECT_TRUE(sym->data.func.is_main);
  EXPECT_EQ(sym->data.func.return_type, TYPE_UNIT);
  EXPECT_TRUE(sym->data.func.return_explicit);

  ASSERT_EQ(symtable_lookup_func(table, "add", &sym), ERR_OK);
  EXPECT_EQ(add_fn->sym, sym);
  EXPECT_FALSE(sym->data.func.is_main);
  EXPECT_EQ(sym->data.func.return_type, TYPE_DOUBLE);
  EXPECT_TRUE(sym->data.func.return_explicit);
  ASSERT_EQ(sym->data.func.param_lists.list_count, 1u);
  ASSERT_EQ(sym->data.func.param_lists.lists[0].param_count, 2u);
  EXPECT_STREQ(sym->data.func.param_lists.lists[0].params[0].name, "a");
  EXPECT_EQ(sym->data.func.param_lists.lists[0].params[0].type, TYPE_INT);
  EXPECT_STREQ(sym->data.func.param_lists.lists[0].params[1].name, "b");
  EXPECT_EQ(sym->data.func.param_lists.lists[0].params[1].type, TYPE_DOUBLE);

  ASSERT_EQ(symtable_lookup_func(table, "inferred", &sym), ERR_OK);
  EXPECT_EQ(inferred_fn->sym, sym);
  EXPECT_EQ(sym->data.func.return_type, TYPE_UNKNOWN);
  EXPECT_FALSE(sym->data.func.return_explicit);
}

TEST_F(StatementSemanticTest, ValidParamListsInserted) {
  MockProgram prog;
  prog.addMain();
  prog.addFunc("answer", TYPE_INT, {});                       // def answer: Int
  prog.addFunc("answerParens", TYPE_INT, {{}});               // def answerParens(): Int
  prog.addFunc("offset", TYPE_INT, {{}, {{"v", TYPE_INT}}});  // def offset()(v: Int): Int
  prog.addFunc("add3", TYPE_INT, {{{"a", TYPE_INT}}, {{"b", TYPE_INT}}, {{"c", TYPE_INT}}});

  ASSERT_EQ(run(prog), ERR_OK);

  Symbol* sym = nullptr;
  ASSERT_EQ(symtable_lookup_func(table, "answer", &sym), ERR_OK);
  EXPECT_EQ(sym->data.func.param_lists.list_count, 0u);

  ASSERT_EQ(symtable_lookup_func(table, "answerParens", &sym), ERR_OK);
  ASSERT_EQ(sym->data.func.param_lists.list_count, 1u);
  EXPECT_EQ(sym->data.func.param_lists.lists[0].param_count, 0u);

  ASSERT_EQ(symtable_lookup_func(table, "offset", &sym), ERR_OK);
  ASSERT_EQ(sym->data.func.param_lists.list_count, 2u);
  EXPECT_EQ(sym->data.func.param_lists.lists[0].param_count, 0u);
  ASSERT_EQ(sym->data.func.param_lists.lists[1].param_count, 1u);
  EXPECT_STREQ(sym->data.func.param_lists.lists[1].params[0].name, "v");

  ASSERT_EQ(symtable_lookup_func(table, "add3", &sym), ERR_OK);
  EXPECT_EQ(sym->data.func.param_lists.list_count, 3u);
}

TEST_F(StatementSemanticTest, ValidExtensionMethodsInserted) {
  MockProgram prog;
  prog.addMain();
  FuncDef* int_twice = prog.addExt("v", TYPE_INT, "twice", TYPE_INT, {});
  FuncDef* dbl_twice = prog.addExt("v", TYPE_DOUBLE, "twice", TYPE_DOUBLE, {});
  FuncDef* int_plus = prog.addExt("v", TYPE_INT, "plus", TYPE_INT, {{{"other", TYPE_INT}}});
  // Regular function with the same name as an extension method is allowed.
  prog.addFunc("twice", TYPE_UNIT, {{}});

  ASSERT_EQ(run(prog), ERR_OK);

  Symbol* sym = nullptr;
  ASSERT_EQ(symtable_find_ext(table, TYPE_INT, "twice", &sym), ERR_OK);
  EXPECT_EQ(int_twice->sym, sym);
  EXPECT_TRUE(sym->data.func.is_extension);
  EXPECT_STREQ(sym->data.func.receiver.name, "v");
  EXPECT_EQ(sym->data.func.receiver.type, TYPE_INT);
  EXPECT_EQ(sym->data.func.param_lists.list_count, 0u);

  ASSERT_EQ(symtable_find_ext(table, TYPE_DOUBLE, "twice", &sym), ERR_OK);
  EXPECT_EQ(dbl_twice->sym, sym);
  EXPECT_EQ(sym->data.func.receiver.type, TYPE_DOUBLE);

  ASSERT_EQ(symtable_find_ext(table, TYPE_INT, "plus", &sym), ERR_OK);
  EXPECT_EQ(int_plus->sym, sym);
  ASSERT_EQ(sym->data.func.param_lists.list_count, 1u);
  ASSERT_EQ(sym->data.func.param_lists.lists[0].param_count, 1u);
  EXPECT_STREQ(sym->data.func.param_lists.lists[0].params[0].name, "other");

  ASSERT_EQ(symtable_lookup_func(table, "twice", &sym), ERR_OK);
  EXPECT_FALSE(sym->data.func.is_extension);
}

// ---- @main validation errors ----

TEST_F(StatementSemanticTest, MissingMainReturnsUndef) {
  MockProgram empty_prog;
  EXPECT_EQ(run(empty_prog), ERR_UNDEF);

  MockProgram no_main;
  no_main.addFunc("helper", TYPE_INT, {{}});
  EXPECT_EQ(run(no_main), ERR_UNDEF);
}

TEST_F(StatementSemanticTest, MultipleMainReturnsRedef) {
  MockProgram prog;
  prog.addMain("first");
  prog.addMain("second");

  EXPECT_EQ(run(prog), ERR_REDEF);
}

TEST_F(StatementSemanticTest, MainWithParamsReturnsArgs) {
  MockProgram prog;
  prog.addMain("main", TYPE_UNIT, {{{"x", TYPE_INT}}});

  EXPECT_EQ(run(prog), ERR_ARGS);
}

TEST_F(StatementSemanticTest, MainWithNonUnitReturnReturnsType) {
  MockProgram prog;
  prog.addMain("main", TYPE_INT);

  EXPECT_EQ(run(prog), ERR_TYPE);
}

// ---- Redefinition errors ----

TEST_F(StatementSemanticTest, RedefinedFunctionReturnsRedef) {
  MockProgram prog;
  prog.addMain();
  prog.addFunc("foo", TYPE_INT, {{{"a", TYPE_INT}}});
  prog.addFunc("foo", TYPE_DOUBLE, {{{"a", TYPE_DOUBLE}}});

  EXPECT_EQ(run(prog), ERR_REDEF);
}

TEST_F(StatementSemanticTest, RedefinedBuiltinReturnsRedef) {
  MockProgram prog;
  prog.addMain();
  prog.addFunc("print", TYPE_UNIT, {{{"x", TYPE_INT}}});

  EXPECT_EQ(run(prog), ERR_REDEF);
}

TEST_F(StatementSemanticTest, DuplicateParamInSameListReturnsRedef) {
  MockProgram prog;
  prog.addMain();
  prog.addFunc("foo", TYPE_INT, {{{"x", TYPE_INT}, {"x", TYPE_DOUBLE}}});

  EXPECT_EQ(run(prog), ERR_REDEF);
}

TEST_F(StatementSemanticTest, DuplicateParamAcrossListsReturnsRedef) {
  MockProgram prog;
  prog.addMain();
  prog.addFunc("foo", TYPE_INT, {{{"x", TYPE_INT}}, {{"x", TYPE_DOUBLE}}});

  EXPECT_EQ(run(prog), ERR_REDEF);
}

TEST_F(StatementSemanticTest, RedefinedExtensionSameReceiverReturnsRedef) {
  MockProgram prog;
  prog.addMain();
  prog.addExt("a", TYPE_INT, "twice", TYPE_INT, {});
  prog.addExt("b", TYPE_INT, "twice", TYPE_INT, {{}});

  EXPECT_EQ(run(prog), ERR_REDEF);
}

TEST_F(StatementSemanticTest, ExtensionParamSameNameAsReceiverReturnsRedef) {
  MockProgram prog;
  prog.addMain();
  prog.addExt("x", TYPE_INT, "plus", TYPE_INT, {{{"x", TYPE_INT}}});

  EXPECT_EQ(run(prog), ERR_REDEF);
}

}  // namespace