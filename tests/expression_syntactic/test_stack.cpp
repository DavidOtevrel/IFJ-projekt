/**
 * IFJ26
 * @file test_stack.cpp
 *
 * @brief unit tests of the stack in expression_syntactic.c
 *
 * AI-generated (Claude), prompt: "prosim napis GoogleTest unit test pro muj zasobnik"
 */
#include <gtest/gtest.h>

#include <cstdlib>
#include <cstring>
#include <vector>

#define expression_syntactic expression_syntactic_in_test_stack

extern "C" {
#include "expression_syntactic.c"  // staticke funkce zasobniku
}

// Helpers

/** @brief terminal element with a heap-allocated copy of the text (NULL = no string) */
static StackElem make_terminal(TableTerminalClass terminal_class, const char* text, int line) {
  StackElem elem = {};
  Token token = {};
  token.type = TOKEN_IDENTIFIER;
  token.line = line;
  if (text != nullptr) {
    size_t len = std::strlen(text) + 1;
    token.str = static_cast<char*>(std::malloc(len));
    std::memcpy(token.str, text, len);
  }
  elem.kind = ELEM_TERMINAL;
  elem.next = nullptr;
  elem.data.elem_terminal.terminal_class = terminal_class;
  elem.data.elem_terminal.token = token;
  return elem;
}

/** @brief expression node element holding an int literal */
static StackElem make_expr(long long value) {
  StackElem elem = {};
  ExprNode* node = nullptr;
  EXPECT_EQ(ast_expr_create_int(value, 1, &node), ERR_OK);
  elem.kind = ELEM_EXPR_NODE;
  elem.next = nullptr;
  elem.data.elem_expr_node.expr_node = node;
  return elem;
}

/** @brief handle element (no data) */
static StackElem make_handle() {
  StackElem elem = {};
  elem.kind = ELEM_HANDLE;
  elem.next = nullptr;
  return elem;
}

/** @brief kinds of the elements from the top to the bottom */
static std::vector<StackElemKind> kinds_from_top(const Stack* stack) {
  std::vector<StackElemKind> kinds;
  for (const StackElem* elem = stack->top; elem != nullptr; elem = elem->next) {
    kinds.push_back(elem->kind);
  }
  return kinds;
}

class StackTest : public ::testing::Test {
 protected:
  Stack stack;
  void SetUp() override { stack_init(&stack); }
  void TearDown() override { stack_clear(&stack); }  // uklid i kdyz test selze
};

// init / is_empty

TEST_F(StackTest, InitCreatesEmptyStack) {
  EXPECT_TRUE(stack_is_empty(&stack));
  EXPECT_EQ(stack.top, nullptr);
}

// push / top / pop

TEST_F(StackTest, PushMakesStackNonEmpty) {
  ASSERT_EQ(stack_push(&stack, make_terminal(TCLASS_ID, "x", 1)), ERR_OK);
  EXPECT_FALSE(stack_is_empty(&stack));
}

TEST_F(StackTest, TopOnEmptyStackFails) {
  StackElem top;
  EXPECT_EQ(stack_top(&stack, &top), ERR_INTERNAL);
}

TEST_F(StackTest, TopReturnsCopyOfLastPushedAndKeepsStack) {
  ASSERT_EQ(stack_push(&stack, make_terminal(TCLASS_ID, "a", 1)), ERR_OK);
  ASSERT_EQ(stack_push(&stack, make_terminal(TCLASS_ADD_SUB, "+", 2)), ERR_OK);

  StackElem top;
  ASSERT_EQ(stack_top(&stack, &top), ERR_OK);
  EXPECT_EQ(top.kind, ELEM_TERMINAL);
  EXPECT_EQ(top.data.elem_terminal.terminal_class, TCLASS_ADD_SUB);
  EXPECT_EQ(top.data.elem_terminal.token.line, 2);
  EXPECT_STREQ(top.data.elem_terminal.token.str, "+");
  EXPECT_EQ(top.next, nullptr);  // kopie nema platny next

  // zasobnik se nezmenil (kopii NEuvolnujeme, str patri prvku na zasobniku)
  EXPECT_EQ(stack.top->data.elem_terminal.token.str, top.data.elem_terminal.token.str);
  EXPECT_NE(stack.top->next, nullptr);
}

TEST_F(StackTest, PopRemovesTopElement) {
  ASSERT_EQ(stack_push(&stack, make_terminal(TCLASS_ID, "a", 1)), ERR_OK);
  ASSERT_EQ(stack_push(&stack, make_terminal(TCLASS_ID, "b", 2)), ERR_OK);

  stack_pop(&stack);

  StackElem top;
  ASSERT_EQ(stack_top(&stack, &top), ERR_OK);
  EXPECT_STREQ(top.data.elem_terminal.token.str, "a");
}

TEST_F(StackTest, PopOnEmptyStackDoesNothing) {
  stack_pop(&stack);
  EXPECT_TRUE(stack_is_empty(&stack));
}

TEST_F(StackTest, PopLastElementMakesStackEmpty) {
  ASSERT_EQ(stack_push(&stack, make_handle()), ERR_OK);
  stack_pop(&stack);
  EXPECT_TRUE(stack_is_empty(&stack));
}

TEST_F(StackTest, PopDoesNotDestroyExprNode) {
  StackElem elem = make_expr(42);
  ExprNode* node = elem.data.elem_expr_node.expr_node;
  ASSERT_EQ(stack_push(&stack, elem), ERR_OK);

  stack_pop(&stack);  // strom prebira volajici

  EXPECT_EQ(node->kind, KIND_INT);
  EXPECT_EQ(node->data.kind_int.value, 42);
  ast_expr_destroy(node);
}

TEST_F(StackTest, PushIgnoresNextPointerOfInput) {
  StackElem elem = make_terminal(TCLASS_ID, "a", 1);
  elem.next = reinterpret_cast<StackElem*>(0x1);  // smeti
  ASSERT_EQ(stack_push(&stack, elem), ERR_OK);
  EXPECT_EQ(stack.top->next, nullptr);
}

// topmost_terminal

TEST_F(StackTest, TopmostTerminalOnEmptyStackFails) {
  StackElem terminal;
  EXPECT_EQ(stack_topmost_terminal(&stack, &terminal), ERR_INTERNAL);
}

TEST_F(StackTest, TopmostTerminalFailsWithoutTerminal) {
  ASSERT_EQ(stack_push(&stack, make_expr(1)), ERR_OK);
  ASSERT_EQ(stack_push(&stack, make_handle()), ERR_OK);

  StackElem terminal;
  EXPECT_EQ(stack_topmost_terminal(&stack, &terminal), ERR_INTERNAL);
}

TEST_F(StackTest, TopmostTerminalSkipsExprAndHandle) {
  ASSERT_EQ(stack_push(&stack, make_terminal(TCLASS_EXPR_END, nullptr, 0)), ERR_OK);
  ASSERT_EQ(stack_push(&stack, make_terminal(TCLASS_ADD_SUB, "+", 3)), ERR_OK);
  ASSERT_EQ(stack_push(&stack, make_expr(7)), ERR_OK);
  ASSERT_EQ(stack_push(&stack, make_handle()), ERR_OK);

  StackElem terminal;
  ASSERT_EQ(stack_topmost_terminal(&stack, &terminal), ERR_OK);
  EXPECT_EQ(terminal.kind, ELEM_TERMINAL);
  EXPECT_EQ(terminal.data.elem_terminal.terminal_class, TCLASS_ADD_SUB);
  EXPECT_EQ(terminal.data.elem_terminal.token.line, 3);
  EXPECT_EQ(terminal.next, nullptr);
}

// insert_handle

TEST_F(StackTest, InsertHandleWithoutTerminalFailsAndKeepsStack) {
  ASSERT_EQ(stack_push(&stack, make_expr(1)), ERR_OK);

  EXPECT_EQ(stack_insert_handle(&stack), ERR_INTERNAL);
  EXPECT_EQ(kinds_from_top(&stack), (std::vector<StackElemKind>{ELEM_EXPR_NODE}));
}

TEST_F(StackTest, InsertHandleOnEmptyStackFails) {
  EXPECT_EQ(stack_insert_handle(&stack), ERR_INTERNAL);
  EXPECT_TRUE(stack_is_empty(&stack));
}

TEST_F(StackTest, InsertHandleAboveTerminalOnTop) {
  ASSERT_EQ(stack_push(&stack, make_terminal(TCLASS_EXPR_END, nullptr, 0)), ERR_OK);

  ASSERT_EQ(stack_insert_handle(&stack), ERR_OK);
  EXPECT_EQ(kinds_from_top(&stack), (std::vector<StackElemKind>{ELEM_HANDLE, ELEM_TERMINAL}));
}

TEST_F(StackTest, InsertHandleKeepsExprAboveHandle) {
  // dno -> vrchol: $ + E   =>   $ + < E   (handle primo nad nejvyssim terminalem)
  ASSERT_EQ(stack_push(&stack, make_terminal(TCLASS_EXPR_END, nullptr, 0)), ERR_OK);
  ASSERT_EQ(stack_push(&stack, make_terminal(TCLASS_ADD_SUB, "+", 1)), ERR_OK);
  ASSERT_EQ(stack_push(&stack, make_expr(5)), ERR_OK);

  ASSERT_EQ(stack_insert_handle(&stack), ERR_OK);
  EXPECT_EQ(kinds_from_top(&stack), (std::vector<StackElemKind>{ELEM_EXPR_NODE, ELEM_HANDLE,
                                                                ELEM_TERMINAL, ELEM_TERMINAL}));

  // topmost_terminal handle preskoci
  StackElem terminal;
  ASSERT_EQ(stack_topmost_terminal(&stack, &terminal), ERR_OK);
  EXPECT_EQ(terminal.data.elem_terminal.terminal_class, TCLASS_ADD_SUB);
}

TEST_F(StackTest, InsertHandleTwiceUsesSameTerminal) {
  ASSERT_EQ(stack_push(&stack, make_terminal(TCLASS_EXPR_END, nullptr, 0)), ERR_OK);
  ASSERT_EQ(stack_insert_handle(&stack), ERR_OK);
  ASSERT_EQ(stack_insert_handle(&stack), ERR_OK);
  EXPECT_EQ(kinds_from_top(&stack),
            (std::vector<StackElemKind>{ELEM_HANDLE, ELEM_HANDLE, ELEM_TERMINAL}));
}

// clear

TEST_F(StackTest, ClearEmptiesStackOfAllKinds) {
  ASSERT_EQ(stack_push(&stack, make_terminal(TCLASS_ID, "name", 1)), ERR_OK);
  ASSERT_EQ(stack_push(&stack, make_expr(1)), ERR_OK);
  ASSERT_EQ(stack_push(&stack, make_handle()), ERR_OK);
  ASSERT_EQ(stack_push(&stack, make_terminal(TCLASS_ADD_SUB, "+", 1)), ERR_OK);
  ASSERT_EQ(stack_push(&stack, make_expr(2)), ERR_OK);

  stack_clear(&stack);

  EXPECT_TRUE(stack_is_empty(&stack));
  // uniky (token->str, ExprNode) zachyti Valgrind / ASan
}

TEST_F(StackTest, ClearOnEmptyStackIsSafe) {
  stack_clear(&stack);
  EXPECT_TRUE(stack_is_empty(&stack));
}

TEST_F(StackTest, StackIsReusableAfterClear) {
  ASSERT_EQ(stack_push(&stack, make_expr(1)), ERR_OK);
  stack_clear(&stack);

  ASSERT_EQ(stack_push(&stack, make_terminal(TCLASS_ID, "x", 1)), ERR_OK);
  StackElem top;
  ASSERT_EQ(stack_top(&stack, &top), ERR_OK);
  EXPECT_EQ(top.kind, ELEM_TERMINAL);
}