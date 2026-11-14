#include <gtest/gtest.h>

#include <cstdio>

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

  symtable_destroy(table);
}

TEST_F(SymTableTest, InsertReturnsInitializedVariableSymbol) {
  Symbol* inserted = nullptr;

  ASSERT_EQ(symtable_scope_push(table), ERR_OK);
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
  EXPECT_FALSE(inserted->data.func.is_main);
  EXPECT_EQ(inserted->data.func.builtin, BI_NONE);
  EXPECT_STREQ(inserted->data.func.label, "fn$compute");
}

TEST_F(SymTableTest, MainFunctionGetsMainLabel) {
  Symbol* inserted = nullptr;

  ASSERT_EQ(symtable_insert_func(table, "entry_point", TYPE_UNIT, true, &inserted), ERR_OK);
  ASSERT_NE(inserted, nullptr);
  EXPECT_TRUE(inserted->data.func.is_main);
  EXPECT_TRUE(inserted->data.func.return_explicit);
  EXPECT_STREQ(inserted->data.func.label, "$main");
}

TEST_F(SymTableTest, ImplicitFunctionReturnIsNotExplicit) {
  Symbol* inserted = nullptr;

  ASSERT_EQ(symtable_insert_func(table, "infer", TYPE_UNKNOWN, false, &inserted), ERR_OK);
  ASSERT_NE(inserted, nullptr);
  EXPECT_EQ(inserted->data.func.return_type, TYPE_UNKNOWN);
  EXPECT_FALSE(inserted->data.func.return_explicit);
}

TEST_F(SymTableTest, InsertCopiesTheName) {
  char name[] = "temporary";
  Symbol* inserted = nullptr;

  ASSERT_EQ(symtable_scope_push(table), ERR_OK);
  ASSERT_EQ(symtable_insert_var(table, name, TYPE_UNKNOWN, false, &inserted), ERR_OK);
  name[0] = 'X';

  ASSERT_NE(inserted, nullptr);
  EXPECT_STREQ(inserted->name, "temporary");
}

TEST_F(SymTableTest, DuplicateSymbolIsRejected) {
  Symbol* first = nullptr;
  Symbol* second = nullptr;

  ASSERT_EQ(symtable_scope_push(table), ERR_OK);
  ASSERT_EQ(symtable_insert_var(table, "duplicate", TYPE_UNKNOWN, false, &first), ERR_OK);
  EXPECT_EQ(symtable_insert_var(table, "duplicate", TYPE_UNKNOWN, false, &second), ERR_REDEF);
  EXPECT_EQ(second, nullptr);

  Symbol* found = nullptr;
  ASSERT_EQ(symtable_lookup_var(table, "duplicate", &found), ERR_OK);
  EXPECT_EQ(found, first);
  EXPECT_NE(second, first);
}

TEST_F(SymTableTest, LookupFindsInsertedSymbolAndReturnsSamePointer) {
  Symbol* inserted = nullptr;
  Symbol* found = nullptr;

  ASSERT_EQ(symtable_scope_push(table), ERR_OK);
  ASSERT_EQ(symtable_insert_var(table, "value", TYPE_UNKNOWN, false, &inserted), ERR_OK);
  ASSERT_EQ(symtable_lookup_var(table, "value", &found), ERR_OK);

  EXPECT_EQ(found, inserted);
}

TEST_F(SymTableTest, VariablesAndFunctionsHaveSeparateNamespaces) {
  Symbol* variable = nullptr;
  Symbol* function = nullptr;

  ASSERT_EQ(symtable_insert_func(table, "same_name", TYPE_UNKNOWN, false, &function), ERR_OK);
  ASSERT_EQ(symtable_scope_push(table), ERR_OK);
  ASSERT_EQ(symtable_insert_var(table, "same_name", TYPE_UNKNOWN, false, &variable), ERR_OK);

  Symbol* found_var = nullptr;
  Symbol* found_func = nullptr;
  ASSERT_EQ(symtable_lookup_var(table, "same_name", &found_var), ERR_OK);
  ASSERT_EQ(symtable_lookup_func(table, "same_name", &found_func), ERR_OK);
  EXPECT_EQ(found_var, variable);
  EXPECT_EQ(found_func, function);
}

TEST_F(SymTableTest, LookupReturnsUndefinedForUnknownName) {
  Symbol* found = nullptr;

  EXPECT_EQ(symtable_lookup_var(table, "unknown", &found), ERR_UNDEF);
  EXPECT_EQ(found, nullptr);
}

TEST_F(SymTableTest, EmptyNamesCanBeInsertedAndLookedUp) {
  Symbol* inserted = nullptr;
  Symbol* found = nullptr;

  ASSERT_EQ(symtable_scope_push(table), ERR_OK);
  ASSERT_EQ(symtable_insert_var(table, "", TYPE_STRING, false, &inserted), ERR_OK);
  ASSERT_NE(inserted, nullptr);
  ASSERT_EQ(symtable_lookup_var(table, "", &found), ERR_OK);
  EXPECT_EQ(found, inserted);
  EXPECT_STREQ(found->name, "");
}

TEST_F(SymTableTest, OptionalOutputSymbolCanBeOmitted) {
  EXPECT_EQ(symtable_insert_func(table, "without_output_func", TYPE_UNIT, false, nullptr), ERR_OK);

  ASSERT_EQ(symtable_scope_push(table), ERR_OK);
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

  ASSERT_EQ(symtable_scope_push(table), ERR_OK);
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

// TEST_F(SymTableTest, SymtableDump) {
//   constexpr DataType types[] = {TYPE_UNKNOWN, TYPE_INT,     TYPE_DOUBLE, TYPE_STRING,
//                                 TYPE_UNIT,    TYPE_BOOLEAN, TYPE_ANY};
//   constexpr int type_count = sizeof(types) / sizeof(types[0]);
//   char name[32];
//   Symbol* ret = nullptr;

//   ASSERT_EQ(symtable_insert_func(table, "my_main", TYPE_UNIT, true, &ret), ERR_OK);
//   for (int i = 0; i < 9; i++) {
//     std::snprintf(name, sizeof(name), "func_%d", i);
//     ASSERT_EQ(symtable_insert_func(table, name, types[i % type_count], false, &ret), ERR_OK);
//   }

//   ASSERT_EQ(symtable_scope_push(table), ERR_OK);
//   for (int i = 0; i < 10; i++) {
//     std::snprintf(name, sizeof(name), "var_%d", i);
//     ASSERT_EQ(symtable_insert_var(table, name, types[i % type_count], false, &ret), ERR_OK);
//   }

//   symtable_dump(table);
// }

TEST_F(SymTableTest, RejectsGlobalVariableInsertionAndGlobalScopePop) {
  Symbol* inserted = nullptr;
  EXPECT_EQ(symtable_insert_var(table, "global_var", TYPE_INT, false, &inserted), ERR_INTERNAL);
  EXPECT_EQ(inserted, nullptr);
  EXPECT_EQ(symtable_scope_pop(table), ERR_INTERNAL);
}

TEST_F(SymTableTest, RejectsFunctionInsertionOutsideGlobalScope) {
  Symbol* inserted = nullptr;
  ASSERT_EQ(symtable_insert_func(table, "global_func", TYPE_UNIT, false, &inserted), ERR_OK);

  inserted = nullptr;
  EXPECT_EQ(symtable_scope_push(table), ERR_OK);
  EXPECT_EQ(symtable_insert_func(table, "nested_func", TYPE_UNIT, false, &inserted), ERR_INTERNAL);
  EXPECT_EQ(inserted, nullptr);
  ASSERT_EQ(symtable_scope_pop(table), ERR_OK);
}

TEST_F(SymTableTest, ScopePushAndPopControlVariableVisibility) {
  Symbol* outer = nullptr;
  ASSERT_EQ(symtable_scope_push(table), ERR_OK);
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

  ASSERT_EQ(symtable_scope_pop(table), ERR_OK);
  EXPECT_EQ(symtable_scope_pop(table), ERR_INTERNAL);
}