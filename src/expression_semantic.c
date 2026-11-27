/**
 * IFJ26
 * @file expression_semantic.c
 *
 * @brief implementation of semantic analysis of expressions
 * @author Anna Svačinová (xsvacia00)
 */
#include "expression_semantic.h"

#include <stddef.h>
#include <string.h>

#include "ast.h"
#include "error.h"
#include "statement_semantic.h"
#include "symtable.h"

// Int to double conversion function

/**
 * @brief converts an int expression node to double
 *
 * @param[in,out] expr_node pointer to the node to convert
 * @return ERR_OK on success, ERR_INTERNAL on alloc failure
 */
static ErrorCode int_to_double(ExprNode** expr_node) {
  if ((*expr_node)->type == TYPE_INT) {
    ExprNode* new_node = NULL;  // pro novy uzel
    ErrorCode error_code = ast_expr_create_int_to_double(*expr_node, &new_node);
    if (error_code != ERR_OK) {
      return error_code;
    }
    *expr_node = new_node;  // nahradime
  }
  return ERR_OK;
}

// Expression node analysis functions

/**
 * @brief analyzes a unary node
 *
 * @param[in,out] expr_node unary node
 * @param[in] table symbol table
 * @return ERR_OK on success, ERR_TYPE if the operand is not a number,
 *         or an error code from operand analysis
 */
static ErrorCode analyze_unary(ExprNode* expr_node, SymTable* table) {
  ErrorCode error_code = expression_semantic(expr_node->data.kind_unary.operand,
                                             table);  // zanalyzuje operand
  if (error_code != ERR_OK) {
    return error_code;
  }

  // -
  if (expr_node->data.kind_unary.op == OP_NEG &&
      (expr_node->data.kind_unary.operand->type == TYPE_INT ||
       expr_node->data.kind_unary.operand->type == TYPE_DOUBLE)) {  // uz zjisteny typ operandu
    expr_node->type = expr_node->data.kind_unary.operand->type;     // prenese se na unarni uzel
    return ERR_OK;
  }

  // !
  if (expr_node->data.kind_unary.op == OP_NOT &&
      expr_node->data.kind_unary.operand->type == TYPE_BOOLEAN) {
    expr_node->type = TYPE_BOOLEAN;
    return ERR_OK;
  }

  return ERR_TYPE;
}

/**
 * @brief analyzes a binary node
 *
 * @param[in,out] expr_node binary node
 * @param[in] table symbol table
 * @return ERR_OK on success, ERR_TYPE on incompatible operand types,
 *         ERR_INTERNAL on unknown operator or on alloc failure,
 *         or an error code from operand analysis
 */
static ErrorCode analyze_binary(ExprNode* expr_node, SymTable* table) {
  ErrorCode error_code = expression_semantic(expr_node->data.kind_binary.left_operand, table);
  if (error_code != ERR_OK) {  // zanalyzuje levy operand
    return error_code;
  }
  error_code = expression_semantic(expr_node->data.kind_binary.right_operand, table);
  if (error_code != ERR_OK) {  // zanalyzuje pravy operand
    return error_code;
  }

  // + - * /
  if (expr_node->data.kind_binary.op == OP_ADD || expr_node->data.kind_binary.op == OP_SUB ||
      expr_node->data.kind_binary.op == OP_MUL || expr_node->data.kind_binary.op == OP_DIV) {
    // string + string = string
    if (expr_node->data.kind_binary.left_operand->type == TYPE_STRING &&
        expr_node->data.kind_binary.op == OP_ADD &&
        expr_node->data.kind_binary.right_operand->type == TYPE_STRING) {
      expr_node->type = TYPE_STRING;
      return ERR_OK;
    }

    // int a int = int
    if (expr_node->data.kind_binary.left_operand->type == TYPE_INT &&
        expr_node->data.kind_binary.right_operand->type == TYPE_INT) {
      expr_node->type = TYPE_INT;
      return ERR_OK;
    }

    // double a double = double
    if (expr_node->data.kind_binary.left_operand->type == TYPE_DOUBLE &&
        expr_node->data.kind_binary.right_operand->type == TYPE_DOUBLE) {
      expr_node->type = TYPE_DOUBLE;
      return ERR_OK;
    }

    // int a double = double, double a int = double
    if (expr_node->data.kind_binary.left_operand->type == TYPE_INT &&
        expr_node->data.kind_binary.right_operand->type == TYPE_DOUBLE) {
      error_code = int_to_double(
          &expr_node->data.kind_binary.left_operand);  // musi byt stejne pro generator
      if (error_code != ERR_OK) {
        return error_code;
      }
      expr_node->type = TYPE_DOUBLE;
      return ERR_OK;
    }
    if (expr_node->data.kind_binary.left_operand->type == TYPE_DOUBLE &&
        expr_node->data.kind_binary.right_operand->type == TYPE_INT) {
      error_code = int_to_double(
          &expr_node->data.kind_binary.right_operand);  // musi byt stejne pro generator
      if (error_code != ERR_OK) {
        return error_code;
      }
      expr_node->type = TYPE_DOUBLE;
      return ERR_OK;
    }

    return ERR_TYPE;
  }

  // < <= > >=
  if (expr_node->data.kind_binary.op == OP_LT || expr_node->data.kind_binary.op == OP_LE ||
      expr_node->data.kind_binary.op == OP_GT || expr_node->data.kind_binary.op == OP_GE) {
    // string a string = bool, int a int = bool, double a double = bool
    if ((expr_node->data.kind_binary.left_operand->type == TYPE_STRING &&
         expr_node->data.kind_binary.right_operand->type == TYPE_STRING) ||
        (expr_node->data.kind_binary.left_operand->type == TYPE_INT &&
         expr_node->data.kind_binary.right_operand->type == TYPE_INT) ||
        (expr_node->data.kind_binary.left_operand->type == TYPE_DOUBLE &&
         expr_node->data.kind_binary.right_operand->type == TYPE_DOUBLE)) {
      expr_node->type = TYPE_BOOLEAN;
      return ERR_OK;
    }

    // int a double = bool, double a int = bool
    if (expr_node->data.kind_binary.left_operand->type == TYPE_INT &&
        expr_node->data.kind_binary.right_operand->type == TYPE_DOUBLE) {
      error_code = int_to_double(
          &expr_node->data.kind_binary.left_operand);  // musi byt stejne pro generator
      if (error_code != ERR_OK) {
        return error_code;
      }
      expr_node->type = TYPE_BOOLEAN;
      return ERR_OK;
    }
    if (expr_node->data.kind_binary.left_operand->type == TYPE_DOUBLE &&
        expr_node->data.kind_binary.right_operand->type == TYPE_INT) {
      error_code = int_to_double(
          &expr_node->data.kind_binary.right_operand);  // musi byt stejne pro generator
      if (error_code != ERR_OK) {
        return error_code;
      }
      expr_node->type = TYPE_BOOLEAN;
      return ERR_OK;
    }

    return ERR_TYPE;
  }

  // == !=
  if (expr_node->data.kind_binary.op == OP_EQ || expr_node->data.kind_binary.op == OP_NE) {
    if (expr_node->data.kind_binary.left_operand->type == TYPE_ANY ||
        expr_node->data.kind_binary.right_operand->type == TYPE_ANY ||
        expr_node->data.kind_binary.left_operand->type == TYPE_UNKNOWN ||
        expr_node->data.kind_binary.right_operand->type == TYPE_UNKNOWN) {
      return ERR_TYPE;
    }

    // string a string = bool, int a int = bool, double a double = bool, unit a unit = bool
    // bool a bool = bool
    if (expr_node->data.kind_binary.left_operand->type ==
        expr_node->data.kind_binary.right_operand->type) {
      expr_node->type = TYPE_BOOLEAN;
      return ERR_OK;
    }

    // int a double = bool, double a int = bool
    if (expr_node->data.kind_binary.left_operand->type == TYPE_INT &&
        expr_node->data.kind_binary.right_operand->type == TYPE_DOUBLE) {
      error_code = int_to_double(&expr_node->data.kind_binary.left_operand);
      if (error_code != ERR_OK) {
        return error_code;
      }
      expr_node->type = TYPE_BOOLEAN;
      return ERR_OK;
    }
    if (expr_node->data.kind_binary.left_operand->type == TYPE_DOUBLE &&
        expr_node->data.kind_binary.right_operand->type == TYPE_INT) {
      error_code = int_to_double(&expr_node->data.kind_binary.right_operand);
      if (error_code != ERR_OK) {
        return error_code;
      }
      expr_node->type = TYPE_BOOLEAN;
      return ERR_OK;
    }

    return ERR_TYPE;
  }

  // && ||
  if (expr_node->data.kind_binary.op == OP_AND || expr_node->data.kind_binary.op == OP_OR) {
    // bool a bool = bool
    if (expr_node->data.kind_binary.left_operand->type == TYPE_BOOLEAN &&
        expr_node->data.kind_binary.right_operand->type == TYPE_BOOLEAN) {
      expr_node->type = TYPE_BOOLEAN;
      return ERR_OK;
    }
    return ERR_TYPE;
  }

  return ERR_INTERNAL;
}

/**
 * @brief analyzes a variable node or a parameterless function call without parentheses, takes its type from the symbol table
 *
 * @param[in,out] expr_node variable node
 * @param[in,out] table symbol table
 * @return ERR_OK on success,
 *         ERR_UNDEF if the variable or function is not defined,
 *         ERR_ARGS if the function expects parentheses,
 *         ERR_TYPE if return type could not be resolved,
 *         ERR_INTERNAL if variable type is unknown
 */
static ErrorCode analyze_variable(ExprNode* expr_node, SymTable* table) {
  Symbol* found_sym = NULL;  // pro nalezeny symbol

  ErrorCode error_code = symtable_lookup_var(table, expr_node->data.kind_variable.name, &found_sym);
  if (error_code == ERR_OK) {                        // definovana promenna
    if (found_sym->data.var.type == TYPE_UNKNOWN) {  // typ promenne uz musi byt odvozeny
      return ERR_INTERNAL;
    }

    expr_node->data.kind_variable.sym = found_sym;
    expr_node->type = found_sym->data.var.type;
    return ERR_OK;
  }

  // funkce definovana bez zavorek
  if (error_code == ERR_UNDEF && symtable_lookup_func(table, expr_node->data.kind_variable.name,
                                                      &found_sym) == ERR_OK) {  // definovana funkce
    if (found_sym->data.func.param_lists.list_count != 0) {
      return ERR_ARGS;  // funkce ocekavala zavorky
    }
    if (found_sym->data.func.return_type == TYPE_UNKNOWN) {
      error_code = sem_resolve_func(found_sym, table);  // zavolame analyzu
      if (error_code != ERR_OK) {
        return error_code;
      }
      if (found_sym->data.func.return_type == TYPE_UNKNOWN) {
        return ERR_TYPE;  // navratovy typ nejde odvodit
      }
    }

    // prepiseme na KIND_CALL
    char* func_name = expr_node->data.kind_variable.name;
    expr_node->kind = KIND_CALL;
    expr_node->data.kind_call.name = func_name;
    expr_node->data.kind_call.arg_lists = NULL;
    expr_node->data.kind_call.arg_list_count = 0;
    expr_node->data.kind_call.sym = found_sym;
    expr_node->type = found_sym->data.func.return_type;
    return ERR_OK;
  }

  return error_code;
}

/**
 * @brief analyzes a function call node, takes its type from the symbol table
 *
 * @param[in,out] expr_node call node
 * @param[in,out] table symbol table
 * @return ERR_OK on success,
 *         ERR_UNDEF if the function is not defined,
 *         ERR_ARGS on invalid argument list count, argument count or argument type,
 *         ERR_TYPE if return type could not be resolved,
 *         ERR_INTERNAL on alloc failure
 */
static ErrorCode analyze_call(ExprNode* expr_node, SymTable* table) {
  Symbol* found_sym = NULL;  // pro nalezeny symbol

  ErrorCode error_code = symtable_lookup_func(table, expr_node->data.kind_call.name, &found_sym);
  if (error_code != ERR_OK) {
    return error_code;
  }

  // kontrola poctu "()" - seznamu argumentu
  if (expr_node->data.kind_call.arg_list_count !=
      (int)found_sym->data.func.param_lists.list_count) {
    return ERR_ARGS;
  }

  // kazde "()" - seznam argumentu porovname se seznamem parametru
  for (int i = 0; i < expr_node->data.kind_call.arg_list_count; i++) {
    // kontrola poctu argumentu
    if (expr_node->data.kind_call.arg_lists[i].argument_count !=
        (int)found_sym->data.func.param_lists.lists[i].param_count) {
      return ERR_ARGS;
    }

    // analyza a typova kontrola kazdeho argumentu
    for (int j = 0; j < expr_node->data.kind_call.arg_lists[i].argument_count; j++) {
      error_code = expression_semantic(expr_node->data.kind_call.arg_lists[i].arguments[j], table);
      if (error_code != ERR_OK) {
        return error_code;
      }

      // parametr TYPE_ANY nebo shoda typu
      if (found_sym->data.func.param_lists.lists[i].params[j].type == TYPE_ANY ||
          expr_node->data.kind_call.arg_lists[i].arguments[j]->type ==
              found_sym->data.func.param_lists.lists[i].params[j].type) {
        continue;  // preskocime
      }

      // konverze int to double pri predani argumentu
      if (expr_node->data.kind_call.arg_lists[i].arguments[j]->type == TYPE_INT &&
          found_sym->data.func.param_lists.lists[i].params[j].type == TYPE_DOUBLE) {
        error_code = int_to_double(&expr_node->data.kind_call.arg_lists[i].arguments[j]);
        if (error_code != ERR_OK) {
          return error_code;
        }
        continue;  // preskocime
      }

      return ERR_ARGS;
    }
  }

  if (found_sym->data.func.return_type == TYPE_UNKNOWN) {
    error_code = sem_resolve_func(found_sym, table);  // zavolame analyzu
    if (error_code != ERR_OK) {
      return error_code;
    }
    if (found_sym->data.func.return_type == TYPE_UNKNOWN) {
      return ERR_TYPE;  // navratovy typ nejde odvodit
    }
  }

  expr_node->data.kind_call.sym = found_sym;
  expr_node->type = found_sym->data.func.return_type;
  return ERR_OK;
}

/**
 * @brief analyzes an if expression node
 *
 * @param[in,out] expr_node if expression node
 * @param[in,out] table symbol table
 * @return ERR_OK on success,
 *         ERR_TYPE on non-boolean condition or incompatible branch types,
 *         ERR_INTERNAL on alloc failure
 *         or error code from condition or branch expression analysis
 */
static ErrorCode analyze_if(ExprNode* expr_node, SymTable* table) {
  ErrorCode error_code =
      expression_semantic(expr_node->data.kind_if.condition, table);  // zanalyzuje podminku
  if (error_code != ERR_OK) {
    return error_code;
  }

  if (expr_node->data.kind_if.condition->type != TYPE_BOOLEAN) {
    return ERR_TYPE;
  }

  error_code =
      expression_semantic(expr_node->data.kind_if.then_expr, table);  // zanalyzuje then vetev
  if (error_code != ERR_OK) {
    return error_code;
  }

  if (expr_node->data.kind_if.else_expr == NULL) {  // musi mit vetev else
    return ERR_SYNTAX;
  }

  error_code =
      expression_semantic(expr_node->data.kind_if.else_expr, table);  // zanalyzuje else vetev
  if (error_code != ERR_OK) {
    return error_code;
  }

  // stejny typ v obou vetvich
  if (expr_node->data.kind_if.then_expr->type == expr_node->data.kind_if.else_expr->type) {
    expr_node->type = expr_node->data.kind_if.then_expr->type;  // prenese se
    return ERR_OK;
  }

  // konverze int to double ve vetvich
  if (expr_node->data.kind_if.then_expr->type == TYPE_INT &&
      expr_node->data.kind_if.else_expr->type == TYPE_DOUBLE) {
    error_code = int_to_double(&expr_node->data.kind_if.then_expr);
    if (error_code != ERR_OK) {
      return error_code;
    }
    expr_node->type = TYPE_DOUBLE;
    return ERR_OK;
  }
  if (expr_node->data.kind_if.then_expr->type == TYPE_DOUBLE &&
      expr_node->data.kind_if.else_expr->type == TYPE_INT) {
    error_code = int_to_double(&expr_node->data.kind_if.else_expr);
    if (error_code != ERR_OK) {
      return error_code;
    }
    expr_node->type = TYPE_DOUBLE;
    return ERR_OK;
  }

  return ERR_TYPE;
}

/**
 * @brief analyzes a member access or extension method call node
 *
 * @param[in,out] expr_node member expression node
 * @param[in,out] table symbol table
 * @return ERR_OK on success,
 *         ERR_UNDEF if member or extension method does not exist,
 *         ERR_ARGS on invalid argument list count, argument count or argument type,
 *         ERR_TYPE if return type could not be resolved,
 *         ERR_INTERNAL on allocation failure,
 *         or error code from receiver or argument analysis
 */
static ErrorCode analyze_member(ExprNode* expr_node, SymTable* table) {
  ErrorCode error_code = expression_semantic(expr_node->data.kind_member.receiver, table);
  if (error_code != ERR_OK) {  // zanalyzuje prijemce
    return error_code;
  }

  // VALMEM
  if (strcmp(expr_node->data.kind_member.name, "toString") == 0) {  // pokud se retezce rovnaji
    if (expr_node->data.kind_member.arg_list_count == 0 &&
        (expr_node->data.kind_member.receiver->type == TYPE_INT ||
         expr_node->data.kind_member.receiver->type == TYPE_DOUBLE ||
         expr_node->data.kind_member.receiver->type == TYPE_STRING ||
         expr_node->data.kind_member.receiver->type == TYPE_UNIT ||
         expr_node->data.kind_member.receiver->type == TYPE_BOOLEAN)) {
      expr_node->data.kind_member.variant = MEMBER_TOSTRING;
      expr_node->data.kind_member.sym = NULL;
      expr_node->type = TYPE_STRING;
      return ERR_OK;
    }
  }

  if (strcmp(expr_node->data.kind_member.name, "toInt") == 0) {
    if (expr_node->data.kind_member.arg_list_count == 0 &&
        expr_node->data.kind_member.receiver->type == TYPE_DOUBLE) {
      expr_node->data.kind_member.variant = MEMBER_TOINT;
      expr_node->data.kind_member.sym = NULL;
      expr_node->type = TYPE_INT;
      return ERR_OK;
    }
  }

  if (strcmp(expr_node->data.kind_member.name, "floor") == 0) {
    if (expr_node->data.kind_member.arg_list_count == 0 &&
        expr_node->data.kind_member.receiver->type == TYPE_DOUBLE) {
      expr_node->data.kind_member.variant = MEMBER_FLOOR;
      expr_node->data.kind_member.sym = NULL;
      expr_node->type = TYPE_DOUBLE;
      return ERR_OK;
    }
  }

  if (strcmp(expr_node->data.kind_member.name, "length") == 0) {
    if (expr_node->data.kind_member.arg_list_count == 0 &&
        expr_node->data.kind_member.receiver->type == TYPE_STRING) {
      expr_node->data.kind_member.variant = MEMBER_LENGTH;
      expr_node->data.kind_member.sym = NULL;
      expr_node->type = TYPE_INT;
      return ERR_OK;
    }
  }

  // EXTKW
  Symbol* found_sym = NULL;  // pro nalezeny symbol
  error_code = symtable_find_ext(table, expr_node->data.kind_member.receiver->type,
                                 expr_node->data.kind_member.name, &found_sym);
  if (error_code != ERR_OK) {
    return error_code;
  }

  // kontrola poctu "()" - seznamu argumentu
  if (expr_node->data.kind_member.arg_list_count !=
      (int)found_sym->data.func.param_lists.list_count) {
    return ERR_ARGS;
  }

  // kazde "()" - seznam argumentu porovname se seznamem parametru
  for (int i = 0; i < expr_node->data.kind_member.arg_list_count; i++) {
    // kontrola poctu argumentu
    if (expr_node->data.kind_member.arg_lists[i].argument_count !=
        (int)found_sym->data.func.param_lists.lists[i].param_count) {
      return ERR_ARGS;
    }

    // analyza a typova kontrola kazdeho argumentu
    for (int j = 0; j < expr_node->data.kind_member.arg_lists[i].argument_count; j++) {
      error_code =
          expression_semantic(expr_node->data.kind_member.arg_lists[i].arguments[j], table);
      if (error_code != ERR_OK) {
        return error_code;
      }

      // parametr TYPE_ANY nebo shoda typu
      if (found_sym->data.func.param_lists.lists[i].params[j].type == TYPE_ANY ||
          expr_node->data.kind_member.arg_lists[i].arguments[j]->type ==
              found_sym->data.func.param_lists.lists[i].params[j].type) {
        continue;  // preskocime
      }

      // konverze int to double pri predani argumentu
      if (expr_node->data.kind_member.arg_lists[i].arguments[j]->type == TYPE_INT &&
          found_sym->data.func.param_lists.lists[i].params[j].type == TYPE_DOUBLE) {
        error_code = int_to_double(&expr_node->data.kind_member.arg_lists[i].arguments[j]);
        if (error_code != ERR_OK) {
          return error_code;
        }
        continue;  // preskocime
      }

      return ERR_ARGS;
    }
  }

  if (found_sym->data.func.return_type == TYPE_UNKNOWN) {
    error_code = sem_resolve_func(found_sym, table);  // zavolame analyzu
    if (error_code != ERR_OK) {
      return error_code;
    }
    if (found_sym->data.func.return_type == TYPE_UNKNOWN) {
      return ERR_TYPE;  // navratovy typ nejde odvodit
    }
  }

  expr_node->data.kind_member.variant = MEMBER_EXTENSION;
  expr_node->data.kind_member.sym = found_sym;
  expr_node->type = found_sym->data.func.return_type;
  return ERR_OK;
}

/**
 * @brief analyzes an interpolated string node
 *
 * @param[in,out] expr_node interpolated string node
 * @param[in,out] table symbol table
 * @return ERR_OK on success, ERR_TYPE on invalid part type,
 *         or an error code from part analysis
 */
static ErrorCode analyze_interp_string(ExprNode* expr_node, SymTable* table) {
  for (int i = 0; i < expr_node->data.kind_interp_string.part_count; i++) {  // kazda cast
    ErrorCode error_code = expression_semantic(expr_node->data.kind_interp_string.parts[i], table);
    if (error_code != ERR_OK) {
      return error_code;
    }

    if (expr_node->data.kind_interp_string.parts[i]->type != TYPE_INT &&
        expr_node->data.kind_interp_string.parts[i]->type != TYPE_STRING &&
        expr_node->data.kind_interp_string.parts[i]->type != TYPE_DOUBLE &&
        expr_node->data.kind_interp_string.parts[i]->type != TYPE_UNIT &&
        expr_node->data.kind_interp_string.parts[i]->type != TYPE_BOOLEAN) {
      return ERR_TYPE;
    }
  }

  expr_node->type = TYPE_STRING;
  return ERR_OK;
}

// Main expression semantic analysis function

ErrorCode expression_semantic(ExprNode* expr_node, SymTable* table) {
  if (expr_node == NULL || table == NULL) {
    return ERR_INTERNAL;
  }

  if (expr_node->kind == KIND_INT || expr_node->kind == KIND_DOUBLE ||
      expr_node->kind == KIND_INT_TO_DOUBLE || expr_node->kind == KIND_STRING ||
      expr_node->kind == KIND_UNIT ||
      expr_node->kind == KIND_BOOL) {  // explicitni literaly uz nastavene z ast
    return ERR_OK;                     // KIND_INT_TO_DOUBLE vytvari pouze semantika
  }
  if (expr_node->kind == KIND_UNARY) {
    return analyze_unary(expr_node, table);
  }
  if (expr_node->kind == KIND_BINARY) {
    return analyze_binary(expr_node, table);
  }
  if (expr_node->kind == KIND_VARIABLE) {
    return analyze_variable(expr_node, table);
  }
  if (expr_node->kind == KIND_CALL) {
    return analyze_call(expr_node, table);
  }
  if (expr_node->kind == KIND_IF) {
    return analyze_if(expr_node, table);
  }
  if (expr_node->kind == KIND_MEMBER) {
    return analyze_member(expr_node, table);
  }
  if (expr_node->kind == KIND_INTERP_STRING) {
    return analyze_interp_string(expr_node, table);
  }

  return ERR_INTERNAL;
}