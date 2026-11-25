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
    ASSERT_EQ(fn_sym->data.func.param_lists.list_count, 1u);
    const ParamList& plist = fn_sym->data.func.param_lists.lists[0];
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
  EXPECT_EQ(inserted->data.func.param_lists.lists, nullptr);
  EXPECT_EQ(inserted->data.func.param_lists.list_count, 0u);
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

  ASSERT_EQ(function->data.func.param_lists.list_count, 2u);
  EXPECT_GE(function->data.func.param_lists.list_capacity,
            function->data.func.param_lists.list_count);
  EXPECT_EQ(function->data.func.param_lists.lists[0].param_count, 0u);
  EXPECT_EQ(function->data.func.param_lists.lists[1].param_count, 0u);
  EXPECT_EQ(function->data.func.param_lists.lists[0].params, nullptr);
  EXPECT_EQ(function->data.func.param_lists.lists[1].params, nullptr);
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

  ASSERT_EQ(function->data.func.param_lists.lists[0].param_count, 2u);
  ASSERT_EQ(function->data.func.param_lists.lists[1].param_count, 1u);
  EXPECT_STREQ(function->data.func.param_lists.lists[0].params[0].name, "first");
  EXPECT_EQ(function->data.func.param_lists.lists[0].params[0].type, TYPE_INT);
  EXPECT_STREQ(function->data.func.param_lists.lists[0].params[1].name, "second");
  EXPECT_EQ(function->data.func.param_lists.lists[0].params[1].type, TYPE_STRING);
  EXPECT_STREQ(function->data.func.param_lists.lists[1].params[0].name, "alternative");
  EXPECT_EQ(function->data.func.param_lists.lists[1].params[0].type, TYPE_BOOLEAN);

  EXPECT_EQ(symtable_func_add_param(function, "first", TYPE_DOUBLE), ERR_REDEF);
  EXPECT_EQ(function->data.func.param_lists.lists[0].param_count, 2u);
  EXPECT_EQ(function->data.func.param_lists.lists[1].param_count, 1u);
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
  EXPECT_EQ(func_a->data.func.param_lists.lists[0].param_count, 1u);
  ASSERT_EQ(symtable_func_add_param(func_a, "y", TYPE_DOUBLE), ERR_OK);
  EXPECT_EQ(func_a->data.func.param_lists.lists[0].param_count, 2u);

  // List 1: () - empty parameter list
  ASSERT_EQ(symtable_func_add_param_list(func_a), ERR_OK);

  // List 2: (z: String) - duplicates from List 0 must still be rejected
  ASSERT_EQ(symtable_func_add_param_list(func_a), ERR_OK);
  EXPECT_EQ(symtable_func_add_param(func_a, "x", TYPE_BOOLEAN), ERR_REDEF);
  EXPECT_EQ(symtable_func_add_param(func_a, "y", TYPE_UNIT), ERR_REDEF);
  EXPECT_EQ(func_a->data.func.param_lists.lists[2].param_count, 0u);
  ASSERT_EQ(symtable_func_add_param(func_a, "z", TYPE_STRING), ERR_OK);
  EXPECT_EQ(symtable_func_add_param(func_a, "z", TYPE_INT), ERR_REDEF);
  EXPECT_EQ(func_a->data.func.param_lists.lists[2].param_count, 1u);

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

  ASSERT_EQ(function->data.func.param_lists.list_count, list_total);
  EXPECT_GE(function->data.func.param_lists.list_capacity, list_total);

  for (size_t l = 0; l < list_total; ++l) {
    if (l % 4 == 0) {
      EXPECT_EQ(function->data.func.param_lists.lists[l].param_count, 0u);
      EXPECT_EQ(function->data.func.param_lists.lists[l].params, nullptr);
    } else {
      ASSERT_EQ(function->data.func.param_lists.lists[l].param_count, params_per_list);
      EXPECT_GE(function->data.func.param_lists.lists[l].param_capacity, params_per_list);
      for (size_t p = 0; p < params_per_list; ++p) {
        std::snprintf(param_name, sizeof(param_name), "p_%zu_%zu", l, p);
        EXPECT_STREQ(function->data.func.param_lists.lists[l].params[p].name, param_name);
        EXPECT_EQ(function->data.func.param_lists.lists[l].params[p].type, TYPE_INT);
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

/* ======== extensions methods (EXTKW) ======== */
TEST_F(SymTableTest, AddExtReturnsInitializedExtensionSymbol) {
  Symbol* inserted = nullptr;

  ASSERT_EQ(symtable_add_ext(table, "value", TYPE_INT, "twice", TYPE_INT, &inserted), ERR_OK);
  ASSERT_NE(inserted, nullptr);
  EXPECT_EQ(inserted->kind, SYM_FUNC);
  ASSERT_NE(inserted->name, nullptr);
  EXPECT_STREQ(inserted->name, "__ext$int_twice");

  EXPECT_TRUE(inserted->data.func.is_extension);
  ASSERT_NE(inserted->data.func.receiver.name, nullptr);
  EXPECT_STREQ(inserted->data.func.receiver.name, "value");
  EXPECT_EQ(inserted->data.func.receiver.type, TYPE_INT);

  EXPECT_EQ(inserted->data.func.return_type, TYPE_INT);
  EXPECT_TRUE(inserted->data.func.return_explicit);
  EXPECT_EQ(inserted->data.func.analysis_state, ANALYSIS_NONE);
  EXPECT_FALSE(inserted->data.func.is_main);
  EXPECT_EQ(inserted->data.func.builtin, BI_NONE);
  ASSERT_NE(inserted->data.func.label, nullptr);
  EXPECT_STREQ(inserted->data.func.label, "fn$__ext$int_twice");

  EXPECT_EQ(inserted->data.func.param_lists.lists, nullptr);
  EXPECT_EQ(inserted->data.func.param_lists.list_count, 0u);
  EXPECT_EQ(inserted->data.func.locals, nullptr);
  EXPECT_EQ(inserted->data.func.local_count, 0u);

  Symbol* found = nullptr;
  ASSERT_EQ(symtable_find_ext(table, TYPE_INT, "twice", &found), ERR_OK);
  EXPECT_EQ(found, inserted);

  // Implicit return type (TYPE_UNKNOWN) must set return_explicit to false
  Symbol* inferred = nullptr;
  ASSERT_EQ(symtable_add_ext(table, "text", TYPE_STRING, "inferred", TYPE_UNKNOWN, &inferred),
            ERR_OK);
  ASSERT_NE(inferred, nullptr);
  EXPECT_STREQ(inferred->name, "__ext$string_inferred");
  EXPECT_TRUE(inferred->data.func.is_extension);
  EXPECT_EQ(inferred->data.func.return_type, TYPE_UNKNOWN);
  EXPECT_FALSE(inferred->data.func.return_explicit);
}

TEST_F(SymTableTest, AddExtCopiesReceiverAndMethodNames) {
  char recv_buf[] = "receiver_name";
  char method_buf[] = "method_name";
  Symbol* inserted = nullptr;

  ASSERT_EQ(symtable_add_ext(table, recv_buf, TYPE_DOUBLE, method_buf, TYPE_INT, &inserted),
            ERR_OK);
  recv_buf[0] = 'X';
  method_buf[0] = 'Y';

  ASSERT_NE(inserted, nullptr);
  EXPECT_STREQ(inserted->data.func.receiver.name, "receiver_name");
  EXPECT_STREQ(inserted->name, "__ext$double_method_name");

  Symbol* found = nullptr;
  EXPECT_EQ(symtable_find_ext(table, TYPE_DOUBLE, "method_name", &found), ERR_OK);
  EXPECT_EQ(found, inserted);
}

TEST_F(SymTableTest, AddExtAndFindExtAllowOptionalOutputSymbol) {
  EXPECT_EQ(symtable_add_ext(table, "x", TYPE_DOUBLE, "half", TYPE_DOUBLE, nullptr), ERR_OK);
  EXPECT_EQ(symtable_find_ext(table, TYPE_DOUBLE, "half", nullptr), ERR_OK);
  EXPECT_EQ(symtable_find_ext(table, TYPE_DOUBLE, "missing", nullptr), ERR_UNDEF);

  Symbol* found = nullptr;
  ASSERT_EQ(symtable_find_ext(table, TYPE_DOUBLE, "half", &found), ERR_OK);
  ASSERT_NE(found, nullptr);
  EXPECT_TRUE(found->data.func.is_extension);
  EXPECT_STREQ(found->name, "__ext$double_half");
}

TEST_F(SymTableTest, AddExtRejectsDuplicateReceiverTypeAndNamePair) {
  Symbol* first = nullptr;
  Symbol* duplicate = nullptr;

  ASSERT_EQ(symtable_add_ext(table, "a", TYPE_INT, "compute", TYPE_INT, &first), ERR_OK);
  // Same (recv_type, name) mangles to "__ext$int_compute" and must fail with ERR_REDEF
  EXPECT_EQ(symtable_add_ext(table, "b", TYPE_INT, "compute", TYPE_STRING, &duplicate), ERR_REDEF);
  EXPECT_EQ(duplicate, nullptr);

  Symbol* found = nullptr;
  ASSERT_EQ(symtable_find_ext(table, TYPE_INT, "compute", &found), ERR_OK);
  EXPECT_EQ(found, first);
  EXPECT_STREQ(found->data.func.receiver.name, "a");
  EXPECT_EQ(found->data.func.return_type, TYPE_INT);
}

TEST_F(SymTableTest, AddExtAllowsSameMethodNameAcrossAllValidReceiverTypes) {
  Symbol* ext_int = nullptr;
  Symbol* ext_double = nullptr;
  Symbol* ext_string = nullptr;
  Symbol* ext_bool = nullptr;

  ASSERT_EQ(symtable_add_ext(table, "i", TYPE_INT, "describe", TYPE_STRING, &ext_int), ERR_OK);
  ASSERT_EQ(symtable_add_ext(table, "d", TYPE_DOUBLE, "describe", TYPE_STRING, &ext_double),
            ERR_OK);
  ASSERT_EQ(symtable_add_ext(table, "s", TYPE_STRING, "describe", TYPE_STRING, &ext_string),
            ERR_OK);
  ASSERT_EQ(symtable_add_ext(table, "b", TYPE_BOOLEAN, "describe", TYPE_STRING, &ext_bool), ERR_OK);

  Symbol* found = nullptr;
  ASSERT_EQ(symtable_find_ext(table, TYPE_INT, "describe", &found), ERR_OK);
  EXPECT_EQ(found, ext_int);
  EXPECT_STREQ(found->name, "__ext$int_describe");
  EXPECT_STREQ(found->data.func.receiver.name, "i");

  ASSERT_EQ(symtable_find_ext(table, TYPE_DOUBLE, "describe", &found), ERR_OK);
  EXPECT_EQ(found, ext_double);
  EXPECT_STREQ(found->name, "__ext$double_describe");
  EXPECT_STREQ(found->data.func.receiver.name, "d");

  ASSERT_EQ(symtable_find_ext(table, TYPE_STRING, "describe", &found), ERR_OK);
  EXPECT_EQ(found, ext_string);
  EXPECT_STREQ(found->name, "__ext$string_describe");
  EXPECT_STREQ(found->data.func.receiver.name, "s");

  ASSERT_EQ(symtable_find_ext(table, TYPE_BOOLEAN, "describe", &found), ERR_OK);
  EXPECT_EQ(found, ext_bool);
  EXPECT_STREQ(found->name, "__ext$boolean_describe");
  EXPECT_STREQ(found->data.func.receiver.name, "b");

  EXPECT_STRNE(ext_int->data.func.label, ext_double->data.func.label);
  EXPECT_STRNE(ext_int->data.func.label, ext_string->data.func.label);
}

TEST_F(SymTableTest, AddExtAllowsMultipleMethodsOnSameReceiverType) {
  Symbol* twice = nullptr;
  Symbol* label = nullptr;
  Symbol* plus = nullptr;

  ASSERT_EQ(symtable_add_ext(table, "value", TYPE_INT, "twice", TYPE_INT, &twice), ERR_OK);
  ASSERT_EQ(symtable_add_ext(table, "value", TYPE_INT, "label", TYPE_STRING, &label), ERR_OK);
  ASSERT_EQ(symtable_add_ext(table, "other_recv", TYPE_INT, "plus", TYPE_INT, &plus), ERR_OK);

  Symbol* found = nullptr;
  ASSERT_EQ(symtable_find_ext(table, TYPE_INT, "twice", &found), ERR_OK);
  EXPECT_EQ(found, twice);

  ASSERT_EQ(symtable_find_ext(table, TYPE_INT, "label", &found), ERR_OK);
  EXPECT_EQ(found, label);

  ASSERT_EQ(symtable_find_ext(table, TYPE_INT, "plus", &found), ERR_OK);
  EXPECT_EQ(found, plus);
  EXPECT_STREQ(found->data.func.receiver.name, "other_recv");
}

TEST_F(SymTableTest, ExtensionDollarManglingPreventsCollisionsWithUserFunctions) {
  Symbol* regular_fn = nullptr;
  Symbol* underscore_fn = nullptr;
  Symbol* ext_fn = nullptr;
  Symbol* builtin_shadow_ext = nullptr;

  // Regular function "transform" and extension "__ext$int_transform" must coexist
  ASSERT_EQ(symtable_insert_func(table, "transform", TYPE_INT, false, &regular_fn), ERR_OK);
  ASSERT_EQ(symtable_add_ext(table, "x", TYPE_INT, "transform", TYPE_INT, &ext_fn), ERR_OK);

  // User-writable function with underscores cannot collide with '$' mangled extension name
  ASSERT_EQ(symtable_insert_func(table, "__ext_int_transform", TYPE_INT, false, &underscore_fn),
            ERR_OK);

  // Extension method named "toStr" mangles to "__ext$int_toStr" and does not collide with builtin
  ASSERT_EQ(symtable_add_ext(table, "x", TYPE_INT, "toStr", TYPE_STRING, &builtin_shadow_ext),
            ERR_OK);

  Symbol* found_func = nullptr;
  Symbol* found_ext = nullptr;
  Symbol* found_var = nullptr;

  ASSERT_EQ(symtable_lookup_func(table, "transform", &found_func), ERR_OK);
  EXPECT_EQ(found_func, regular_fn);
  EXPECT_FALSE(found_func->data.func.is_extension);

  ASSERT_EQ(symtable_lookup_func(table, "__ext_int_transform", &found_func), ERR_OK);
  EXPECT_EQ(found_func, underscore_fn);
  EXPECT_FALSE(found_func->data.func.is_extension);

  ASSERT_EQ(symtable_find_ext(table, TYPE_INT, "transform", &found_ext), ERR_OK);
  EXPECT_EQ(found_ext, ext_fn);
  EXPECT_TRUE(found_ext->data.func.is_extension);

  ASSERT_EQ(symtable_lookup_func(table, "toStr", &found_func), ERR_OK);
  EXPECT_EQ(found_func->data.func.builtin, BI_TOSTR);
  ASSERT_EQ(symtable_find_ext(table, TYPE_INT, "toStr", &found_ext), ERR_OK);
  EXPECT_EQ(found_ext, builtin_shadow_ext);

  // Unmangled extension name must not match a regular function or variable
  Symbol* ext_only = nullptr;
  ASSERT_EQ(symtable_add_ext(table, "s", TYPE_STRING, "onlyExt", TYPE_INT, &ext_only), ERR_OK);
  EXPECT_EQ(symtable_lookup_func(table, "onlyExt", &found_func), ERR_UNDEF);
  EXPECT_EQ(symtable_lookup_var(table, "onlyExt", &found_var), ERR_UNDEF);

  // Looking up or re-inserting by the exact mangled name accesses the underlying global entry
  ASSERT_EQ(symtable_lookup_func(table, "__ext$string_onlyExt", &found_func), ERR_OK);
  EXPECT_EQ(found_func, ext_only);
  EXPECT_EQ(symtable_insert_func(table, "__ext$string_onlyExt", TYPE_INT, false, nullptr),
            ERR_REDEF);
}

TEST_F(SymTableTest, ExtensionMethodsSupportParameterlessEmptyAndMultipleParamLists) {
  Symbol* parameterless = nullptr;
  Symbol* empty_parens = nullptr;
  Symbol* single_param = nullptr;
  Symbol* multi_list = nullptr;

  // 1) def twice: Int (no parentheses -> 0 param lists)
  ASSERT_EQ(symtable_add_ext(table, "value", TYPE_INT, "twice", TYPE_INT, &parameterless), ERR_OK);
  EXPECT_EQ(parameterless->data.func.param_lists.list_count, 0u);
  EXPECT_EQ(parameterless->data.func.param_lists.lists, nullptr);

  // 2) def label(): String (empty '()' -> 1 empty param list)
  ASSERT_EQ(symtable_add_ext(table, "value", TYPE_INT, "label", TYPE_STRING, &empty_parens),
            ERR_OK);
  ASSERT_EQ(symtable_func_add_param_list(empty_parens), ERR_OK);
  ASSERT_EQ(empty_parens->data.func.param_lists.list_count, 1u);
  EXPECT_EQ(empty_parens->data.func.param_lists.lists[0].param_count, 0u);
  EXPECT_EQ(empty_parens->data.func.param_lists.lists[0].params, nullptr);

  // 3) def plus(other: Int): Int (1 param list with 1 param)
  ASSERT_EQ(symtable_add_ext(table, "value", TYPE_INT, "plus", TYPE_INT, &single_param), ERR_OK);
  ASSERT_EQ(symtable_func_add_param_list(single_param), ERR_OK);
  ASSERT_EQ(symtable_func_add_param(single_param, "other", TYPE_INT), ERR_OK);
  EXPECT_EQ(symtable_func_add_param(single_param, "other", TYPE_DOUBLE), ERR_REDEF);
  ASSERT_EQ(single_param->data.func.param_lists.list_count, 1u);
  ASSERT_EQ(single_param->data.func.param_lists.lists[0].param_count, 1u);
  EXPECT_STREQ(single_param->data.func.param_lists.lists[0].params[0].name, "other");
  EXPECT_EQ(single_param->data.func.param_lists.lists[0].params[0].type, TYPE_INT);

  // 4) EXTKW + PARAMLISTS: def wrap(prefix: String)()(suffix: String, repeat: Int): String
  ASSERT_EQ(symtable_add_ext(table, "base", TYPE_STRING, "wrap", TYPE_STRING, &multi_list), ERR_OK);
  ASSERT_EQ(symtable_func_add_param_list(multi_list), ERR_OK);
  ASSERT_EQ(symtable_func_add_param(multi_list, "prefix", TYPE_STRING), ERR_OK);
  ASSERT_EQ(symtable_func_add_param_list(multi_list), ERR_OK);
  ASSERT_EQ(symtable_func_add_param_list(multi_list), ERR_OK);
  ASSERT_EQ(symtable_func_add_param(multi_list, "suffix", TYPE_STRING), ERR_OK);
  ASSERT_EQ(symtable_func_add_param(multi_list, "repeat", TYPE_INT), ERR_OK);
  EXPECT_EQ(symtable_func_add_param(multi_list, "prefix", TYPE_INT), ERR_REDEF);

  ASSERT_EQ(multi_list->data.func.param_lists.list_count, 3u);
  EXPECT_EQ(multi_list->data.func.param_lists.lists[0].param_count, 1u);
  EXPECT_EQ(multi_list->data.func.param_lists.lists[1].param_count, 0u);
  EXPECT_EQ(multi_list->data.func.param_lists.lists[2].param_count, 2u);
}

TEST_F(SymTableTest, ExtMethodParamRejectsCollisionWithReceiverAcrossAllParamLists) {
  Symbol* ext = nullptr;
  // extension (self: Int) def combine(a: Int)()(b: String, c: Double): Int
  ASSERT_EQ(symtable_add_ext(table, "self", TYPE_INT, "combine", TYPE_INT, &ext), ERR_OK);

  // List 0: parameter named "self" must collide with the extension receiver (ERR_REDEF)
  ASSERT_EQ(symtable_func_add_param_list(ext), ERR_OK);
  EXPECT_EQ(symtable_func_add_param(ext, "self", TYPE_INT), ERR_REDEF);
  EXPECT_EQ(symtable_func_add_param(ext, "self", TYPE_STRING), ERR_REDEF);
  EXPECT_EQ(ext->data.func.param_lists.lists[0].param_count, 0u);

  ASSERT_EQ(symtable_func_add_param(ext, "a", TYPE_INT), ERR_OK);
  EXPECT_EQ(ext->data.func.param_lists.lists[0].param_count, 1u);

  // List 1 (empty) and List 2: receiver name must still be rejected in later parameter lists
  ASSERT_EQ(symtable_func_add_param_list(ext), ERR_OK);
  ASSERT_EQ(symtable_func_add_param_list(ext), ERR_OK);
  EXPECT_EQ(symtable_func_add_param(ext, "self", TYPE_DOUBLE), ERR_REDEF);
  EXPECT_EQ(symtable_func_add_param(ext, "a", TYPE_DOUBLE), ERR_REDEF);
  EXPECT_EQ(ext->data.func.param_lists.lists[2].param_count, 0u);

  ASSERT_EQ(symtable_func_add_param(ext, "b", TYPE_STRING), ERR_OK);
  ASSERT_EQ(symtable_func_add_param(ext, "c", TYPE_DOUBLE), ERR_OK);
  EXPECT_EQ(ext->data.func.param_lists.lists[2].param_count, 2u);
}

TEST_F(SymTableTest, ExtensionMethodsAreVisibleAcrossAllScopesAndRejectedOutsideGlobalScope) {
  Symbol* ext = nullptr;
  Symbol* host_fn = nullptr;

  ASSERT_EQ(symtable_add_ext(table, "s", TYPE_STRING, "shout", TYPE_STRING, &ext), ERR_OK);
  ASSERT_EQ(symtable_insert_func(table, "host", TYPE_UNIT, false, &host_fn), ERR_OK);

  // Visible in global scope
  Symbol* found = nullptr;
  ASSERT_EQ(symtable_find_ext(table, TYPE_STRING, "shout", &found), ERR_OK);
  EXPECT_EQ(found, ext);

  // Visible inside a regular function body; adding new extension methods here must fail
  ASSERT_EQ(symtable_enter_func(table, host_fn), ERR_OK);
  ASSERT_EQ(symtable_find_ext(table, TYPE_STRING, "shout", &found), ERR_OK);
  EXPECT_EQ(found, ext);

  Symbol* nested_ext = nullptr;
  EXPECT_EQ(symtable_add_ext(table, "s", TYPE_STRING, "nested", TYPE_STRING, &nested_ext),
            ERR_INTERNAL);
  EXPECT_EQ(nested_ext, nullptr);

  // Visible inside a deeply nested block scope even if a local variable has the same name
  ASSERT_EQ(symtable_scope_push(table), ERR_OK);
  ASSERT_EQ(symtable_insert_var(table, "shout", TYPE_INT, false, nullptr), ERR_OK);
  ASSERT_EQ(symtable_find_ext(table, TYPE_STRING, "shout", &found), ERR_OK);
  EXPECT_EQ(found, ext);
  ASSERT_EQ(symtable_scope_pop(table), ERR_OK);

  symtable_leave_func(table);
}

TEST_F(SymTableTest, EnterAndLeaveExtMethodDeclaresReceiverParametersAndLocals) {
  Symbol* ext_plus = nullptr;
  ASSERT_EQ(symtable_add_ext(table, "value", TYPE_INT, "plus", TYPE_INT, &ext_plus), ERR_OK);
  ASSERT_EQ(symtable_func_add_param_list(ext_plus), ERR_OK);
  ASSERT_EQ(symtable_func_add_param(ext_plus, "other", TYPE_INT), ERR_OK);

  ASSERT_EQ(symtable_enter_func(table, ext_plus), ERR_OK);
  EXPECT_EQ(symtable_current_func(table), ext_plus);

  // Receiver and explicit parameters must both be declared as immutable params in body scope
  Symbol* recv_sym = nullptr;
  Symbol* param_sym = nullptr;
  ASSERT_EQ(symtable_lookup_var(table, "value", &recv_sym), ERR_OK);
  ASSERT_EQ(symtable_lookup_var(table, "other", &param_sym), ERR_OK);
  ASSERT_NE(recv_sym, nullptr);
  ASSERT_NE(param_sym, nullptr);
  EXPECT_EQ(recv_sym->data.var.type, TYPE_INT);
  EXPECT_TRUE(recv_sym->data.var.is_param);
  EXPECT_FALSE(recv_sym->data.var.is_mutable);
  EXPECT_EQ(param_sym->data.var.type, TYPE_INT);
  EXPECT_TRUE(param_sym->data.var.is_param);
  EXPECT_FALSE(param_sym->data.var.is_mutable);
  EXPECT_NE(recv_sym->data.var.unique_id, param_sym->data.var.unique_id);

  // Redeclaring the receiver in the top-level body scope must fail with ERR_REDEF
  Symbol* redef = nullptr;
  EXPECT_EQ(symtable_insert_var(table, "value", TYPE_STRING, false, &redef), ERR_REDEF);
  EXPECT_EQ(redef, nullptr);

  // Shadowing the receiver in a nested block scope is permitted
  ASSERT_EQ(symtable_scope_push(table), ERR_OK);
  Symbol* shadowed = nullptr;
  ASSERT_EQ(symtable_insert_var(table, "value", TYPE_STRING, true, &shadowed), ERR_OK);
  ASSERT_NE(shadowed, nullptr);
  EXPECT_NE(shadowed, recv_sym);
  ASSERT_EQ(symtable_scope_pop(table), ERR_OK);

  Symbol* restored = nullptr;
  ASSERT_EQ(symtable_lookup_var(table, "value", &restored), ERR_OK);
  EXPECT_EQ(restored, recv_sym);

  symtable_leave_func(table);
  EXPECT_EQ(symtable_current_func(table), nullptr);
  EXPECT_EQ(symtable_lookup_var(table, "value", &restored), ERR_UNDEF);
  EXPECT_EQ(symtable_lookup_var(table, "other", &restored), ERR_UNDEF);
}

TEST_F(SymTableTest, ExtMethodLocalsPersistReceiverParamsAndBodyVarsAfterLeave) {
  Symbol* ext = nullptr;
  ASSERT_EQ(symtable_add_ext(table, "recv", TYPE_STRING, "format", TYPE_STRING, &ext), ERR_OK);
  ASSERT_EQ(symtable_func_add_param_list(ext), ERR_OK);
  ASSERT_EQ(symtable_func_add_param(ext, "prefix", TYPE_STRING), ERR_OK);
  ASSERT_EQ(symtable_func_add_param_list(ext), ERR_OK);
  ASSERT_EQ(symtable_func_add_param(ext, "count", TYPE_INT), ERR_OK);

  ASSERT_EQ(symtable_enter_func(table, ext), ERR_OK);

  Symbol* recv_sym = nullptr;
  Symbol* prefix_sym = nullptr;
  Symbol* count_sym = nullptr;
  ASSERT_EQ(symtable_lookup_var(table, "recv", &recv_sym), ERR_OK);
  ASSERT_EQ(symtable_lookup_var(table, "prefix", &prefix_sym), ERR_OK);
  ASSERT_EQ(symtable_lookup_var(table, "count", &count_sym), ERR_OK);

  Symbol* body_var = nullptr;
  ASSERT_EQ(symtable_insert_var(table, "result", TYPE_STRING, true, &body_var), ERR_OK);

  ASSERT_EQ(symtable_scope_push(table), ERR_OK);
  Symbol* shadowed_recv = nullptr;
  ASSERT_EQ(symtable_insert_var(table, "recv", TYPE_INT, false, &shadowed_recv), ERR_OK);
  ASSERT_EQ(symtable_scope_pop(table), ERR_OK);

  symtable_leave_func(table);

  // All 5 variables (receiver, 2 params, body var, shadowed block var) must persist in locals[]
  ASSERT_EQ(ext->data.func.local_count, 5u);
  ASSERT_NE(ext->data.func.locals, nullptr);
  EXPECT_EQ(ext->data.func.locals[0], recv_sym);
  EXPECT_EQ(ext->data.func.locals[1], prefix_sym);
  EXPECT_EQ(ext->data.func.locals[2], count_sym);
  EXPECT_EQ(ext->data.func.locals[3], body_var);
  EXPECT_EQ(ext->data.func.locals[4], shadowed_recv);
}

TEST_F(SymTableTest, NestedEnterFuncBetweenExtensionMethodsIsolatesSameNamedReceivers) {
  Symbol* ext_int = nullptr;
  Symbol* ext_str = nullptr;

  // Both extension methods use the receiver name "value" with different types
  ASSERT_EQ(symtable_add_ext(table, "value", TYPE_INT, "callerExt", TYPE_STRING, &ext_int), ERR_OK);
  ASSERT_EQ(symtable_func_add_param_list(ext_int), ERR_OK);
  ASSERT_EQ(symtable_func_add_param(ext_int, "step", TYPE_INT), ERR_OK);

  ASSERT_EQ(symtable_add_ext(table, "value", TYPE_STRING, "calleeExt", TYPE_UNKNOWN, &ext_str),
            ERR_OK);
  ASSERT_EQ(symtable_func_add_param_list(ext_str), ERR_OK);
  ASSERT_EQ(symtable_func_add_param(ext_str, "flag", TYPE_BOOLEAN), ERR_OK);

  // Enter callerExt and push a nested block scope
  ASSERT_EQ(symtable_enter_func(table, ext_int), ERR_OK);
  ASSERT_EQ(symtable_scope_push(table), ERR_OK);
  Symbol* caller_local = nullptr;
  ASSERT_EQ(symtable_insert_var(table, "tmp", TYPE_INT, false, &caller_local), ERR_OK);

  // Step into calleeExt while paused in callerExt's nested scope
  ASSERT_EQ(symtable_enter_func(table, ext_str), ERR_OK);
  EXPECT_EQ(symtable_current_func(table), ext_str);

  Symbol* found = nullptr;
  ASSERT_EQ(symtable_lookup_var(table, "value", &found), ERR_OK);
  EXPECT_EQ(found->data.var.type, TYPE_STRING);
  ASSERT_EQ(symtable_lookup_var(table, "flag", &found), ERR_OK);
  EXPECT_EQ(symtable_lookup_var(table, "step", &found), ERR_UNDEF);
  EXPECT_EQ(symtable_lookup_var(table, "tmp", &found), ERR_UNDEF);

  // Leave calleeExt: callerExt's receiver ("value" : TYPE_INT) and nested scope must be restored
  symtable_leave_func(table);
  EXPECT_EQ(symtable_current_func(table), ext_int);

  ASSERT_EQ(symtable_lookup_var(table, "value", &found), ERR_OK);
  EXPECT_EQ(found->data.var.type, TYPE_INT);
  ASSERT_EQ(symtable_lookup_var(table, "step", &found), ERR_OK);
  ASSERT_EQ(symtable_lookup_var(table, "tmp", &found), ERR_OK);
  EXPECT_EQ(found, caller_local);
  EXPECT_EQ(symtable_lookup_var(table, "flag", &found), ERR_UNDEF);

  symtable_leave_func(table);
  EXPECT_EQ(symtable_current_func(table), nullptr);
}

TEST_F(SymTableTest, ExtRejectsInvalidArgumentsUnsupportedReceiverTypesAndMissingLookups) {
  Symbol* sym = nullptr;

  // Lookup on an empty table returns ERR_UNDEF
  EXPECT_EQ(symtable_find_ext(table, TYPE_INT, "nonexistent", &sym), ERR_UNDEF);
  EXPECT_EQ(sym, nullptr);

  // Invalid NULL pointers return ERR_INTERNAL
  EXPECT_EQ(symtable_add_ext(nullptr, "v", TYPE_INT, "m", TYPE_INT, &sym), ERR_INTERNAL);
  EXPECT_EQ(symtable_add_ext(table, nullptr, TYPE_INT, "m", TYPE_INT, &sym), ERR_INTERNAL);
  EXPECT_EQ(symtable_add_ext(table, "v", TYPE_INT, nullptr, TYPE_INT, &sym), ERR_INTERNAL);

  EXPECT_EQ(symtable_find_ext(nullptr, TYPE_INT, "m", &sym), ERR_INTERNAL);
  EXPECT_EQ(symtable_find_ext(table, TYPE_INT, nullptr, &sym), ERR_INTERNAL);

  // Receiver types where ext_receiver_type_str() returns NULL must fail with ERR_TYPE
  EXPECT_EQ(symtable_add_ext(table, "v", TYPE_UNKNOWN, "m", TYPE_INT, &sym), ERR_TYPE);
  EXPECT_EQ(symtable_add_ext(table, "v", TYPE_ANY, "m", TYPE_INT, &sym), ERR_TYPE);

  EXPECT_EQ(symtable_find_ext(table, TYPE_UNKNOWN, "m", &sym), ERR_UNDEF);
  EXPECT_EQ(symtable_find_ext(table, TYPE_ANY, "m", &sym), ERR_TYPE);

  // Existing method on TYPE_INT must not match TYPE_STRING
  ASSERT_EQ(symtable_add_ext(table, "v", TYPE_INT, "onlyOnInt", TYPE_INT, nullptr), ERR_OK);
  EXPECT_EQ(symtable_find_ext(table, TYPE_STRING, "onlyOnInt", &sym), ERR_UNDEF);
  EXPECT_EQ(sym, nullptr);
}

TEST_F(SymTableTest, ExtErrorPathsClearNonNullOutputSymbolAndRejectOutOfRangeTypes) {
  Symbol* valid = nullptr;
  ASSERT_EQ(symtable_add_ext(table, "v", TYPE_INT, "ok", TYPE_INT, &valid), ERR_OK);
  ASSERT_NE(valid, nullptr);

  // Reused non-null output pointer must be cleared to nullptr on ERR_TYPE and ERR_INTERNAL
  Symbol* dirty_out = valid;
  EXPECT_EQ(symtable_add_ext(table, "v", TYPE_UNKNOWN, "m", TYPE_INT, &dirty_out), ERR_TYPE);
  EXPECT_EQ(dirty_out, nullptr);

  dirty_out = valid;
  EXPECT_EQ(symtable_find_ext(table, TYPE_ANY, "ok", &dirty_out), ERR_TYPE);
  EXPECT_EQ(dirty_out, nullptr);

  dirty_out = valid;
  EXPECT_EQ(symtable_add_ext(table, nullptr, TYPE_INT, "m", TYPE_INT, &dirty_out), ERR_INTERNAL);
  EXPECT_EQ(dirty_out, nullptr);

  dirty_out = valid;
  EXPECT_EQ(symtable_find_ext(table, TYPE_INT, nullptr, &dirty_out), ERR_INTERNAL);
  EXPECT_EQ(dirty_out, nullptr);

  // Out-of-range DataType values must be rejected with ERR_INTERNAL
  const DataType invalid_type = static_cast<DataType>(999);
  dirty_out = valid;
  EXPECT_EQ(symtable_add_ext(table, "v", invalid_type, "m", TYPE_INT, &dirty_out), ERR_INTERNAL);
  EXPECT_EQ(dirty_out, nullptr);

  dirty_out = valid;
  EXPECT_EQ(symtable_find_ext(table, invalid_type, "ok", &dirty_out), ERR_INTERNAL);
  EXPECT_EQ(dirty_out, nullptr);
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

  //symtable_dump(table);
}