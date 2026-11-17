#include <gtest/gtest.h>

#include <cstdio>
#include <vector>

extern "C" {
#include "symtable.h"
}

class SymTableTest : public ::testing::Test {
 protected:
  SymTable* table = nullptr;

  void SetUp() override {
    ASSERT_EQ(symtable_create(&table), ERR_OK);
    ASSERT_NE(table, nullptr);
  }

  void TearDown() override { symtable_destroy(table); }
};

/* ======== Lifecycle (create/destroy) ======== */
TEST(SymTableLifeCycleTest, CreateTable) {
  SymTable* table = nullptr;
  EXPECT_EQ(symtable_create(&table), ERR_OK);
  ASSERT_NE(table, nullptr);
  symtable_destroy(table);
}

TEST(SymTableLifeCycleTest, RejectsNullCreateOutput) {
  EXPECT_EQ(symtable_create(nullptr), ERR_INTERNAL);
}

TEST(SymTableLifeCycleTest, DestroyAcceptsNull) { symtable_destroy(nullptr); }

TEST(SymTableLifeCycleTest, CreateReturnsEmptyTable) {
  SymTable* table = nullptr;

  EXPECT_EQ(symtable_create(&table), ERR_OK);
  ASSERT_NE(table, nullptr);

  Symbol* symbol = nullptr;
  EXPECT_EQ(symtable_lookup_func(table, "missing", &symbol), ERR_UNDEF);
  EXPECT_EQ(symtable_current_func(table), nullptr);

  symtable_destroy(table);
}

TEST(SymTableLifeCycleTest, CreateInsertsAllBuiltinsIntoGlobalScope) {
  struct ExpectedBuiltin {
    const char* name;
    BuiltinId id;
    DataType return_type;
    std::vector<DataType> param_types;
  };

  SymTable* table = nullptr;
  ASSERT_EQ(symtable_create(&table), ERR_OK);
  ASSERT_NE(table, nullptr);
  EXPECT_EQ(symtable_current_func(table), nullptr);

  const std::vector<ExpectedBuiltin> expected_builtins = {
      {"print", BI_PRINT, TYPE_UNIT, {TYPE_ANY}},
      {"readLine", BI_READLINE, TYPE_STRING, {}},
      {"readInt", BI_READINT, TYPE_INT, {}},
      {"readDouble", BI_READDOUBLE, TYPE_DOUBLE, {}},
      {"readBoolean", BI_READBOOLEAN, TYPE_BOOLEAN, {}},
      {"toStr", BI_TOSTR, TYPE_STRING, {TYPE_ANY}},
      {"toInt", BI_TOINT, TYPE_INT, {TYPE_DOUBLE}},
      {"strLength", BI_STRLENGTH, TYPE_INT, {TYPE_STRING}},
      {"subStr", BI_SUBSTR, TYPE_STRING, {TYPE_STRING, TYPE_INT, TYPE_INT}},
      {"ord", BI_ORD, TYPE_INT, {TYPE_STRING, TYPE_INT}},
      {"chr", BI_CHR, TYPE_STRING, {TYPE_INT}},
  };

  for (const auto& expected : expected_builtins) {
    SCOPED_TRACE(expected.name);

    // 1. Must be found in global function namespace, NOT variable namespace
    Symbol* fn_sym = nullptr;
    ASSERT_EQ(symtable_lookup_func(table, expected.name, &fn_sym), ERR_OK);
    ASSERT_NE(fn_sym, nullptr);

    Symbol* var_sym = nullptr;
    EXPECT_EQ(symtable_lookup_var(table, expected.name, &var_sym), ERR_UNDEF);
    EXPECT_EQ(var_sym, nullptr);

    // 2. Verify basic Symbol & FuncData metadata
    EXPECT_EQ(fn_sym->kind, SYM_FUNC);
    EXPECT_STREQ(fn_sym->name, expected.name);
    EXPECT_EQ(fn_sym->data.func.builtin, expected.id);
    EXPECT_EQ(fn_sym->data.func.return_type, expected.return_type);
    EXPECT_TRUE(fn_sym->data.func.return_explicit);
    EXPECT_FALSE(fn_sym->data.func.is_main);
    EXPECT_FALSE(fn_sym->data.func.is_extension);
    EXPECT_EQ(fn_sym->data.func.analysis_state, ANALYSIS_DONE);

    // 3. Verify parameter list and parameter types match signature
    ASSERT_EQ(fn_sym->data.func.list_count, 1u);
    const ParamList& plist = fn_sym->data.func.lists[0];
    ASSERT_EQ(plist.param_count, expected.param_types.size());

    for (size_t i = 0; i < expected.param_types.size(); ++i) {
      EXPECT_EQ(plist.params[i].type, expected.param_types[i]);
      EXPECT_NE(plist.params[i].name, nullptr);
    }

    // 4. Attempting to redefine a built-in function must fail with ERR_REDEF
    Symbol* redef_sym = nullptr;
    EXPECT_EQ(symtable_insert_func(table, expected.name, expected.return_type, false, &redef_sym),
              ERR_REDEF);
    EXPECT_EQ(redef_sym, nullptr);
  }

  // Verify table is still strictly in the single global scope
  EXPECT_EQ(symtable_scope_pop(table), ERR_INTERNAL);

  symtable_destroy(table);
}

/* ======== insert+lookup ======== */
TEST_F(SymTableTest, InsertReturnsInitializedVariableSymbol) {
  Symbol* func = nullptr;
  Symbol* inserted = nullptr;

  ASSERT_EQ(symtable_insert_func(table, "host_func", TYPE_UNIT, false, &func), ERR_OK);
  ASSERT_EQ(symtable_enter_func(table, func), ERR_OK);
  ASSERT_EQ(symtable_insert_var(table, "counter", TYPE_DOUBLE, true, &inserted), ERR_OK);
  ASSERT_NE(inserted, nullptr);
  EXPECT_EQ(inserted->kind, SYM_VAR);
  ASSERT_NE(inserted->name, nullptr);
  EXPECT_STREQ(inserted->name, "counter");
  EXPECT_EQ(inserted->data.var.type, TYPE_DOUBLE);
  EXPECT_TRUE(inserted->data.var.is_mutable);
  EXPECT_FALSE(inserted->data.var.is_param);
  EXPECT_GT(inserted->data.var.unique_id, 0);
}

TEST_F(SymTableTest, InsertReturnsInitializedFunctionSymbol) {
  Symbol* inserted = nullptr;

  ASSERT_EQ(symtable_insert_func(table, "compute", TYPE_INT, false, &inserted), ERR_OK);
  ASSERT_NE(inserted, nullptr);
  EXPECT_EQ(inserted->kind, SYM_FUNC);
  ASSERT_NE(inserted->name, nullptr);
  EXPECT_STREQ(inserted->name, "compute");
  EXPECT_EQ(inserted->data.func.return_type, TYPE_INT);
  EXPECT_TRUE(inserted->data.func.return_explicit);
  EXPECT_EQ(inserted->data.func.analysis_state, ANALYSIS_NONE);
  EXPECT_FALSE(inserted->data.func.is_main);
  EXPECT_EQ(inserted->data.func.builtin, BI_NONE);
  EXPECT_STREQ(inserted->data.func.label, "fn$compute");
  EXPECT_EQ(inserted->data.func.lists, nullptr);
  EXPECT_EQ(inserted->data.func.list_count, 0u);
  EXPECT_EQ(inserted->data.func.locals, nullptr);
  EXPECT_EQ(inserted->data.func.local_count, 0u);
}

TEST_F(SymTableTest, InsertedMainFunctionGetsMainLabel) {
  Symbol* inserted = nullptr;

  ASSERT_EQ(symtable_insert_func(table, "entry_point", TYPE_UNIT, true, &inserted), ERR_OK);
  ASSERT_NE(inserted, nullptr);
  EXPECT_TRUE(inserted->data.func.is_main);
  EXPECT_TRUE(inserted->data.func.return_explicit);
  EXPECT_STREQ(inserted->data.func.label, "$main");
}

TEST_F(SymTableTest, InsertedFunctionImplicitReturnIsNotExplicit) {
  Symbol* inserted = nullptr;

  ASSERT_EQ(symtable_insert_func(table, "infer", TYPE_UNKNOWN, false, &inserted), ERR_OK);
  ASSERT_NE(inserted, nullptr);
  EXPECT_EQ(inserted->data.func.return_type, TYPE_UNKNOWN);
  EXPECT_FALSE(inserted->data.func.return_explicit);
}

TEST_F(SymTableTest, InsertCopiesTheName) {
  char name[] = "temporary";
  Symbol* func = nullptr;
  Symbol* inserted = nullptr;

  ASSERT_EQ(symtable_insert_func(table, "host_func", TYPE_UNIT, false, &func), ERR_OK);
  ASSERT_EQ(symtable_enter_func(table, func), ERR_OK);
  ASSERT_EQ(symtable_insert_var(table, name, TYPE_UNKNOWN, false, &inserted), ERR_OK);
  name[0] = 'X';

  ASSERT_NE(inserted, nullptr);
  EXPECT_STREQ(inserted->name, "temporary");
}

TEST_F(SymTableTest, InsertReturnsRedefForDuplicate) {
  Symbol* func = nullptr;
  Symbol* first = nullptr;
  Symbol* second = nullptr;

  ASSERT_EQ(symtable_insert_func(table, "host_func", TYPE_UNIT, false, &func), ERR_OK);
  ASSERT_EQ(symtable_enter_func(table, func), ERR_OK);
  ASSERT_EQ(symtable_insert_var(table, "duplicate", TYPE_UNKNOWN, false, &first), ERR_OK);
  EXPECT_EQ(symtable_insert_var(table, "duplicate", TYPE_UNKNOWN, false, &second), ERR_REDEF);
  EXPECT_EQ(second, nullptr);

  Symbol* found = nullptr;
  ASSERT_EQ(symtable_lookup_var(table, "duplicate", &found), ERR_OK);
  EXPECT_EQ(found, first);
  EXPECT_NE(second, first);
}

TEST_F(SymTableTest, LookupFindsInsertedSymbolAndReturnsSamePointer) {
  Symbol* func = nullptr;
  Symbol* inserted = nullptr;
  Symbol* found = nullptr;

  ASSERT_EQ(symtable_insert_func(table, "host_func", TYPE_UNIT, false, &func), ERR_OK);
  ASSERT_EQ(symtable_enter_func(table, func), ERR_OK);
  ASSERT_EQ(symtable_insert_var(table, "value", TYPE_UNKNOWN, false, &inserted), ERR_OK);
  ASSERT_EQ(symtable_lookup_var(table, "value", &found), ERR_OK);

  EXPECT_EQ(found, inserted);
}

TEST_F(SymTableTest, VariablesAndFunctionsHaveSeparateNamespaces) {
  Symbol* variable = nullptr;
  Symbol* function = nullptr;

  ASSERT_EQ(symtable_insert_func(table, "same_name", TYPE_UNKNOWN, false, &function), ERR_OK);
  ASSERT_EQ(symtable_enter_func(table, function), ERR_OK);
  ASSERT_EQ(symtable_insert_var(table, "same_name", TYPE_UNKNOWN, false, &variable), ERR_OK);

  Symbol* found_var = nullptr;
  Symbol* found_func = nullptr;
  ASSERT_EQ(symtable_lookup_var(table, "same_name", &found_var), ERR_OK);
  ASSERT_EQ(symtable_lookup_func(table, "same_name", &found_func), ERR_OK);
  EXPECT_EQ(found_var, variable);
  EXPECT_EQ(found_func, function);
}

TEST_F(SymTableTest, VariableUniqueIdsAreStrictlyMonotonicAcrossFunctions) {
  Symbol* fn1 = nullptr;
  Symbol* fn2 = nullptr;
  Symbol* v1 = nullptr;
  Symbol* v2 = nullptr;

  ASSERT_EQ(symtable_insert_func(table, "fn1", TYPE_UNIT, false, &fn1), ERR_OK);
  ASSERT_EQ(symtable_insert_func(table, "fn2", TYPE_UNIT, false, &fn2), ERR_OK);

  ASSERT_EQ(symtable_enter_func(table, fn1), ERR_OK);
  ASSERT_EQ(symtable_insert_var(table, "x", TYPE_INT, false, &v1), ERR_OK);
  symtable_leave_func(table);

  ASSERT_EQ(symtable_enter_func(table, fn2), ERR_OK);
  ASSERT_EQ(symtable_insert_var(table, "y", TYPE_INT, false, &v2), ERR_OK);
  symtable_leave_func(table);

  EXPECT_LT(v1->data.var.unique_id, v2->data.var.unique_id);
}

TEST_F(SymTableTest, LookupReturnsUndefinedForUnknownName) {
  Symbol* found = nullptr;

  EXPECT_EQ(symtable_lookup_var(table, "unknown", &found), ERR_UNDEF);
  EXPECT_EQ(found, nullptr);
}

TEST_F(SymTableTest, EmptyNamesCanBeInsertedAndLookedUp) {
  Symbol* func = nullptr;
  Symbol* inserted = nullptr;
  Symbol* found = nullptr;

  ASSERT_EQ(symtable_insert_func(table, "host_func", TYPE_UNIT, false, &func), ERR_OK);
  ASSERT_EQ(symtable_enter_func(table, func), ERR_OK);
  ASSERT_EQ(symtable_insert_var(table, "", TYPE_STRING, false, &inserted), ERR_OK);
  ASSERT_NE(inserted, nullptr);
  ASSERT_EQ(symtable_lookup_var(table, "", &found), ERR_OK);
  EXPECT_EQ(found, inserted);
  EXPECT_STREQ(found->name, "");
}

TEST_F(SymTableTest, OptionalOutputSymbolCanBeOmitted) {
  EXPECT_EQ(symtable_insert_func(table, "without_output_func", TYPE_UNIT, false, nullptr), ERR_OK);

  Symbol* func = nullptr;
  ASSERT_EQ(symtable_lookup_func(table, "without_output_func", &func), ERR_OK);
  ASSERT_NE(func, nullptr);

  ASSERT_EQ(symtable_enter_func(table, func), ERR_OK);
  EXPECT_EQ(symtable_insert_var(table, "without_output", TYPE_BOOLEAN, false, nullptr), ERR_OK);

  Symbol* found = nullptr;
  ASSERT_EQ(symtable_lookup_var(table, "without_output", &found), ERR_OK);
  ASSERT_NE(found, nullptr);
  EXPECT_EQ(found->kind, SYM_VAR);
}

TEST_F(SymTableTest, RejectsInvalidArguments) {
  Symbol* symbol = nullptr;

  EXPECT_EQ(symtable_insert_var(nullptr, "name", TYPE_INT, false, &symbol), ERR_INTERNAL);
  EXPECT_EQ(symtable_insert_var(table, nullptr, TYPE_INT, false, &symbol), ERR_INTERNAL);
  EXPECT_EQ(symtable_insert_func(nullptr, "name", TYPE_INT, false, &symbol), ERR_INTERNAL);
  EXPECT_EQ(symtable_insert_func(table, nullptr, TYPE_INT, false, &symbol), ERR_INTERNAL);
  EXPECT_EQ(symtable_lookup_var(nullptr, "name", &symbol), ERR_INTERNAL);
  EXPECT_EQ(symtable_lookup_var(table, nullptr, &symbol), ERR_INTERNAL);
  EXPECT_EQ(symtable_lookup_var(table, "name", nullptr), ERR_UNDEF);
  EXPECT_EQ(symtable_lookup_func(nullptr, "name", &symbol), ERR_INTERNAL);
  EXPECT_EQ(symtable_lookup_func(table, nullptr, &symbol), ERR_INTERNAL);
  EXPECT_EQ(symtable_lookup_func(table, "name", nullptr), ERR_UNDEF);
}

TEST_F(SymTableTest, LookupFindsManySymbolsAfterCollisionsAndGrowth) {
  constexpr int symbol_count = 32;
  char name[32];
  Symbol* func = nullptr;

  ASSERT_EQ(symtable_insert_func(table, "host_func", TYPE_UNIT, false, &func), ERR_OK);
  ASSERT_EQ(symtable_enter_func(table, func), ERR_OK);
  for (int index = 0; index < symbol_count; ++index) {
    std::snprintf(name, sizeof(name), "item_%d", index);
    Symbol* inserted = nullptr;
    ASSERT_EQ(symtable_insert_var(table, name, TYPE_UNKNOWN, false, &inserted), ERR_OK);
    ASSERT_NE(inserted, nullptr);
  }

  for (int index = 0; index < symbol_count; ++index) {
    std::snprintf(name, sizeof(name), "item_%d", index);
    Symbol* found = nullptr;
    ASSERT_EQ(symtable_lookup_var(table, name, &found), ERR_OK);
    ASSERT_NE(found, nullptr);
    EXPECT_STREQ(found->name, name);
  }
}

TEST_F(SymTableTest, GlobalFunctionsCanBeLookedUpFromInsideFunctionBody) {
  Symbol* helper_fn = nullptr;
  Symbol* main_fn = nullptr;
  ASSERT_EQ(symtable_insert_func(table, "helper", TYPE_INT, false, &helper_fn), ERR_OK);
  ASSERT_EQ(symtable_insert_func(table, "main", TYPE_UNIT, true, &main_fn), ERR_OK);

  ASSERT_EQ(symtable_enter_func(table, main_fn), ERR_OK);
  Symbol* found_global = nullptr;
  EXPECT_EQ(symtable_lookup_func(table, "helper", &found_global), ERR_OK);
  EXPECT_EQ(found_global, helper_fn);
  symtable_leave_func(table);
}

/* ======== paramlists+params ======== */
TEST_F(SymTableTest, FunctionParameterListsStartEmptyAndCanBeAdded) {
  Symbol* function = nullptr;
  ASSERT_EQ(symtable_insert_func(table, "overloaded", TYPE_UNIT, false, &function), ERR_OK);

  ASSERT_EQ(symtable_func_add_param_list(function), ERR_OK);
  ASSERT_EQ(symtable_func_add_param_list(function), ERR_OK);

  ASSERT_EQ(function->data.func.list_count, 2u);
  EXPECT_GE(function->data.func.list_capacity, function->data.func.list_count);
  EXPECT_EQ(function->data.func.lists[0].param_count, 0u);
  EXPECT_EQ(function->data.func.lists[1].param_count, 0u);
  EXPECT_EQ(function->data.func.lists[0].params, nullptr);
  EXPECT_EQ(function->data.func.lists[1].params, nullptr);
}

TEST_F(SymTableTest, FunctionParametersAreAppendedToLatestListAndNamesAreCopied) {
  Symbol* function = nullptr;
  ASSERT_EQ(symtable_insert_func(table, "overloaded", TYPE_UNIT, false, &function), ERR_OK);
  ASSERT_EQ(symtable_func_add_param_list(function), ERR_OK);

  char first_name[] = "first";
  ASSERT_EQ(symtable_func_add_param(function, first_name, TYPE_INT), ERR_OK);
  ASSERT_EQ(symtable_func_add_param(function, "second", TYPE_STRING), ERR_OK);
  first_name[0] = 'X';

  ASSERT_EQ(symtable_func_add_param_list(function), ERR_OK);
  ASSERT_EQ(symtable_func_add_param(function, "alternative", TYPE_BOOLEAN), ERR_OK);

  ASSERT_EQ(function->data.func.lists[0].param_count, 2u);
  ASSERT_EQ(function->data.func.lists[1].param_count, 1u);
  EXPECT_STREQ(function->data.func.lists[0].params[0].name, "first");
  EXPECT_EQ(function->data.func.lists[0].params[0].type, TYPE_INT);
  EXPECT_STREQ(function->data.func.lists[0].params[1].name, "second");
  EXPECT_EQ(function->data.func.lists[0].params[1].type, TYPE_STRING);
  EXPECT_STREQ(function->data.func.lists[1].params[0].name, "alternative");
  EXPECT_EQ(function->data.func.lists[1].params[0].type, TYPE_BOOLEAN);

  EXPECT_EQ(symtable_func_add_param(function, "first", TYPE_DOUBLE), ERR_REDEF);
  EXPECT_EQ(function->data.func.lists[0].param_count, 2u);
  EXPECT_EQ(function->data.func.lists[1].param_count, 1u);
}

TEST_F(SymTableTest, FunctionParamRejectsDuplicatesWithinSameAndAcrossMultipleLists) {
  Symbol* func_a = nullptr;
  Symbol* func_b = nullptr;
  ASSERT_EQ(symtable_insert_func(table, "func_a", TYPE_INT, false, &func_a), ERR_OK);
  ASSERT_EQ(symtable_insert_func(table, "func_b", TYPE_INT, false, &func_b), ERR_OK);

  // List 0: (x: Int, y: Double)
  ASSERT_EQ(symtable_func_add_param_list(func_a), ERR_OK);
  ASSERT_EQ(symtable_func_add_param(func_a, "x", TYPE_INT), ERR_OK);
  EXPECT_EQ(symtable_func_add_param(func_a, "x", TYPE_STRING), ERR_REDEF);
  EXPECT_EQ(func_a->data.func.lists[0].param_count, 1u);
  ASSERT_EQ(symtable_func_add_param(func_a, "y", TYPE_DOUBLE), ERR_OK);
  EXPECT_EQ(func_a->data.func.lists[0].param_count, 2u);

  // List 1: () - empty parameter list
  ASSERT_EQ(symtable_func_add_param_list(func_a), ERR_OK);

  // List 2: (z: String) - duplicates from List 0 must still be rejected
  ASSERT_EQ(symtable_func_add_param_list(func_a), ERR_OK);
  EXPECT_EQ(symtable_func_add_param(func_a, "x", TYPE_BOOLEAN), ERR_REDEF);
  EXPECT_EQ(symtable_func_add_param(func_a, "y", TYPE_UNIT), ERR_REDEF);
  EXPECT_EQ(func_a->data.func.lists[2].param_count, 0u);
  ASSERT_EQ(symtable_func_add_param(func_a, "z", TYPE_STRING), ERR_OK);
  EXPECT_EQ(symtable_func_add_param(func_a, "z", TYPE_INT), ERR_REDEF);
  EXPECT_EQ(func_a->data.func.lists[2].param_count, 1u);

  // Another function can reuse parameter names freely
  ASSERT_EQ(symtable_func_add_param_list(func_b), ERR_OK);
  EXPECT_EQ(symtable_func_add_param(func_b, "x", TYPE_STRING), ERR_OK);
  EXPECT_EQ(symtable_func_add_param(func_b, "y", TYPE_INT), ERR_OK);
  EXPECT_EQ(symtable_func_add_param(func_b, "z", TYPE_DOUBLE), ERR_OK);
}

TEST_F(SymTableTest, FunctionParamListsAndParamsGrowAcrossManyAdditions) {
  Symbol* function = nullptr;
  ASSERT_EQ(symtable_insert_func(table, "many_params", TYPE_UNIT, false, &function), ERR_OK);

  constexpr size_t list_total = 16;
  constexpr size_t params_per_list = 16;
  char param_name[32];

  for (size_t l = 0; l < list_total; ++l) {
    ASSERT_EQ(symtable_func_add_param_list(function), ERR_OK);
    // Keep odd lists populated and every 4th list empty to test mixed layouts
    if (l % 4 == 0) {
      continue;
    }
    for (size_t p = 0; p < params_per_list; ++p) {
      std::snprintf(param_name, sizeof(param_name), "p_%zu_%zu", l, p);
      ASSERT_EQ(symtable_func_add_param(function, param_name, TYPE_INT), ERR_OK);
    }
  }

  ASSERT_EQ(function->data.func.list_count, list_total);
  EXPECT_GE(function->data.func.list_capacity, list_total);

  for (size_t l = 0; l < list_total; ++l) {
    if (l % 4 == 0) {
      EXPECT_EQ(function->data.func.lists[l].param_count, 0u);
      EXPECT_EQ(function->data.func.lists[l].params, nullptr);
    } else {
      ASSERT_EQ(function->data.func.lists[l].param_count, params_per_list);
      EXPECT_GE(function->data.func.lists[l].param_capacity, params_per_list);
      for (size_t p = 0; p < params_per_list; ++p) {
        std::snprintf(param_name, sizeof(param_name), "p_%zu_%zu", l, p);
        EXPECT_STREQ(function->data.func.lists[l].params[p].name, param_name);
        EXPECT_EQ(function->data.func.lists[l].params[p].type, TYPE_INT);
      }
    }
  }
}

TEST_F(SymTableTest, FunctionParamHelpersRejectInvalidArguments) {
  Symbol* func = nullptr;
  Symbol* var = nullptr;
  ASSERT_EQ(symtable_insert_func(table, "valid_func", TYPE_UNIT, false, &func), ERR_OK);

  // Adding a parameter before any parameter list exists must fail
  EXPECT_EQ(symtable_func_add_param(func, "orphan", TYPE_INT), ERR_INTERNAL);

  // Null pointers must fail
  EXPECT_EQ(symtable_func_add_param_list(nullptr), ERR_INTERNAL);
  EXPECT_EQ(symtable_func_add_param(nullptr, "param", TYPE_INT), ERR_INTERNAL);

  ASSERT_EQ(symtable_func_add_param_list(func), ERR_OK);
  EXPECT_EQ(symtable_func_add_param(func, nullptr, TYPE_INT), ERR_INTERNAL);

  // Passing a variable symbol instead of a function symbol must fail
  ASSERT_EQ(symtable_enter_func(table, func), ERR_OK);
  ASSERT_EQ(symtable_insert_var(table, "local_var", TYPE_INT, false, &var), ERR_OK);
  ASSERT_NE(var, nullptr);
  EXPECT_EQ(symtable_func_add_param_list(var), ERR_INTERNAL);
  EXPECT_EQ(symtable_func_add_param(var, "param", TYPE_INT), ERR_INTERNAL);
  symtable_leave_func(table);
}

/* ======== scopes ======== */
TEST_F(SymTableTest, RejectsGlobalVariableInsertionAndGlobalScopePop) {
  Symbol* inserted = nullptr;
  EXPECT_EQ(symtable_insert_var(table, "global_var", TYPE_INT, false, &inserted), ERR_INTERNAL);
  EXPECT_EQ(inserted, nullptr);
  EXPECT_EQ(symtable_scope_pop(table), ERR_INTERNAL);
}

TEST_F(SymTableTest, RejectsFunctionInsertionOutsideGlobalScope) {
  Symbol* global_func = nullptr;
  ASSERT_EQ(symtable_insert_func(table, "global_func", TYPE_UNIT, false, &global_func), ERR_OK);

  Symbol* inserted = nullptr;
  ASSERT_EQ(symtable_enter_func(table, global_func), ERR_OK);
  EXPECT_EQ(symtable_insert_func(table, "nested_in_func", TYPE_UNIT, false, &inserted),
            ERR_INTERNAL);
  EXPECT_EQ(inserted, nullptr);

  ASSERT_EQ(symtable_scope_push(table), ERR_OK);
  EXPECT_EQ(symtable_insert_func(table, "nested_in_block", TYPE_UNIT, false, &inserted),
            ERR_INTERNAL);
  EXPECT_EQ(inserted, nullptr);
  ASSERT_EQ(symtable_scope_pop(table), ERR_OK);

  symtable_leave_func(table);
}

TEST_F(SymTableTest, ScopePushAndPopControlVariableVisibility) {
  Symbol* func = nullptr;
  Symbol* outer = nullptr;
  ASSERT_EQ(symtable_insert_func(table, "scoped_func", TYPE_UNIT, false, &func), ERR_OK);
  ASSERT_EQ(symtable_enter_func(table, func), ERR_OK);
  ASSERT_EQ(symtable_insert_var(table, "value", TYPE_INT, false, &outer), ERR_OK);

  ASSERT_EQ(symtable_scope_push(table), ERR_OK);
  Symbol* inner = nullptr;
  ASSERT_EQ(symtable_insert_var(table, "value", TYPE_DOUBLE, true, &inner), ERR_OK);

  Symbol* found = nullptr;
  ASSERT_EQ(symtable_lookup_var(table, "value", &found), ERR_OK);
  EXPECT_EQ(found, inner);

  ASSERT_EQ(symtable_scope_pop(table), ERR_OK);
  ASSERT_EQ(symtable_lookup_var(table, "value", &found), ERR_OK);
  EXPECT_EQ(found, outer);

  symtable_leave_func(table);
  EXPECT_EQ(symtable_lookup_var(table, "value", &found), ERR_UNDEF);
  EXPECT_EQ(symtable_scope_pop(table), ERR_INTERNAL);
}

/* ======== function bodies (enter_func, leave_func, current_func) ======== */
TEST_F(SymTableTest, FunctionAnalysisStateTransitions) {
  Symbol* func = nullptr;
  ASSERT_EQ(symtable_insert_func(table, "analyze_me", TYPE_INT, false, &func), ERR_OK);
  EXPECT_EQ(func->data.func.analysis_state, ANALYSIS_NONE);

  func->data.func.analysis_state = ANALYSIS_IN_PROGRESS;
  EXPECT_EQ(func->data.func.analysis_state, ANALYSIS_IN_PROGRESS);

  func->data.func.analysis_state = ANALYSIS_DONE;
  EXPECT_EQ(func->data.func.analysis_state, ANALYSIS_DONE);
}

TEST_F(SymTableTest, CurrentFuncTracksActiveFunctionAcrossScopes) {
  EXPECT_EQ(symtable_current_func(nullptr), nullptr);
  EXPECT_EQ(symtable_current_func(table), nullptr);

  Symbol* func = nullptr;
  ASSERT_EQ(symtable_insert_func(table, "active_fn", TYPE_INT, false, &func), ERR_OK);
  EXPECT_EQ(symtable_current_func(table), nullptr);

  ASSERT_EQ(symtable_enter_func(table, func), ERR_OK);
  EXPECT_EQ(symtable_current_func(table), func);

  ASSERT_EQ(symtable_scope_push(table), ERR_OK);
  EXPECT_EQ(symtable_current_func(table), func);

  ASSERT_EQ(symtable_scope_pop(table), ERR_OK);
  EXPECT_EQ(symtable_current_func(table), func);

  symtable_leave_func(table);
  EXPECT_EQ(symtable_current_func(table), nullptr);
}

TEST_F(SymTableTest, EnterAndLeaveFuncHandleInvalidArgumentsGracefully) {
  Symbol* func = nullptr;
  Symbol* var = nullptr;
  ASSERT_EQ(symtable_insert_func(table, "valid_fn", TYPE_UNIT, false, &func), ERR_OK);

  EXPECT_EQ(symtable_enter_func(nullptr, func), ERR_INTERNAL);
  EXPECT_EQ(symtable_enter_func(table, nullptr), ERR_INTERNAL);
  EXPECT_EQ(symtable_current_func(table), nullptr);

  // Leaving when not inside any function should be a safe no-op
  symtable_leave_func(nullptr);
  symtable_leave_func(table);
  EXPECT_EQ(symtable_current_func(table), nullptr);

  // Entering with a variable symbol must fail and preserve current function state
  ASSERT_EQ(symtable_enter_func(table, func), ERR_OK);
  ASSERT_EQ(symtable_insert_var(table, "v", TYPE_INT, false, &var), ERR_OK);
  EXPECT_EQ(symtable_enter_func(table, var), ERR_INTERNAL);
  EXPECT_EQ(symtable_current_func(table), func);

  symtable_leave_func(table);
  EXPECT_EQ(symtable_current_func(table), nullptr);
}

TEST_F(SymTableTest, EnterFuncWorksForParameterlessAndEmptyParamListFunctions) {
  Symbol* parameterless = nullptr;
  Symbol* empty_lists = nullptr;

  // def answer: Int = 40 (no parameter lists)
  ASSERT_EQ(symtable_insert_func(table, "answer", TYPE_INT, false, &parameterless), ERR_OK);
  ASSERT_EQ(symtable_enter_func(table, parameterless), ERR_OK);
  EXPECT_EQ(symtable_current_func(table), parameterless);
  EXPECT_EQ(parameterless->data.func.local_count, 0u);

  Symbol* local = nullptr;
  ASSERT_EQ(symtable_insert_var(table, "tmp", TYPE_INT, false, &local), ERR_OK);
  EXPECT_EQ(parameterless->data.func.local_count, 1u);
  symtable_leave_func(table);

  // def noop()(): Unit = () (two empty parameter lists)
  ASSERT_EQ(symtable_insert_func(table, "noop", TYPE_UNIT, false, &empty_lists), ERR_OK);
  ASSERT_EQ(symtable_func_add_param_list(empty_lists), ERR_OK);
  ASSERT_EQ(symtable_func_add_param_list(empty_lists), ERR_OK);

  ASSERT_EQ(symtable_enter_func(table, empty_lists), ERR_OK);
  EXPECT_EQ(symtable_current_func(table), empty_lists);
  EXPECT_EQ(empty_lists->data.func.local_count, 0u);
  symtable_leave_func(table);
}

TEST_F(SymTableTest, EnterFuncDeclaresAllParametersFromMultipleParamLists) {
  Symbol* func = nullptr;
  ASSERT_EQ(symtable_insert_func(table, "combine", TYPE_STRING, false, &func), ERR_OK);

  // def combine(a: Int, b: Double)()(c: String): String
  ASSERT_EQ(symtable_func_add_param_list(func), ERR_OK);
  ASSERT_EQ(symtable_func_add_param(func, "a", TYPE_INT), ERR_OK);
  ASSERT_EQ(symtable_func_add_param(func, "b", TYPE_DOUBLE), ERR_OK);
  ASSERT_EQ(symtable_func_add_param_list(func), ERR_OK);
  ASSERT_EQ(symtable_func_add_param_list(func), ERR_OK);
  ASSERT_EQ(symtable_func_add_param(func, "c", TYPE_STRING), ERR_OK);

  ASSERT_EQ(symtable_enter_func(table, func), ERR_OK);

  Symbol* param_a = nullptr;
  Symbol* param_b = nullptr;
  Symbol* param_c = nullptr;
  ASSERT_EQ(symtable_lookup_var(table, "a", &param_a), ERR_OK);
  ASSERT_EQ(symtable_lookup_var(table, "b", &param_b), ERR_OK);
  ASSERT_EQ(symtable_lookup_var(table, "c", &param_c), ERR_OK);

  ASSERT_NE(param_a, nullptr);
  EXPECT_EQ(param_a->kind, SYM_VAR);
  EXPECT_STREQ(param_a->name, "a");
  EXPECT_EQ(param_a->data.var.type, TYPE_INT);
  EXPECT_FALSE(param_a->data.var.is_mutable);
  EXPECT_TRUE(param_a->data.var.is_param);
  EXPECT_GT(param_a->data.var.unique_id, 0);

  ASSERT_NE(param_b, nullptr);
  EXPECT_EQ(param_b->kind, SYM_VAR);
  EXPECT_STREQ(param_b->name, "b");
  EXPECT_EQ(param_b->data.var.type, TYPE_DOUBLE);
  EXPECT_FALSE(param_b->data.var.is_mutable);
  EXPECT_TRUE(param_b->data.var.is_param);
  EXPECT_GT(param_b->data.var.unique_id, 0);

  ASSERT_NE(param_c, nullptr);
  EXPECT_EQ(param_c->kind, SYM_VAR);
  EXPECT_STREQ(param_c->name, "c");
  EXPECT_EQ(param_c->data.var.type, TYPE_STRING);
  EXPECT_FALSE(param_c->data.var.is_mutable);
  EXPECT_TRUE(param_c->data.var.is_param);
  EXPECT_GT(param_c->data.var.unique_id, 0);

  symtable_leave_func(table);
}

TEST_F(SymTableTest, ParametersCannotBeRedeclaredInBodyScopeButCanBeShadowedInNestedScope) {
  Symbol* func = nullptr;
  ASSERT_EQ(symtable_insert_func(table, "shadow_test", TYPE_INT, false, &func), ERR_OK);
  ASSERT_EQ(symtable_func_add_param_list(func), ERR_OK);
  ASSERT_EQ(symtable_func_add_param(func, "param", TYPE_INT), ERR_OK);

  ASSERT_EQ(symtable_enter_func(table, func), ERR_OK);

  Symbol* original_param = nullptr;
  ASSERT_EQ(symtable_lookup_var(table, "param", &original_param), ERR_OK);
  ASSERT_NE(original_param, nullptr);
  EXPECT_TRUE(original_param->data.var.is_param);

  // Redeclaring parameter in the same function body scope must fail with ERR_REDEF
  Symbol* redef = nullptr;
  EXPECT_EQ(symtable_insert_var(table, "param", TYPE_STRING, true, &redef), ERR_REDEF);
  EXPECT_EQ(redef, nullptr);

  // Shadowing parameter in a nested block scope is allowed
  ASSERT_EQ(symtable_scope_push(table), ERR_OK);
  Symbol* shadowed = nullptr;
  ASSERT_EQ(symtable_insert_var(table, "param", TYPE_STRING, true, &shadowed), ERR_OK);
  ASSERT_NE(shadowed, nullptr);
  EXPECT_NE(shadowed, original_param);
  EXPECT_FALSE(shadowed->data.var.is_param);
  EXPECT_TRUE(shadowed->data.var.is_mutable);
  EXPECT_EQ(shadowed->data.var.type, TYPE_STRING);

  Symbol* found = nullptr;
  ASSERT_EQ(symtable_lookup_var(table, "param", &found), ERR_OK);
  EXPECT_EQ(found, shadowed);

  // Popping nested scope restores visibility of the parameter
  ASSERT_EQ(symtable_scope_pop(table), ERR_OK);
  ASSERT_EQ(symtable_lookup_var(table, "param", &found), ERR_OK);
  EXPECT_EQ(found, original_param);

  symtable_leave_func(table);
}

TEST_F(SymTableTest, FunctionLocalsPersistAfterScopePopAndLeaveFunc) {
  Symbol* func = nullptr;
  ASSERT_EQ(symtable_insert_func(table, "track_locals", TYPE_UNIT, false, &func), ERR_OK);
  ASSERT_EQ(symtable_func_add_param_list(func), ERR_OK);
  ASSERT_EQ(symtable_func_add_param(func, "p1", TYPE_INT), ERR_OK);
  ASSERT_EQ(symtable_func_add_param(func, "p2", TYPE_DOUBLE), ERR_OK);

  ASSERT_EQ(symtable_enter_func(table, func), ERR_OK);
  Symbol* p1 = nullptr;
  Symbol* p2 = nullptr;
  ASSERT_EQ(symtable_lookup_var(table, "p1", &p1), ERR_OK);
  ASSERT_EQ(symtable_lookup_var(table, "p2", &p2), ERR_OK);

  Symbol* body_var = nullptr;
  ASSERT_EQ(symtable_insert_var(table, "body_var", TYPE_STRING, true, &body_var), ERR_OK);

  ASSERT_EQ(symtable_scope_push(table), ERR_OK);
  Symbol* nested_var = nullptr;
  ASSERT_EQ(symtable_insert_var(table, "nested_var", TYPE_BOOLEAN, false, &nested_var), ERR_OK);
  ASSERT_EQ(symtable_scope_pop(table), ERR_OK);

  // nested_var is no longer visible by lookup after scope_pop
  Symbol* found = nullptr;
  EXPECT_EQ(symtable_lookup_var(table, "nested_var", &found), ERR_UNDEF);

  symtable_leave_func(table);

  // After leaving the function, all parameters and locals remain reachable via func->data.func.locals
  ASSERT_EQ(func->data.func.local_count, 4u);
  EXPECT_GE(func->data.func.local_capacity, func->data.func.local_count);
  ASSERT_NE(func->data.func.locals, nullptr);
  EXPECT_EQ(func->data.func.locals[0], p1);
  EXPECT_EQ(func->data.func.locals[1], p2);
  EXPECT_EQ(func->data.func.locals[2], body_var);
  EXPECT_EQ(func->data.func.locals[3], nested_var);
  EXPECT_STREQ(func->data.func.locals[3]->name, "nested_var");
}

TEST_F(SymTableTest, LeaveFuncUnwindsNestedScopesAndRestoresGlobalScope) {
  Symbol* func = nullptr;
  ASSERT_EQ(symtable_insert_func(table, "deep_func", TYPE_UNIT, false, &func), ERR_OK);
  ASSERT_EQ(symtable_func_add_param_list(func), ERR_OK);
  ASSERT_EQ(symtable_func_add_param(func, "arg", TYPE_INT), ERR_OK);

  ASSERT_EQ(symtable_enter_func(table, func), ERR_OK);
  ASSERT_EQ(symtable_insert_var(table, "outer_local", TYPE_INT, false, nullptr), ERR_OK);

  // Push two nested block scopes and leave the function directly without manual pops
  ASSERT_EQ(symtable_scope_push(table), ERR_OK);
  ASSERT_EQ(symtable_insert_var(table, "mid_local", TYPE_INT, false, nullptr), ERR_OK);
  ASSERT_EQ(symtable_scope_push(table), ERR_OK);
  ASSERT_EQ(symtable_insert_var(table, "inner_local", TYPE_INT, false, nullptr), ERR_OK);

  symtable_leave_func(table);

  // Back in global scope: current_func is NULL, no locals are visible, and new functions can be added
  EXPECT_EQ(symtable_current_func(table), nullptr);
  Symbol* found = nullptr;
  EXPECT_EQ(symtable_lookup_var(table, "arg", &found), ERR_UNDEF);
  EXPECT_EQ(symtable_lookup_var(table, "outer_local", &found), ERR_UNDEF);
  EXPECT_EQ(symtable_lookup_var(table, "mid_local", &found), ERR_UNDEF);
  EXPECT_EQ(symtable_lookup_var(table, "inner_local", &found), ERR_UNDEF);
  EXPECT_EQ(symtable_scope_pop(table), ERR_INTERNAL);

  Symbol* another_func = nullptr;
  EXPECT_EQ(symtable_insert_func(table, "another_func", TYPE_UNIT, false, &another_func), ERR_OK);
}

TEST_F(SymTableTest, SequentialFunctionEntriesIsolateFunctionScopes) {
  Symbol* func_one = nullptr;
  Symbol* func_two = nullptr;
  ASSERT_EQ(symtable_insert_func(table, "func_one", TYPE_INT, false, &func_one), ERR_OK);
  ASSERT_EQ(symtable_func_add_param_list(func_one), ERR_OK);
  ASSERT_EQ(symtable_func_add_param(func_one, "shared_name", TYPE_INT), ERR_OK);

  ASSERT_EQ(symtable_insert_func(table, "func_two", TYPE_STRING, false, &func_two), ERR_OK);
  ASSERT_EQ(symtable_func_add_param_list(func_two), ERR_OK);
  ASSERT_EQ(symtable_func_add_param(func_two, "other_param", TYPE_STRING), ERR_OK);

  // Enter and leave func_one
  ASSERT_EQ(symtable_enter_func(table, func_one), ERR_OK);
  ASSERT_EQ(symtable_insert_var(table, "only_in_one", TYPE_DOUBLE, true, nullptr), ERR_OK);
  symtable_leave_func(table);

  // Enter func_two: func_one's symbols must not leak into func_two
  ASSERT_EQ(symtable_enter_func(table, func_two), ERR_OK);
  EXPECT_EQ(symtable_current_func(table), func_two);

  Symbol* found = nullptr;
  EXPECT_EQ(symtable_lookup_var(table, "only_in_one", &found), ERR_UNDEF);
  EXPECT_EQ(symtable_lookup_var(table, "shared_name", &found), ERR_UNDEF);
  ASSERT_EQ(symtable_lookup_var(table, "other_param", &found), ERR_OK);
  EXPECT_EQ(found->data.var.type, TYPE_STRING);

  // Can declare shared_name as a local variable in func_two
  Symbol* local_shared = nullptr;
  ASSERT_EQ(symtable_insert_var(table, "shared_name", TYPE_BOOLEAN, false, &local_shared), ERR_OK);
  EXPECT_FALSE(local_shared->data.var.is_param);

  symtable_leave_func(table);
}

TEST_F(SymTableTest, NestedEnterFuncUsesGlobalParentAndRestoresCallerStateOnLeave) {
  Symbol* caller = nullptr;
  Symbol* callee = nullptr;

  ASSERT_EQ(symtable_insert_func(table, "caller", TYPE_INT, false, &caller), ERR_OK);
  ASSERT_EQ(symtable_func_add_param_list(caller), ERR_OK);
  ASSERT_EQ(symtable_func_add_param(caller, "caller_param", TYPE_INT), ERR_OK);

  ASSERT_EQ(symtable_insert_func(table, "callee", TYPE_DOUBLE, false, &callee), ERR_OK);
  ASSERT_EQ(symtable_func_add_param_list(callee), ERR_OK);
  ASSERT_EQ(symtable_func_add_param(callee, "callee_param", TYPE_DOUBLE), ERR_OK);

  // Start analyzing caller and enter a nested block scope inside caller
  ASSERT_EQ(symtable_enter_func(table, caller), ERR_OK);
  Symbol* caller_local = nullptr;
  ASSERT_EQ(symtable_insert_var(table, "caller_local", TYPE_INT, false, &caller_local), ERR_OK);
  ASSERT_EQ(symtable_scope_push(table), ERR_OK);
  Symbol* caller_block_var = nullptr;
  ASSERT_EQ(symtable_insert_var(table, "caller_block_var", TYPE_STRING, true, &caller_block_var),
            ERR_OK);

  // Step into callee while paused inside caller's nested block scope
  ASSERT_EQ(symtable_enter_func(table, callee), ERR_OK);
  EXPECT_EQ(symtable_current_func(table), callee);

  // Callee's body scope has global scope as parent: caller's variables/params must not be visible
  Symbol* found = nullptr;
  EXPECT_EQ(symtable_lookup_var(table, "caller_param", &found), ERR_UNDEF);
  EXPECT_EQ(symtable_lookup_var(table, "caller_local", &found), ERR_UNDEF);
  EXPECT_EQ(symtable_lookup_var(table, "caller_block_var", &found), ERR_UNDEF);

  ASSERT_EQ(symtable_lookup_var(table, "callee_param", &found), ERR_OK);
  EXPECT_EQ(found->data.var.type, TYPE_DOUBLE);

  Symbol* callee_local = nullptr;
  ASSERT_EQ(symtable_insert_var(table, "callee_local", TYPE_BOOLEAN, false, &callee_local), ERR_OK);

  // Leave callee: must restore caller's nested block scope and current_func
  symtable_leave_func(table);
  EXPECT_EQ(symtable_current_func(table), caller);

  EXPECT_EQ(symtable_lookup_var(table, "callee_param", &found), ERR_UNDEF);
  EXPECT_EQ(symtable_lookup_var(table, "callee_local", &found), ERR_UNDEF);

  ASSERT_EQ(symtable_lookup_var(table, "caller_block_var", &found), ERR_OK);
  EXPECT_EQ(found, caller_block_var);
  ASSERT_EQ(symtable_lookup_var(table, "caller_local", &found), ERR_OK);
  EXPECT_EQ(found, caller_local);
  ASSERT_EQ(symtable_lookup_var(table, "caller_param", &found), ERR_OK);

  // Pop caller's nested block scope and verify caller_block_var goes out of scope as expected
  ASSERT_EQ(symtable_scope_pop(table), ERR_OK);
  EXPECT_EQ(symtable_lookup_var(table, "caller_block_var", &found), ERR_UNDEF);
  ASSERT_EQ(symtable_lookup_var(table, "caller_local", &found), ERR_OK);

  symtable_leave_func(table);
  EXPECT_EQ(symtable_current_func(table), nullptr);
}

/* ======== simulated usage+dump ======== */
TEST_F(SymTableTest, SymtableDump) {
  /*
 * import ifj26.*
 *
 * def reverse(text: String): String =
 *   // <--- Scope [1] snapshot
 *   val length = strLength(text)
 *   var index = length - 1
 *   var result = ""
 *   while index >= 0 do
 *     val code = ord(text, index)
 *     val character = chr(code)
 *     // <--- Scope [2] snapshot
 *     result = result + character
 *     index = index - 1
 *   result
 *
 * def halfLength(length: Int): Double = length / 2.0
 *
 * def factorialIterative(n: Int): Int =
 *   var result = 1
 *   var i: Int = 2
 *   while i <= n do
 *     result = result * i
 *     i = i + 1
 *   result
 *
 * def answer: Int =
 *   print("answer\n")
 *   40
 *
 * def add(left: Int)(middle: Int)(right: Int): Int = left + middle + right
 *
 * def offset()(value: Int): Int = value + 1
 *
 * @main def stringsExample(): Unit =
 *   val raw = readLine()
 *   val backwards = reverse(raw)
 *   print(backwards)
 */
  Symbol* ret = nullptr;
  Symbol* reverse_func = nullptr;

  // 1) Global Scope
  // @main def stringsExample(): Unit =
  ASSERT_EQ(symtable_insert_func(table, "stringsExample", TYPE_UNIT, true, &ret), ERR_OK);
  ASSERT_EQ(symtable_func_add_param_list(ret), ERR_OK);

  // def reverse(text: String): String =
  ASSERT_EQ(symtable_insert_func(table, "reverse", TYPE_STRING, false, &reverse_func), ERR_OK);
  ASSERT_EQ(symtable_func_add_param_list(reverse_func), ERR_OK);
  ASSERT_EQ(symtable_func_add_param(reverse_func, "text", TYPE_STRING), ERR_OK);

  // def halfLength(length: Int): Double =
  ASSERT_EQ(symtable_insert_func(table, "halfLength", TYPE_DOUBLE, false, &ret), ERR_OK);
  ASSERT_EQ(symtable_func_add_param_list(ret), ERR_OK);
  ASSERT_EQ(symtable_func_add_param(ret, "length", TYPE_INT), ERR_OK);

  // def factorialIterative(n: Int): Int =
  ASSERT_EQ(symtable_insert_func(table, "factorialIterative", TYPE_INT, false, &ret), ERR_OK);
  ASSERT_EQ(symtable_func_add_param_list(ret), ERR_OK);
  ASSERT_EQ(symtable_func_add_param(ret, "n", TYPE_INT), ERR_OK);

  // def answer: Int =
  ASSERT_EQ(symtable_insert_func(table, "answer", TYPE_INT, false, &ret), ERR_OK);

  // def add(left: Int)(middle: Int)(right: Int): Int =
  ASSERT_EQ(symtable_insert_func(table, "add", TYPE_INT, false, &ret), ERR_OK);
  ASSERT_EQ(symtable_func_add_param_list(ret), ERR_OK);
  ASSERT_EQ(symtable_func_add_param(ret, "left", TYPE_INT), ERR_OK);
  ASSERT_EQ(symtable_func_add_param_list(ret), ERR_OK);
  ASSERT_EQ(symtable_func_add_param(ret, "middle", TYPE_INT), ERR_OK);
  ASSERT_EQ(symtable_func_add_param_list(ret), ERR_OK);
  ASSERT_EQ(symtable_func_add_param(ret, "right", TYPE_INT), ERR_OK);

  // def offset()(value: Int): Int =
  ASSERT_EQ(symtable_insert_func(table, "offset", TYPE_INT, false, &ret), ERR_OK);
  ASSERT_EQ(symtable_func_add_param_list(ret), ERR_OK);
  ASSERT_EQ(symtable_func_add_param_list(ret), ERR_OK);
  ASSERT_EQ(symtable_func_add_param(ret, "value", TYPE_INT), ERR_OK);

  // 2) Local Scope [1]: body of def reverse (automatically declares param text: String)
  ASSERT_EQ(symtable_enter_func(table, reverse_func), ERR_OK);
  ASSERT_EQ(symtable_insert_var(table, "length", TYPE_INT, false, &ret), ERR_OK);    // val length
  ASSERT_EQ(symtable_insert_var(table, "index", TYPE_INT, true, &ret), ERR_OK);      // var index
  ASSERT_EQ(symtable_insert_var(table, "result", TYPE_STRING, true, &ret), ERR_OK);  // var result

  // 3) Local Scope [2]: nested while loop in def reverse
  ASSERT_EQ(symtable_scope_push(table), ERR_OK);
  ASSERT_EQ(symtable_insert_var(table, "code", TYPE_INT, false, &ret), ERR_OK);  // val code
  ASSERT_EQ(symtable_insert_var(table, "character", TYPE_STRING, false, &ret),
            ERR_OK);  // val character

  symtable_dump(table);
}