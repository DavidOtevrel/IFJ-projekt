#include <gtest/gtest.h>

#include <cstdio>
#include <utility>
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

  // Builds a ParamLists from C++ initializer lists and transfers it to func.
  // Cleans up the temporary ParamLists automatically if transfer fails.
  static ErrorCode AttachParamLists(
      Symbol* func, const std::vector<std::vector<std::pair<const char*, DataType>>>& spec) {
    ParamLists pls{};
    for (const auto& list_spec : spec) {
      ParamList* pl = nullptr;
      ErrorCode err = paramlists_add_empty(&pls, &pl);
      if (err != ERR_OK) {
        paramlists_destroy(&pls);
        return err;
      }
      for (const auto& param : list_spec) {
        err = paramlist_add_param(pl, param.first, param.second);
        if (err != ERR_OK) {
          paramlists_destroy(&pls);
          return err;
        }
      }
    }

    ErrorCode err = symtable_func_take_params(func, &pls);
    if (err != ERR_OK) {
      paramlists_destroy(&pls);
    }
    return err;
  }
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

TEST(SymTableLifeCycleTest, CreateInsertsAllValmemExtensionsIntoGlobalScope) {
  struct ExpectedValmem {
    DataType recv_type;
    const char* name;
    const char* mangled_name;
    BuiltinId id;
    DataType return_type;
  };

  SymTable* table = nullptr;
  ASSERT_EQ(symtable_create(&table), ERR_OK);
  ASSERT_NE(table, nullptr);
  EXPECT_EQ(symtable_current_func(table), nullptr);

  const std::vector<ExpectedValmem> expected_valmem = {
      {TYPE_INT, "toString", "__ext$int_toString", BI_TOSTR, TYPE_STRING},
      {TYPE_DOUBLE, "toString", "__ext$double_toString", BI_TOSTR, TYPE_STRING},
      {TYPE_STRING, "toString", "__ext$string_toString", BI_TOSTR, TYPE_STRING},
      {TYPE_BOOLEAN, "toString", "__ext$boolean_toString", BI_TOSTR, TYPE_STRING},
      {TYPE_UNIT, "toString", "__ext$unit_toString", BI_TOSTR, TYPE_STRING},
      {TYPE_DOUBLE, "toInt", "__ext$double_toInt", BI_TOINT, TYPE_INT},
      {TYPE_DOUBLE, "floor", "__ext$double_floor", BI_FLOOR, TYPE_DOUBLE},
      {TYPE_STRING, "length", "__ext$string_length", BI_STRLENGTH, TYPE_INT},
  };

  for (const auto& expected : expected_valmem) {
    SCOPED_TRACE(expected.mangled_name);

    // 1. Must be found via extension lookup, NOT in the variable namespace
    Symbol* ext_sym = nullptr;
    ASSERT_EQ(symtable_find_ext(table, expected.recv_type, expected.name, &ext_sym), ERR_OK);
    ASSERT_NE(ext_sym, nullptr);

    Symbol* var_sym = nullptr;
    EXPECT_EQ(symtable_lookup_var(table, expected.name, &var_sym), ERR_UNDEF);
    EXPECT_EQ(var_sym, nullptr);

    // 2. Verify basic Symbol & FuncData metadata
    EXPECT_EQ(ext_sym->kind, SYM_FUNC);
    ASSERT_NE(ext_sym->name, nullptr);
    EXPECT_STREQ(ext_sym->name, expected.mangled_name);
    EXPECT_EQ(ext_sym->data.func.builtin, expected.id);
    EXPECT_EQ(ext_sym->data.func.return_type, expected.return_type);
    EXPECT_TRUE(ext_sym->data.func.return_explicit);
    EXPECT_FALSE(ext_sym->data.func.is_main);
    EXPECT_TRUE(ext_sym->data.func.is_extension);
    EXPECT_EQ(ext_sym->data.func.analysis_state, ANALYSIS_DONE);

    // 3. Verify extension receiver metadata
    EXPECT_EQ(ext_sym->data.func.receiver.type, expected.recv_type);
    EXPECT_NE(ext_sym->data.func.receiver.name, nullptr);

    // 4. VALMEM members are parameterless (called without parentheses -> 0 param lists)
    EXPECT_EQ(ext_sym->data.func.param_lists.list_count, 0u);
    EXPECT_EQ(ext_sym->data.func.param_lists.lists, nullptr);

    // 5. Attempting to redefine a built-in VALMEM member must fail with ERR_REDEF
    Symbol* redef_sym = nullptr;
    EXPECT_EQ(symtable_add_ext(table, "v", expected.recv_type, expected.name, expected.return_type,
                               &redef_sym),
              ERR_REDEF);
    EXPECT_EQ(redef_sym, nullptr);
  }

  // VALMEM members must not be exposed as standalone global functions (except regular builtin toInt)
  Symbol* fn_sym = nullptr;
  EXPECT_EQ(symtable_lookup_func(table, "toString", &fn_sym), ERR_UNDEF);
  EXPECT_EQ(fn_sym, nullptr);
  EXPECT_EQ(symtable_lookup_func(table, "floor", &fn_sym), ERR_UNDEF);
  EXPECT_EQ(fn_sym, nullptr);
  EXPECT_EQ(symtable_lookup_func(table, "length", &fn_sym), ERR_UNDEF);
  EXPECT_EQ(fn_sym, nullptr);

  Symbol* builtin_to_int = nullptr;
  Symbol* ext_to_int = nullptr;
  ASSERT_EQ(symtable_lookup_func(table, "toInt", &builtin_to_int), ERR_OK);
  ASSERT_EQ(symtable_find_ext(table, TYPE_DOUBLE, "toInt", &ext_to_int), ERR_OK);
  EXPECT_NE(builtin_to_int, ext_to_int);
  EXPECT_FALSE(builtin_to_int->data.func.is_extension);
  EXPECT_TRUE(ext_to_int->data.func.is_extension);

  // Type-specific VALMEM members must not be registered on other receiver types
  Symbol* missing = nullptr;
  EXPECT_EQ(symtable_find_ext(table, TYPE_INT, "toInt", &missing), ERR_UNDEF);
  EXPECT_EQ(symtable_find_ext(table, TYPE_STRING, "toInt", &missing), ERR_UNDEF);
  EXPECT_EQ(symtable_find_ext(table, TYPE_BOOLEAN, "toInt", &missing), ERR_UNDEF);
  EXPECT_EQ(symtable_find_ext(table, TYPE_UNIT, "toInt", &missing), ERR_UNDEF);

  EXPECT_EQ(symtable_find_ext(table, TYPE_INT, "floor", &missing), ERR_UNDEF);
  EXPECT_EQ(symtable_find_ext(table, TYPE_STRING, "floor", &missing), ERR_UNDEF);
  EXPECT_EQ(symtable_find_ext(table, TYPE_BOOLEAN, "floor", &missing), ERR_UNDEF);
  EXPECT_EQ(symtable_find_ext(table, TYPE_UNIT, "floor", &missing), ERR_UNDEF);

  EXPECT_EQ(symtable_find_ext(table, TYPE_INT, "length", &missing), ERR_UNDEF);
  EXPECT_EQ(symtable_find_ext(table, TYPE_DOUBLE, "length", &missing), ERR_UNDEF);
  EXPECT_EQ(symtable_find_ext(table, TYPE_BOOLEAN, "length", &missing), ERR_UNDEF);
  EXPECT_EQ(symtable_find_ext(table, TYPE_UNIT, "length", &missing), ERR_UNDEF);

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
TEST_F(SymTableTest, FunctionParameterListsStartEmptyAndCanBeTransferred) {
  Symbol* function = nullptr;
  ASSERT_EQ(symtable_insert_func(table, "overloaded", TYPE_UNIT, false, &function), ERR_OK);

  ParamLists pls{};
  ASSERT_EQ(paramlists_add_empty(&pls, nullptr), ERR_OK);
  ASSERT_EQ(paramlists_add_empty(&pls, nullptr), ERR_OK);

  ASSERT_EQ(symtable_func_take_params(function, &pls), ERR_OK);

  // Source ParamLists must be zeroed after ownership transfer
  EXPECT_EQ(pls.lists, nullptr);
  EXPECT_EQ(pls.list_count, 0u);
  EXPECT_EQ(pls.list_capacity, 0u);

  ASSERT_EQ(function->data.func.param_lists.list_count, 2u);
  EXPECT_GE(function->data.func.param_lists.list_capacity,
            function->data.func.param_lists.list_count);
  EXPECT_EQ(function->data.func.param_lists.lists[0].param_count, 0u);
  EXPECT_EQ(function->data.func.param_lists.lists[1].param_count, 0u);
  EXPECT_EQ(function->data.func.param_lists.lists[0].params, nullptr);
  EXPECT_EQ(function->data.func.param_lists.lists[1].params, nullptr);
}

TEST_F(SymTableTest, FunctionParametersAreBuiltCopiedAndTransferred) {
  Symbol* function = nullptr;
  ASSERT_EQ(symtable_insert_func(table, "overloaded", TYPE_UNIT, false, &function), ERR_OK);

  ParamLists pls{};
  ParamList* list0 = nullptr;
  ASSERT_EQ(paramlists_add_empty(&pls, &list0), ERR_OK);
  ASSERT_NE(list0, nullptr);

  char first_name[] = "first";
  ASSERT_EQ(paramlist_add_param(list0, first_name, TYPE_INT), ERR_OK);
  ASSERT_EQ(paramlist_add_param(list0, "second", TYPE_STRING), ERR_OK);
  first_name[0] = 'X';

  ParamList list1{};
  ASSERT_EQ(paramlist_add_param(&list1, "alternative", TYPE_BOOLEAN), ERR_OK);
  ASSERT_EQ(paramlists_add_list(&pls, list1), ERR_OK);

  ASSERT_EQ(symtable_func_take_params(function, &pls), ERR_OK);
  EXPECT_EQ(pls.lists, nullptr);
  EXPECT_EQ(pls.list_count, 0u);

  ASSERT_EQ(function->data.func.param_lists.list_count, 2u);
  ASSERT_EQ(function->data.func.param_lists.lists[0].param_count, 2u);
  ASSERT_EQ(function->data.func.param_lists.lists[1].param_count, 1u);
  EXPECT_STREQ(function->data.func.param_lists.lists[0].params[0].name, "first");
  EXPECT_EQ(function->data.func.param_lists.lists[0].params[0].type, TYPE_INT);
  EXPECT_STREQ(function->data.func.param_lists.lists[0].params[1].name, "second");
  EXPECT_EQ(function->data.func.param_lists.lists[0].params[1].type, TYPE_STRING);
  EXPECT_STREQ(function->data.func.param_lists.lists[1].params[0].name, "alternative");
  EXPECT_EQ(function->data.func.param_lists.lists[1].params[0].type, TYPE_BOOLEAN);
}

TEST_F(SymTableTest, TakeParamsRejectsDuplicatesWithinSameAndAcrossMultipleLists) {
  Symbol* func_a = nullptr;
  Symbol* func_b = nullptr;
  ASSERT_EQ(symtable_insert_func(table, "func_a", TYPE_INT, false, &func_a), ERR_OK);
  ASSERT_EQ(symtable_insert_func(table, "func_b", TYPE_INT, false, &func_b), ERR_OK);

  // 1. Duplicate within the same list: (x: Int, x: String)
  {
    ParamLists dup_same{};
    ParamList* l0 = nullptr;
    ASSERT_EQ(paramlists_add_empty(&dup_same, &l0), ERR_OK);
    ASSERT_EQ(paramlist_add_param(l0, "x", TYPE_INT), ERR_OK);
    ASSERT_EQ(paramlist_add_param(l0, "x", TYPE_STRING), ERR_OK);

    EXPECT_EQ(symtable_func_take_params(func_a, &dup_same), ERR_REDEF);
    // On failure, target must remain empty and source must stay caller-owned
    EXPECT_EQ(func_a->data.func.param_lists.lists, nullptr);
    EXPECT_EQ(func_a->data.func.param_lists.list_count, 0u);
    EXPECT_NE(dup_same.lists, nullptr);
    EXPECT_EQ(dup_same.list_count, 1u);
    paramlists_destroy(&dup_same);
  }

  // 2. Duplicate across lists with an empty list in between: (x: Int, y: Double)()(x: Boolean)
  EXPECT_EQ(
      AttachParamLists(func_a, {{{"x", TYPE_INT}, {"y", TYPE_DOUBLE}}, {}, {{"x", TYPE_BOOLEAN}}}),
      ERR_REDEF);
  EXPECT_EQ(func_a->data.func.param_lists.lists, nullptr);
  EXPECT_EQ(func_a->data.func.param_lists.list_count, 0u);

  // 3. Duplicate matching second param of earlier list: (x: Int, y: Double)()(y: Unit)
  EXPECT_EQ(
      AttachParamLists(func_a, {{{"x", TYPE_INT}, {"y", TYPE_DOUBLE}}, {}, {{"y", TYPE_UNIT}}}),
      ERR_REDEF);
  EXPECT_EQ(func_a->data.func.param_lists.lists, nullptr);

  // 4. Valid multi-list signature: (x: Int, y: Double)()(z: String)
  ASSERT_EQ(
      AttachParamLists(func_a, {{{"x", TYPE_INT}, {"y", TYPE_DOUBLE}}, {}, {{"z", TYPE_STRING}}}),
      ERR_OK);
  ASSERT_EQ(func_a->data.func.param_lists.list_count, 3u);
  EXPECT_EQ(func_a->data.func.param_lists.lists[0].param_count, 2u);
  EXPECT_EQ(func_a->data.func.param_lists.lists[1].param_count, 0u);
  EXPECT_EQ(func_a->data.func.param_lists.lists[2].param_count, 1u);

  // 5. Another function can reuse parameter names freely
  EXPECT_EQ(AttachParamLists(func_b, {{{"x", TYPE_STRING}, {"y", TYPE_INT}, {"z", TYPE_DOUBLE}}}),
            ERR_OK);
}

TEST_F(SymTableTest, FunctionParamListsAndParamsGrowAcrossManyAdditions) {
  Symbol* function = nullptr;
  ASSERT_EQ(symtable_insert_func(table, "many_params", TYPE_UNIT, false, &function), ERR_OK);

  constexpr size_t list_total = 16;
  constexpr size_t params_per_list = 16;
  char param_name[32];

  ParamLists pls{};
  for (size_t l = 0; l < list_total; ++l) {
    ParamList* list = nullptr;
    ASSERT_EQ(paramlists_add_empty(&pls, &list), ERR_OK);
    // Keep odd/non-multiple-of-4 lists populated and every 4th list empty to test mixed layouts
    if (l % 4 == 0) {
      continue;
    }
    for (size_t p = 0; p < params_per_list; ++p) {
      std::snprintf(param_name, sizeof(param_name), "p_%zu_%zu", l, p);
      ASSERT_EQ(paramlist_add_param(list, param_name, TYPE_INT), ERR_OK);
    }
  }

  ASSERT_EQ(symtable_func_take_params(function, &pls), ERR_OK);
  EXPECT_EQ(pls.lists, nullptr);
  EXPECT_EQ(pls.list_count, 0u);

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

  // types.h helper invalid arguments & NULL-safe destroys
  ParamList pl{};
  EXPECT_EQ(paramlist_add_param(nullptr, "param", TYPE_INT), ERR_INTERNAL);
  EXPECT_EQ(paramlist_add_param(&pl, nullptr, TYPE_INT), ERR_INTERNAL);
  EXPECT_EQ(paramlists_add_empty(nullptr, nullptr), ERR_INTERNAL);
  EXPECT_EQ(paramlists_add_list(nullptr, pl), ERR_INTERNAL);
  paramlist_destroy(nullptr);
  paramlists_destroy(nullptr);

  // Null pointers to symtable_func_take_params must fail
  ParamLists empty_pls{};
  EXPECT_EQ(symtable_func_take_params(nullptr, &empty_pls), ERR_INTERNAL);
  EXPECT_EQ(symtable_func_take_params(func, nullptr), ERR_INTERNAL);

  // Passing a variable symbol instead of a function symbol must fail
  ASSERT_EQ(symtable_enter_func(table, func), ERR_OK);
  ASSERT_EQ(symtable_insert_var(table, "local_var", TYPE_INT, false, &var), ERR_OK);
  ASSERT_NE(var, nullptr);
  EXPECT_EQ(symtable_func_take_params(var, &empty_pls), ERR_INTERNAL);
  symtable_leave_func(table);

  // Parameter with NULL name must be rejected without taking ownership
  {
    ParamLists bad_name_pls{};
    ParamList* list = nullptr;
    ASSERT_EQ(paramlists_add_empty(&bad_name_pls, &list), ERR_OK);
    ASSERT_EQ(paramlist_add_param(list, "temp", TYPE_INT), ERR_OK);
    free(list->params[0].name);
    list->params[0].name = nullptr;

    EXPECT_EQ(symtable_func_take_params(func, &bad_name_pls), ERR_INTERNAL);
    EXPECT_EQ(func->data.func.param_lists.lists, nullptr);
    EXPECT_NE(bad_name_pls.lists, nullptr);
    paramlists_destroy(&bad_name_pls);
  }

  // Calling symtable_func_take_params on an already-populated function must fail
  ASSERT_EQ(AttachParamLists(func, {{{"a", TYPE_INT}}}), ERR_OK);
  ParamLists second_pls{};
  ParamList* list = nullptr;
  ASSERT_EQ(paramlists_add_empty(&second_pls, &list), ERR_OK);
  ASSERT_EQ(paramlist_add_param(list, "b", TYPE_DOUBLE), ERR_OK);
  EXPECT_EQ(symtable_func_take_params(func, &second_pls), ERR_INTERNAL);
  EXPECT_NE(second_pls.lists, nullptr);
  EXPECT_EQ(func->data.func.param_lists.list_count, 1u);
  EXPECT_STREQ(func->data.func.param_lists.lists[0].params[0].name, "a");
  paramlists_destroy(&second_pls);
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
  EXPECT_EQ(symtable_scope_pop(table), ERR_INTERNAL);

  // def noop()(): Unit = () (two empty parameter lists)
  ASSERT_EQ(symtable_insert_func(table, "noop", TYPE_UNIT, false, &empty_lists), ERR_OK);
  ASSERT_EQ(AttachParamLists(empty_lists, {{}, {}}), ERR_OK);

  ASSERT_EQ(symtable_enter_func(table, empty_lists), ERR_OK);
  EXPECT_EQ(symtable_current_func(table), empty_lists);
  EXPECT_EQ(empty_lists->data.func.local_count, 0u);
  symtable_leave_func(table);
  EXPECT_EQ(symtable_scope_pop(table), ERR_INTERNAL);
}

TEST_F(SymTableTest, EnterFuncDeclaresAllParametersFromMultipleParamLists) {
  Symbol* func = nullptr;
  ASSERT_EQ(symtable_insert_func(table, "combine", TYPE_STRING, false, &func), ERR_OK);

  // def combine(a: Int, b: Double)()(c: String): String
  ASSERT_EQ(
      AttachParamLists(func, {{{"a", TYPE_INT}, {"b", TYPE_DOUBLE}}, {}, {{"c", TYPE_STRING}}}),
      ERR_OK);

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
  Symbol* found = nullptr;
  EXPECT_EQ(symtable_lookup_var(table, "a", &found), ERR_UNDEF);
  EXPECT_EQ(symtable_lookup_var(table, "b", &found), ERR_UNDEF);
  EXPECT_EQ(symtable_lookup_var(table, "c", &found), ERR_UNDEF);
  EXPECT_EQ(symtable_scope_pop(table), ERR_INTERNAL);
}

TEST_F(SymTableTest, ParametersCannotBeShadowedInBodyButCanInNestedScopes) {
  Symbol* func = nullptr;
  ASSERT_EQ(symtable_insert_func(table, "shadow_test", TYPE_INT, false, &func), ERR_OK);
  // def shadow_test(a: Int)(b: Double): Int
  ASSERT_EQ(AttachParamLists(func, {{{"a", TYPE_INT}}, {{"b", TYPE_DOUBLE}}}), ERR_OK);

  ASSERT_EQ(symtable_enter_func(table, func), ERR_OK);

  Symbol* orig_a = nullptr;
  Symbol* orig_b = nullptr;
  ASSERT_EQ(symtable_lookup_var(table, "a", &orig_a), ERR_OK);
  ASSERT_EQ(symtable_lookup_var(table, "b", &orig_b), ERR_OK);
  ASSERT_NE(orig_a, nullptr);
  ASSERT_NE(orig_b, nullptr);
  EXPECT_TRUE(orig_a->data.var.is_param);
  EXPECT_TRUE(orig_b->data.var.is_param);

  // Parameters live in the function's body scope, so shadowing them directly in the body fails
  Symbol* body_a = nullptr;
  Symbol* body_b = nullptr;
  EXPECT_EQ(symtable_insert_var(table, "a", TYPE_STRING, true, &body_a), ERR_REDEF);
  EXPECT_EQ(body_a, nullptr);
  EXPECT_EQ(symtable_insert_var(table, "b", TYPE_BOOLEAN, false, &body_b), ERR_REDEF);
  EXPECT_EQ(body_b, nullptr);

  Symbol* found = nullptr;
  ASSERT_EQ(symtable_lookup_var(table, "a", &found), ERR_OK);
  EXPECT_EQ(found, orig_a);
  ASSERT_EQ(symtable_lookup_var(table, "b", &found), ERR_OK);
  EXPECT_EQ(found, orig_b);

  // Nested block scope can shadow parameters
  ASSERT_EQ(symtable_scope_push(table), ERR_OK);
  Symbol* nested_a = nullptr;
  Symbol* nested_b = nullptr;
  ASSERT_EQ(symtable_insert_var(table, "a", TYPE_BOOLEAN, false, &nested_a), ERR_OK);
  ASSERT_EQ(symtable_insert_var(table, "b", TYPE_STRING, true, &nested_b), ERR_OK);
  ASSERT_NE(nested_a, nullptr);
  ASSERT_NE(nested_b, nullptr);
  EXPECT_NE(nested_a, orig_a);
  EXPECT_NE(nested_b, orig_b);
  EXPECT_FALSE(nested_a->data.var.is_param);
  EXPECT_FALSE(nested_b->data.var.is_param);
  EXPECT_TRUE(nested_b->data.var.is_mutable);
  EXPECT_EQ(nested_b->data.var.type, TYPE_STRING);
  EXPECT_GT(nested_a->data.var.unique_id, orig_a->data.var.unique_id);

  // Redeclaring inside the same nested scope must fail with ERR_REDEF
  Symbol* redef = nullptr;
  EXPECT_EQ(symtable_insert_var(table, "b", TYPE_INT, false, &redef), ERR_REDEF);
  EXPECT_EQ(redef, nullptr);

  ASSERT_EQ(symtable_lookup_var(table, "a", &found), ERR_OK);
  EXPECT_EQ(found, nested_a);
  ASSERT_EQ(symtable_lookup_var(table, "b", &found), ERR_OK);
  EXPECT_EQ(found, nested_b);

  // Popping nested scope restores the original parameters
  ASSERT_EQ(symtable_scope_pop(table), ERR_OK);
  ASSERT_EQ(symtable_lookup_var(table, "a", &found), ERR_OK);
  EXPECT_EQ(found, orig_a);
  ASSERT_EQ(symtable_lookup_var(table, "b", &found), ERR_OK);
  EXPECT_EQ(found, orig_b);

  // Leaving function unwinds the body scope
  symtable_leave_func(table);
  EXPECT_EQ(symtable_lookup_var(table, "a", &found), ERR_UNDEF);
  EXPECT_EQ(symtable_lookup_var(table, "b", &found), ERR_UNDEF);
  EXPECT_EQ(symtable_scope_pop(table), ERR_INTERNAL);

  // Original parameters and nested shadowing variables persist in func->data.func.locals
  ASSERT_EQ(func->data.func.local_count, 4u);
  ASSERT_NE(func->data.func.locals, nullptr);
  EXPECT_EQ(func->data.func.locals[0], orig_a);
  EXPECT_EQ(func->data.func.locals[1], orig_b);
  EXPECT_EQ(func->data.func.locals[2], nested_a);
  EXPECT_EQ(func->data.func.locals[3], nested_b);
}

TEST_F(SymTableTest, FunctionLocalsPersistAfterScopePopAndLeaveFunc) {
  Symbol* func = nullptr;
  ASSERT_EQ(symtable_insert_func(table, "track_locals", TYPE_UNIT, false, &func), ERR_OK);
  ASSERT_EQ(AttachParamLists(func, {{{"p1", TYPE_INT}, {"p2", TYPE_DOUBLE}}}), ERR_OK);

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
  ASSERT_EQ(AttachParamLists(func, {{{"arg", TYPE_INT}}}), ERR_OK);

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
  ASSERT_EQ(AttachParamLists(func_one, {{{"shared_name", TYPE_INT}}}), ERR_OK);

  ASSERT_EQ(symtable_insert_func(table, "func_two", TYPE_STRING, false, &func_two), ERR_OK);
  ASSERT_EQ(AttachParamLists(func_two, {{{"other_param", TYPE_STRING}}}), ERR_OK);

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
  ASSERT_EQ(AttachParamLists(caller, {{{"caller_param", TYPE_INT}}}), ERR_OK);

  ASSERT_EQ(symtable_insert_func(table, "callee", TYPE_DOUBLE, false, &callee), ERR_OK);
  ASSERT_EQ(AttachParamLists(callee, {{{"callee_param", TYPE_DOUBLE}}}), ERR_OK);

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

  Symbol* callee_param = nullptr;
  ASSERT_EQ(symtable_lookup_var(table, "callee_param", &callee_param), ERR_OK);
  ASSERT_NE(callee_param, nullptr);
  EXPECT_EQ(callee_param->data.var.type, TYPE_DOUBLE);

  // Shadowing callee's own parameter directly in its body scope must fail with ERR_REDEF
  Symbol* callee_shadow_param = nullptr;
  EXPECT_EQ(symtable_insert_var(table, "callee_param", TYPE_STRING, true, &callee_shadow_param),
            ERR_REDEF);
  EXPECT_EQ(callee_shadow_param, nullptr);
  ASSERT_EQ(symtable_lookup_var(table, "callee_param", &found), ERR_OK);
  EXPECT_EQ(found, callee_param);

  Symbol* callee_local = nullptr;
  ASSERT_EQ(symtable_insert_var(table, "callee_local", TYPE_BOOLEAN, false, &callee_local), ERR_OK);

  // Leave callee: must unwind callee's body scope and restore caller's state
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
  EXPECT_EQ(symtable_scope_pop(table), ERR_INTERNAL);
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
  ASSERT_EQ(AttachParamLists(empty_parens, {{}}), ERR_OK);
  ASSERT_EQ(empty_parens->data.func.param_lists.list_count, 1u);
  EXPECT_EQ(empty_parens->data.func.param_lists.lists[0].param_count, 0u);
  EXPECT_EQ(empty_parens->data.func.param_lists.lists[0].params, nullptr);

  // 3) def plus(other: Int): Int (1 param list with 1 param)
  ASSERT_EQ(symtable_add_ext(table, "value", TYPE_INT, "plus", TYPE_INT, &single_param), ERR_OK);
  EXPECT_EQ(AttachParamLists(single_param, {{{"other", TYPE_INT}, {"other", TYPE_DOUBLE}}}),
            ERR_REDEF);
  ASSERT_EQ(AttachParamLists(single_param, {{{"other", TYPE_INT}}}), ERR_OK);
  ASSERT_EQ(single_param->data.func.param_lists.list_count, 1u);
  ASSERT_EQ(single_param->data.func.param_lists.lists[0].param_count, 1u);
  EXPECT_STREQ(single_param->data.func.param_lists.lists[0].params[0].name, "other");
  EXPECT_EQ(single_param->data.func.param_lists.lists[0].params[0].type, TYPE_INT);

  // 4) EXTKW + PARAMLISTS: def wrap(prefix: String)()(suffix: String, repeat: Int): String
  ASSERT_EQ(symtable_add_ext(table, "base", TYPE_STRING, "wrap", TYPE_STRING, &multi_list), ERR_OK);
  EXPECT_EQ(AttachParamLists(multi_list, {{{"prefix", TYPE_STRING}}, {}, {{"prefix", TYPE_INT}}}),
            ERR_REDEF);
  ASSERT_EQ(AttachParamLists(
                multi_list,
                {{{"prefix", TYPE_STRING}}, {}, {{"suffix", TYPE_STRING}, {"repeat", TYPE_INT}}}),
            ERR_OK);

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
  EXPECT_EQ(AttachParamLists(ext, {{{"self", TYPE_INT}}}), ERR_REDEF);
  EXPECT_EQ(AttachParamLists(ext, {{{"self", TYPE_STRING}}}), ERR_REDEF);
  EXPECT_EQ(ext->data.func.param_lists.lists, nullptr);
  EXPECT_EQ(ext->data.func.param_lists.list_count, 0u);

  // List 2: receiver name and earlier params must still be rejected in later parameter lists
  EXPECT_EQ(AttachParamLists(ext, {{{"a", TYPE_INT}}, {}, {{"self", TYPE_DOUBLE}}}), ERR_REDEF);
  EXPECT_EQ(AttachParamLists(ext, {{{"a", TYPE_INT}}, {}, {{"a", TYPE_DOUBLE}}}), ERR_REDEF);
  EXPECT_EQ(ext->data.func.param_lists.lists, nullptr);

  // Valid signature succeeds
  ASSERT_EQ(
      AttachParamLists(ext, {{{"a", TYPE_INT}}, {}, {{"b", TYPE_STRING}, {"c", TYPE_DOUBLE}}}),
      ERR_OK);
  ASSERT_EQ(ext->data.func.param_lists.list_count, 3u);
  EXPECT_EQ(ext->data.func.param_lists.lists[0].param_count, 1u);
  EXPECT_EQ(ext->data.func.param_lists.lists[1].param_count, 0u);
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
  ASSERT_EQ(AttachParamLists(ext_plus, {{{"other", TYPE_INT}}}), ERR_OK);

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

  // Shadowing the extension receiver or explicit parameter directly in the body fails with ERR_REDEF
  Symbol* body_recv = nullptr;
  Symbol* body_other = nullptr;
  EXPECT_EQ(symtable_insert_var(table, "value", TYPE_STRING, false, &body_recv), ERR_REDEF);
  EXPECT_EQ(body_recv, nullptr);
  EXPECT_EQ(symtable_insert_var(table, "other", TYPE_STRING, false, &body_other), ERR_REDEF);
  EXPECT_EQ(body_other, nullptr);

  Symbol* found = nullptr;
  ASSERT_EQ(symtable_lookup_var(table, "value", &found), ERR_OK);
  EXPECT_EQ(found, recv_sym);
  ASSERT_EQ(symtable_lookup_var(table, "other", &found), ERR_OK);
  EXPECT_EQ(found, param_sym);

  // Nested block scope can still shadow both the extension receiver and the explicit parameter
  ASSERT_EQ(symtable_scope_push(table), ERR_OK);
  Symbol* nested_recv = nullptr;
  Symbol* nested_other = nullptr;
  ASSERT_EQ(symtable_insert_var(table, "value", TYPE_BOOLEAN, true, &nested_recv), ERR_OK);
  ASSERT_EQ(symtable_insert_var(table, "other", TYPE_DOUBLE, true, &nested_other), ERR_OK);
  ASSERT_NE(nested_recv, nullptr);
  ASSERT_NE(nested_other, nullptr);
  EXPECT_NE(nested_recv, recv_sym);
  EXPECT_NE(nested_other, param_sym);
  EXPECT_FALSE(nested_recv->data.var.is_param);
  EXPECT_FALSE(nested_other->data.var.is_param);

  // Redeclaring inside the same nested scope must fail with ERR_REDEF
  Symbol* redef = nullptr;
  EXPECT_EQ(symtable_insert_var(table, "value", TYPE_DOUBLE, true, &redef), ERR_REDEF);
  EXPECT_EQ(redef, nullptr);
  EXPECT_EQ(symtable_insert_var(table, "other", TYPE_INT, true, &redef), ERR_REDEF);
  EXPECT_EQ(redef, nullptr);

  ASSERT_EQ(symtable_lookup_var(table, "value", &found), ERR_OK);
  EXPECT_EQ(found, nested_recv);
  ASSERT_EQ(symtable_lookup_var(table, "other", &found), ERR_OK);
  EXPECT_EQ(found, nested_other);

  // Popping nested scope restores original recv_sym and param_sym
  ASSERT_EQ(symtable_scope_pop(table), ERR_OK);
  ASSERT_EQ(symtable_lookup_var(table, "value", &found), ERR_OK);
  EXPECT_EQ(found, recv_sym);
  ASSERT_EQ(symtable_lookup_var(table, "other", &found), ERR_OK);
  EXPECT_EQ(found, param_sym);

  symtable_leave_func(table);
  EXPECT_EQ(symtable_current_func(table), nullptr);
  EXPECT_EQ(symtable_lookup_var(table, "value", &found), ERR_UNDEF);
  EXPECT_EQ(symtable_lookup_var(table, "other", &found), ERR_UNDEF);
  EXPECT_EQ(symtable_scope_pop(table), ERR_INTERNAL);
}

TEST_F(SymTableTest, ExtMethodLocalsPersistReceiverParamsAndBodyVarsAfterLeave) {
  Symbol* ext = nullptr;
  ASSERT_EQ(symtable_add_ext(table, "recv", TYPE_STRING, "format", TYPE_STRING, &ext), ERR_OK);
  ASSERT_EQ(AttachParamLists(ext, {{{"prefix", TYPE_STRING}}, {{"count", TYPE_INT}}}), ERR_OK);

  ASSERT_EQ(symtable_enter_func(table, ext), ERR_OK);

  Symbol* recv_sym = nullptr;
  Symbol* prefix_sym = nullptr;
  Symbol* count_sym = nullptr;
  ASSERT_EQ(symtable_lookup_var(table, "recv", &recv_sym), ERR_OK);
  ASSERT_EQ(symtable_lookup_var(table, "prefix", &prefix_sym), ERR_OK);
  ASSERT_EQ(symtable_lookup_var(table, "count", &count_sym), ERR_OK);

  Symbol* body_var = nullptr;
  ASSERT_EQ(symtable_insert_var(table, "result", TYPE_STRING, true, &body_var), ERR_OK);

  // Trying to shadow receiver or param directly in the body scope must fail and not pollute locals
  Symbol* body_shadow_recv = nullptr;
  Symbol* body_shadow_prefix = nullptr;
  EXPECT_EQ(symtable_insert_var(table, "recv", TYPE_INT, false, &body_shadow_recv), ERR_REDEF);
  EXPECT_EQ(body_shadow_recv, nullptr);
  EXPECT_EQ(symtable_insert_var(table, "prefix", TYPE_DOUBLE, false, &body_shadow_prefix),
            ERR_REDEF);
  EXPECT_EQ(body_shadow_prefix, nullptr);

  ASSERT_EQ(symtable_scope_push(table), ERR_OK);
  Symbol* shadowed_recv = nullptr;
  ASSERT_EQ(symtable_insert_var(table, "recv", TYPE_INT, false, &shadowed_recv), ERR_OK);
  ASSERT_EQ(symtable_scope_pop(table), ERR_OK);

  symtable_leave_func(table);

  // All 5 variables (receiver, 2 params, body var, nested shadowed recv) persist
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
  ASSERT_EQ(AttachParamLists(ext_int, {{{"step", TYPE_INT}}}), ERR_OK);

  ASSERT_EQ(symtable_add_ext(table, "value", TYPE_STRING, "calleeExt", TYPE_UNKNOWN, &ext_str),
            ERR_OK);
  ASSERT_EQ(AttachParamLists(ext_str, {{{"flag", TYPE_BOOLEAN}}}), ERR_OK);

  // Enter callerExt and push a nested block scope
  ASSERT_EQ(symtable_enter_func(table, ext_int), ERR_OK);
  ASSERT_EQ(symtable_scope_push(table), ERR_OK);
  Symbol* caller_local = nullptr;
  ASSERT_EQ(symtable_insert_var(table, "tmp", TYPE_INT, false, &caller_local), ERR_OK);

  // Step into calleeExt while paused in callerExt's nested scope
  ASSERT_EQ(symtable_enter_func(table, ext_str), ERR_OK);
  EXPECT_EQ(symtable_current_func(table), ext_str);

  Symbol* found = nullptr;
  Symbol* callee_recv = nullptr;
  ASSERT_EQ(symtable_lookup_var(table, "value", &callee_recv), ERR_OK);
  ASSERT_NE(callee_recv, nullptr);
  EXPECT_EQ(callee_recv->data.var.type, TYPE_STRING);
  ASSERT_EQ(symtable_lookup_var(table, "flag", &found), ERR_OK);
  EXPECT_EQ(symtable_lookup_var(table, "step", &found), ERR_UNDEF);
  EXPECT_EQ(symtable_lookup_var(table, "tmp", &found), ERR_UNDEF);

  // Trying to shadow calleeExt's receiver directly in its body must fail with ERR_REDEF
  Symbol* callee_shadow_value = nullptr;
  EXPECT_EQ(symtable_insert_var(table, "value", TYPE_DOUBLE, true, &callee_shadow_value),
            ERR_REDEF);
  EXPECT_EQ(callee_shadow_value, nullptr);
  ASSERT_EQ(symtable_lookup_var(table, "value", &found), ERR_OK);
  EXPECT_EQ(found, callee_recv);

  // Shadowing calleeExt's receiver in a nested block stays isolated from callerExt
  ASSERT_EQ(symtable_scope_push(table), ERR_OK);
  Symbol* callee_nested_value = nullptr;
  ASSERT_EQ(symtable_insert_var(table, "value", TYPE_DOUBLE, true, &callee_nested_value), ERR_OK);
  ASSERT_EQ(symtable_lookup_var(table, "value", &found), ERR_OK);
  EXPECT_EQ(found, callee_nested_value);

  // Leave calleeExt: unwinds calleeExt's scopes and restores callerExt's receiver and nested scope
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
  EXPECT_EQ(symtable_scope_pop(table), ERR_INTERNAL);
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
   *   // <--- Scope [1] (params: text) + Scope [2] (body) snapshot
   *   val length = strLength(text)
   *   var index = length - 1
   *   var result = ""
   *   while index >= 0 do
   *     val code = ord(text, index)
   *     val character = chr(code)
   *     // <--- Scope [3] snapshot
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

  // 1) Global Scope [0]
  // @main def stringsExample(): Unit =
  ASSERT_EQ(symtable_insert_func(table, "stringsExample", TYPE_UNIT, true, &ret), ERR_OK);
  ASSERT_EQ(AttachParamLists(ret, {{}}), ERR_OK);

  // def reverse(text: String): String =
  ASSERT_EQ(symtable_insert_func(table, "reverse", TYPE_STRING, false, &reverse_func), ERR_OK);
  ASSERT_EQ(AttachParamLists(reverse_func, {{{"text", TYPE_STRING}}}), ERR_OK);

  // def halfLength(length: Int): Double =
  ASSERT_EQ(symtable_insert_func(table, "halfLength", TYPE_DOUBLE, false, &ret), ERR_OK);
  ASSERT_EQ(AttachParamLists(ret, {{{"length", TYPE_INT}}}), ERR_OK);

  // def factorialIterative(n: Int): Int =
  ASSERT_EQ(symtable_insert_func(table, "factorialIterative", TYPE_INT, false, &ret), ERR_OK);
  ASSERT_EQ(AttachParamLists(ret, {{{"n", TYPE_INT}}}), ERR_OK);

  // def answer: Int =
  ASSERT_EQ(symtable_insert_func(table, "answer", TYPE_INT, false, &ret), ERR_OK);

  // def add(left: Int)(middle: Int)(right: Int): Int =
  ASSERT_EQ(symtable_insert_func(table, "add", TYPE_INT, false, &ret), ERR_OK);
  ASSERT_EQ(
      AttachParamLists(ret, {{{"left", TYPE_INT}}, {{"middle", TYPE_INT}}, {{"right", TYPE_INT}}}),
      ERR_OK);

  // def offset()(value: Int): Int =
  ASSERT_EQ(symtable_insert_func(table, "offset", TYPE_INT, false, &ret), ERR_OK);
  ASSERT_EQ(AttachParamLists(ret, {{}, {{"value", TYPE_INT}}}), ERR_OK);

  // 2) Body Scope [1] body of def reverse + params (text: String)
  ASSERT_EQ(symtable_enter_func(table, reverse_func), ERR_OK);
  ASSERT_EQ(symtable_insert_var(table, "length", TYPE_INT, false, &ret), ERR_OK);    // val length
  ASSERT_EQ(symtable_insert_var(table, "index", TYPE_INT, true, &ret), ERR_OK);      // var index
  ASSERT_EQ(symtable_insert_var(table, "result", TYPE_STRING, true, &ret), ERR_OK);  // var result

  // 3) Local Scope [2]: nested while loop in def reverse
  ASSERT_EQ(symtable_scope_push(table), ERR_OK);
  ASSERT_EQ(symtable_insert_var(table, "code", TYPE_INT, false, &ret), ERR_OK);  // val code
  ASSERT_EQ(symtable_insert_var(table, "character", TYPE_STRING, false, &ret),
            ERR_OK);  // val character

  // symtable_dump(table);
}