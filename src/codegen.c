/**
 * IFJ26
 * @file codegen.c
 * @brief Generates IFJcode26 instructions from the analysed abstract syntax tree.
 * @author Jana Vacková (xvackoj00)
 */

/* Comments generated with ChatGPT (GPT-6.2).
 * Prompt: "Podíváš se prosím na můj kód, ve kterém mám teď jen pár českých komentářů a předěláš je / přidáš komentáře  v angličtině stylem Javadoc jak je popsáno v README? Neměň můj kód, pouze doplň komentáře."
 */

#include "codegen.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "ast.h"
#include "error.h"
#include "symtable.h"
#include "types.h"

enum {
  INT_OPERAND_SIZE =
      25,  // Buffer for int@, sign, up to 19 digits and the terminating null byte.
  DOUBLE_OPERAND_SIZE =
      64  // Buffer for a hexadecimal floating-point operand, including prefix and spare capacity.
};

/** @brief Counter used to generate unique control-flow labels. */
static int label_counter = 0;
/** @brief Return type of the function currently being generated. */
static DataType current_return_type = TYPE_UNKNOWN;

static void codegen_gen_defvar(const char* var);
static ErrorCode codegen_generate_builtin(ExprNode* node);

/**
 * @brief Emits declarations for string concatenation temporaries.
 *
 * Call once at the beginning of the generated program.
 */
static void codegen_init_concat_vars(void) {
  codegen_gen_defvar("GF@concat_left");
  codegen_gen_defvar("GF@concat_right");
  codegen_gen_defvar("GF@concat_result");
}

/**
 * @brief Emits a declaration for the discarded expression value.
 *
 * Call once at the beginning of the generated program.
 */
static void codegen_init_discarded_expr_value(void) { codegen_gen_defvar("GF@discard"); }

/**
 * @brief Emits declarations for built-in operation temporaries.
 *
 * Call once at the beginning of the generated program.
 */
void codegen_init_builtin_vars(void) {
  codegen_gen_defvar("GF@builtin_tmp");
  codegen_gen_defvar("GF@builtin_string");
  codegen_gen_defvar("GF@builtin_index");
  codegen_gen_defvar("GF@builtin_length");
  codegen_gen_defvar("GF@builtin_start");
  codegen_gen_defvar("GF@builtin_end");
  codegen_gen_defvar("GF@builtin_result");
}

/**
 * @brief Emits a stack push instruction.
 * @param[in] symb IFJcode26 operand.
 */
static void codegen_gen_pushs(
    const char*
        symb) {
  printf("PUSHS %s\n", symb);
}

/**
 * @brief Emits a stack pop instruction.
 * @param[in] var Destination variable operand.
 */
static void codegen_gen_pops(const char* var) { printf("POPS %s\n", var); }

/**
 * @brief Emits code that adds the top two stack operands.
 */
static void codegen_gen_adds(void) { printf("ADDS\n"); }

/**
 * @brief Emits code that subtracts the top operand from the preceding operand.
 */
static void codegen_gen_subs(void) { printf("SUBS\n"); }

/**
 * @brief Emits code that multiplies the top two stack operands.
 */
static void codegen_gen_muls(void) { printf("MULS\n"); }

/**
 * @brief Emits code that performs integer division on the top two stack operands.
 */
static void codegen_gen_idivs(void) { printf("IDIVS\n"); }

/**
 * @brief Emits code that performs floating-point division on the top two stack operands.
 */
static void codegen_gen_divs(void) { printf("DIVS\n"); }

/**
 * @brief Emits code that compares the preceding stack operand with the top operand for less-than.
 */
static void codegen_gen_lts(void) { printf("LTS\n"); }

/**
 * @brief Emits code that compares the preceding stack operand with the top operand for greater-than.
 */
static void codegen_gen_gts(void) { printf("GTS\n"); }

/**
 * @brief Emits code that compares the top two stack operands for equality.
 */
static void codegen_gen_eqs(void) { printf("EQS\n"); }

/**
 * @brief Emits code that negates the Boolean value on top of the stack.
 */
static void codegen_gen_nots(void) { printf("NOTS\n"); }

/**
 * @brief Emits code that converts the top integer operand to a floating-point value.
 */
static void codegen_gen_int2floats(void) { printf("INT2FLOATS\n"); }

/**
 * @brief Emits code that converts the top floating-point operand to an integer.
 */
static void codegen_gen_float2ints(void) { printf("FLOAT2INTS\n"); }

/**
 * @brief Allocates a unique local-frame variable operand.
 * @param[in] name Source variable name.
 * @param[in] id Unique variable identifier.
 * @return Allocated operand string, or NULL on failure. The caller must free it.
 */
static char* codegen_get_var_name(const char* name, int id) {
  int length = snprintf(NULL, 0, "LF@%s$%d", name, id);  // Calculate the required string length.
  if (length < 0) {
    fprintf(stderr, "Codegen error: failed to calculate variable name length\n");
    return NULL;
  }

  char* var = malloc((size_t)length + 1);  // Include space for the terminating null byte.
  if (var == NULL) {
    fprintf(stderr, "Codegen error: failed to allocate memory for variable name\n");
    return NULL;
  }

  snprintf(var, (size_t)length + 1, "LF@%s$%d", name,
           id);  // Write the formatted name into the allocated buffer.
  return var;
}

/**
 * @brief Emits a push of a local variable value.
 * @param[in] name Source variable name.
 * @param[in] id Unique variable identifier.
 * @return ERR_OK on success, or an error code on failure.
 */
static ErrorCode codegen_gen_variable(const char* name, int id) {
  char* var = codegen_get_var_name(name, id);

  if (var == NULL) {
    return ERR_INTERNAL;
  }

  codegen_gen_pushs(var);
  free(var);
  return ERR_OK;
}

/**
 * @brief Emits a push of a string operand.
 * @param[in] string String content already suitable for IFJcode26.
 */
static void codegen_gen_string(const char* string) { printf("PUSHS string@%s\n", string); }

/**
 * @brief Emits a push of a Boolean literal.
 * @param[in] value Boolean value to push.
 */
static void codegen_gen_bool(bool value) { printf("PUSHS bool@%s\n", value ? "true" : "false"); }

/**
 * @brief Emits a conditional jump comparing two stack operands.
 * @param[in] label Base label name.
 * @param[in] label_counter Unique label suffix.
 */
static void codegen_gen_jumpifeqs(const char* label, int label_counter) {
  printf("JUMPIFEQS %s_%d\n", label, label_counter);
}

/**
 * @brief Emits an unconditional jump.
 * @param[in] label Base label name.
 * @param[in] label_counter Unique label suffix.
 */
static void codegen_gen_jump(const char* label, int label_counter) {
  printf("JUMP %s_%d\n", label, label_counter);
}

/**
 * @brief Emits a uniquely suffixed label.
 * @param[in] label Base label name.
 * @param[in] label_counter Unique label suffix.
 */
static void codegen_gen_label(const char* label, int label_counter) {
  printf("LABEL %s_%d\n", label, label_counter);
}

/**
 * @brief Emits a string concatenation instruction.
 * @param[in] var Destination variable operand.
 * @param[in] symb1 Left string operand.
 * @param[in] symb2 Right string operand.
 */
static void codegen_gen_concat(const char* var, const char* symb1, const char* symb2) {
  printf("CONCAT %s %s %s\n", var, symb1, symb2);
}

/**
 * @brief Emits a variable declaration.
 * @param[in] var Destination variable operand.
 */
static void codegen_gen_defvar(const char* var) { printf("DEFVAR %s\n", var); }

/**
 * @brief Emits a function call.
 * @param[in] label Function label.
 */
static void codegen_gen_call(const char* label) { printf("CALL %s\n", label); }

/**
 * @brief Emits a return instruction.
 */
static void codegen_gen_return(void) { printf("RETURN\n"); }

/**
 * @brief Emits an instruction to create a temporary frame.
 */
static void codegen_gen_createframe(void) { printf("CREATEFRAME\n"); }

/**
 * @brief Emits an instruction to activate the temporary frame.
 */
static void codegen_gen_pushframe(void) { printf("PUSHFRAME\n"); }

/**
 * @brief Emits an instruction to restore the preceding local frame.
 */
static void codegen_gen_popframe(void) { printf("POPFRAME\n"); }

/**
 * @brief Emits code that converts the top integer operand to a string.
 */
static void codegen_gen_int2strs(void) { printf("INT2STRS\n"); }

/**
 * @brief Emits code that converts the top floating-point operand to a string.
 */
static void codegen_gen_float2strs(void) { printf("FLOAT2STRS\n"); }

/**
 * @brief Emits a function entry label.
 * @param[in] name Function label.
 */
static void codegen_gen_function_label(const char* name) { printf("LABEL %s\n", name); }

/**
 * @brief Emits a program termination instruction.
 * @param[in] symb Target program exit code.
 */
static void codegen_gen_exit(int symb) { printf("EXIT int@%d\n", symb); }

/**
 * @brief Emits code that converts the top integer operand to a character string.
 */
static void codegen_gen_int2chars(void) { printf("INT2CHARS\n"); }

/**
 * @brief Emits a string length instruction.
 * @param[in] var Destination variable operand.
 * @param[in] symb IFJcode26 operand.
 */
static void codegen_gen_strlen(const char* var, const char* symb) {
  printf("STRLEN %s %s\n", var, symb);
}

/**
 * @brief Emits an output instruction.
 * @param[in] symb IFJcode26 operand.
 */
static void codegen_gen_write(const char* symb) { printf("WRITE %s\n", symb); }

/**
 * @brief Emits an input instruction.
 * @param[in] var Destination variable operand.
 * @param[in] type Requested IFJcode26 input type.
 */
static void codegen_gen_read(const char* var, const char* type) {
  printf("READ %s %s\n", var, type);
}

/**
 * @brief Emits a character-to-integer instruction.
 * @param[in] var Destination variable operand.
 * @param[in] string String operand.
 * @param[in] index Character index operand.
 */
static void codegen_gen_stri2int(const char* var, const char* string, const char* index) {
  printf("STRI2INT %s %s %s\n", var, string, index);
}

/**
 * @brief Emits an operand assignment.
 * @param[in] var Destination variable operand.
 * @param[in] symb IFJcode26 operand.
 */
static void codegen_gen_move(const char* var, const char* symb) {
  printf("MOVE %s %s\n", var, symb);
}

/**
 * @brief Emits a character extraction instruction.
 * @param[in] var Destination variable operand.
 * @param[in] string String operand.
 * @param[in] index Character index operand.
 */
static void codegen_gen_getchar(const char* var, const char* string, const char* index) {
  printf("GETCHAR %s %s %s\n", var, string, index);
}

/**
 * @brief Emits a non-stack addition instruction.
 * @param[in] var Destination variable operand.
 * @param[in] symb1 Left operand.
 * @param[in] symb2 Right operand.
 */
static void codegen_gen_add(const char* var, const char* symb1, const char* symb2) {
  printf("ADD %s %s %s\n", var, symb1, symb2);
}

/**
 * @brief Emits code that converts the top Boolean operand to the string true or false.
 */
static void codegen_gen_bool2strs(void) {
  int id = ++label_counter;
  codegen_gen_bool(true);
  codegen_gen_jumpifeqs("true_value", id);

  codegen_gen_string("false");
  codegen_gen_jump("end", id);

  codegen_gen_label("true_value", id);
  codegen_gen_string("true");

  codegen_gen_label("end", id);
}

/**
 * @brief Generates function arguments from left to right across all argument lists.
 * @param[in] node Function call expression.
 * @return ERR_OK on success, or an error code on failure.
 */
static ErrorCode codegen_gen_call_arguments(ExprNode* node) {
  if (node->kind == KIND_CALL) {
    for (int i = 0; i < node->data.kind_call.arg_list_count; i++) {
      ArgList* list = &node->data.kind_call.arg_lists[i];

      for (int j = 0; j < list->argument_count; j++) {
        ErrorCode err = codegen_generate_expression(list->arguments[j]);

        if (err != ERR_OK) {
          return err;
        }
      }
    }
  }

  return ERR_OK;
}

/**
 * @brief Generates explicit member arguments from left to right.
 * @param[in] node Member expression; the receiver is generated separately.
 * @return ERR_OK on success, or an error code on failure.
 */
static ErrorCode codegen_gen_member_arguments(ExprNode* node) {
  if (node->kind == KIND_MEMBER) {
    for (int i = 0; i < node->data.kind_member.arg_list_count; i++) {
      ArgList* list = &node->data.kind_member.arg_lists[i];

      for (int j = 0; j < list->argument_count; j++) {
        ErrorCode err = codegen_generate_expression(list->arguments[j]);

        if (err != ERR_OK) {
          return err;
        }
      }
    }
  }

  return ERR_OK;
}


/**
 * @brief Generates IFJcode26 for an expression and leaves its result on the stack.
 * @param[in] node Semantically analysed expression node.
 * @return ERR_OK on success, or an error code on failure.
 */
ErrorCode codegen_generate_expression(ExprNode* node) {
  ErrorCode err;
  if (node == NULL) {
    fprintf(stderr, "Codegen error: invalid expression node\n");
    return ERR_INTERNAL;
  }

  if (node->kind == KIND_UNARY) {
    Operator op = node->data.kind_unary.op;

    if (op == OP_NEG) {
      if (node->type == TYPE_INT) {
        codegen_gen_pushs("int@0");
      } else if (node->type == TYPE_DOUBLE) {
        codegen_gen_pushs("float@0x0p+0");
      } else {
        fprintf(stderr, "Codegen error: unsupported negation type\n");
        return ERR_INTERNAL;
      }

      err = codegen_generate_expression(node->data.kind_unary.operand);
      if (err != ERR_OK) {
        return err;
      }
      codegen_gen_subs();

    } else if (op == OP_NOT) {
      err = codegen_generate_expression(node->data.kind_unary.operand);
      if (err != ERR_OK) {
        return err;
      }
      codegen_gen_nots();
    } else {
      fprintf(stderr, "Codegen error: unsupported unary operator\n");
      return ERR_INTERNAL;
    }
  }

  else if (node->kind == KIND_BINARY) {
    Operator op = node->data.kind_binary.op;

    // Short-circuit evaluation skips the right operand when the result is known.
    if (op == OP_AND) {
      int id = ++label_counter;

      err = codegen_generate_expression(node->data.kind_binary.left_operand);
      if (err != ERR_OK) {
        return err;
      }
      codegen_gen_bool(false);
      codegen_gen_jumpifeqs("and_false", id);

      err = codegen_generate_expression(node->data.kind_binary.right_operand);
      if (err != ERR_OK) {
        return err;
      }
      codegen_gen_jump("and_end", id);

      codegen_gen_label("and_false", id);
      codegen_gen_bool(false);

      codegen_gen_label("and_end", id);

      return ERR_OK;
    }

    // Skip the right operand when the left operand is true.
    if (op == OP_OR) {
      int id = ++label_counter;

      err = codegen_generate_expression(node->data.kind_binary.left_operand);
      if (err != ERR_OK) {
        return err;
      }
      codegen_gen_bool(true);
      codegen_gen_jumpifeqs("or_true", id);

      err = codegen_generate_expression(node->data.kind_binary.right_operand);
      if (err != ERR_OK) {
        return err;
      }
      codegen_gen_jump("or_end", id);

      codegen_gen_label("or_true", id);
      codegen_gen_bool(true);

      codegen_gen_label("or_end", id);

      return ERR_OK;
    }

    err = codegen_generate_expression(node->data.kind_binary.left_operand);
    if (err != ERR_OK) {
        return err;
      }
    err = codegen_generate_expression(node->data.kind_binary.right_operand);
    if (err != ERR_OK) {
        return err;
      }

    switch (op) {
      case OP_ADD:
        if (node->type == TYPE_INT || node->type == TYPE_DOUBLE) {
          codegen_gen_adds();
        } else if (node->type == TYPE_STRING) {
          codegen_gen_pops("GF@concat_right");
          codegen_gen_pops("GF@concat_left");

          codegen_gen_concat("GF@concat_result", "GF@concat_left", "GF@concat_right");

          codegen_gen_pushs("GF@concat_result");
        } else {
          fprintf(stderr, "Codegen error: unsupported addition type\n");
          return ERR_INTERNAL;
        }
        break;

      case OP_SUB:
        codegen_gen_subs();
        break;

      case OP_MUL:
        codegen_gen_muls();
        break;

      case OP_DIV:
        if (node->type == TYPE_INT) {
          codegen_gen_idivs();
        } else if (node->type == TYPE_DOUBLE) {
          codegen_gen_divs();
        } else {
          fprintf(stderr, "Codegen error: unsupported division type\n");
          return ERR_INTERNAL;
        }
        break;

      case OP_LT:
        codegen_gen_lts();
        break;

      case OP_LE:
        codegen_gen_gts();
        codegen_gen_nots();
        break;

      case OP_GT:
        codegen_gen_gts();
        break;

      case OP_GE:
        codegen_gen_lts();
        codegen_gen_nots();
        break;

      case OP_EQ:
        codegen_gen_eqs();
        break;

      case OP_NE:
        codegen_gen_eqs();
        codegen_gen_nots();
        break;

      default:
        fprintf(stderr, "Codegen error: unsupported operator\n");
        return ERR_INTERNAL;
    }
  }

  else if (node->kind == KIND_VARIABLE) {
    // LF@<name>$<unique_id>

    Symbol* sym = node->data.kind_variable.sym;

    if (sym == NULL || sym->name == NULL || sym->kind != SYM_VAR) {
      fprintf(stderr, "Codegen error: invalid variable symbol\n");
      return ERR_INTERNAL;
    }

    const char* name = sym->name;
    int unique_id = sym->data.var.unique_id;

    err = codegen_gen_variable(name, unique_id);
    if (err != ERR_OK) {
      return err;
    }
  }

  else if (node->kind == KIND_STRING) {
    // string@<string>

    const char* string_ifj26 = node->data.kind_string.string_start;

    if (string_ifj26 == NULL) {
      fprintf(stderr, "Codegen error: invalid string\n");
      return ERR_INTERNAL;
    }

    printf("PUSHS string@");

    for (size_t i = 0; string_ifj26[i] != '\0'; i++) {
      unsigned char c = (unsigned char)string_ifj26[i];

      // Escape bytes 0–32, 35 and 92 using three decimal digits.
      if (c <= 32 || c == 35 || c == 92) {
        printf("\\%03u", (unsigned int)c);
      } else {
        putchar(c);
      }
    }
      putchar('\n');
  }

  else if (node->kind == KIND_BOOL) {
    if (node->data.kind_bool.truth_value) {
      codegen_gen_pushs("bool@true");
    } else {
      codegen_gen_pushs("bool@false");
    }
  }

  else if (node->kind == KIND_INT) {
    // Example: int@5

    long long value = node->data.kind_int.value;
    char operand[INT_OPERAND_SIZE];
    snprintf(operand, sizeof(operand), "int@%lld", value);

    codegen_gen_pushs(operand);
  }

  else if (node->kind == KIND_DOUBLE) {
    // Example: float@0x1.2666666666666p+0

    double value = node->data.kind_double.value;
    char operand[DOUBLE_OPERAND_SIZE];
    snprintf(operand, sizeof(operand), "float@%a", value);

    codegen_gen_pushs(operand);
  }

  else if (node->kind == KIND_INT_TO_DOUBLE) {
    err = codegen_generate_expression(node->data.kind_int_to_double.integer);
    if (err != ERR_OK) {
      return err;
    }
    codegen_gen_int2floats();
  }

  else if (node->kind == KIND_IF) {
    int id = ++label_counter;

    err = codegen_generate_expression(node->data.kind_if.condition);
    if (err != ERR_OK) {
      return err;
    }
    codegen_gen_bool(false);
    codegen_gen_jumpifeqs("else", id);

    err = codegen_generate_expression(node->data.kind_if.then_expr);
    if (err != ERR_OK) {
      return err;
    }
    codegen_gen_jump("end_if", id);

    codegen_gen_label("else", id);
    err = codegen_generate_expression(node->data.kind_if.else_expr);
    if (err != ERR_OK) {
      return err;
    }

    codegen_gen_label("end_if", id);
  }

  else if (node->kind == KIND_CALL) {
    Symbol* sym = node->data.kind_call.sym;

    if (sym == NULL || sym->kind != SYM_FUNC) {
      fprintf(stderr, "Codegen error: invalid function symbol\n");
      return ERR_INTERNAL;
    }

    BuiltinId builtin = sym->data.func.builtin;

    err = codegen_gen_call_arguments(node);
    if (err != ERR_OK) {
      return err;
    }

    if (builtin == BI_NONE) {
      const char* label = node->data.kind_call.sym->data.func.label;
      codegen_gen_call(label);

    } else {
      err = codegen_generate_builtin(node);
      if (err != ERR_OK) {
        return err;
      }
    }
  }

  else if (node->kind == KIND_MEMBER) {
    MemberVariant variant = node->data.kind_member.variant;
    Symbol* sym = node->data.kind_member.sym;

    err = codegen_generate_expression(node->data.kind_member.receiver);
    if (err != ERR_OK) {
      return err;
    }

    switch (variant) {
      case MEMBER_TOSTRING: {
        const ExprNode* arg = node->data.kind_member.receiver;

        if (arg->type == TYPE_INT) {
          codegen_gen_int2strs();
        } else if (arg->type == TYPE_DOUBLE) {
          codegen_gen_float2strs();
        } else if (arg->type == TYPE_BOOLEAN) {
          codegen_gen_bool2strs();
        } else if (arg->type == TYPE_STRING) {
          // A String already has the required type.
        } else if (arg->type == TYPE_UNIT) {
          codegen_gen_pops("GF@discard");
          codegen_gen_string("()");
        } else {
          fprintf(stderr, "Codegen error: unsupported argument type for toStr\n");
          return ERR_INTERNAL;
        }

        break;
      }

      case MEMBER_TOINT:
        codegen_gen_float2ints();
        break;

      // Truncate toward zero, then subtract one if the truncated value is greater.
      // This conversion requires the value to fit in the target integer range.
      case MEMBER_FLOOR: {
        int id = ++label_counter;
        codegen_gen_pops("GF@builtin_tmp");
        codegen_gen_pushs("GF@builtin_tmp");

        codegen_gen_float2ints();
        codegen_gen_int2floats();

        codegen_gen_pops("GF@builtin_result");
        codegen_gen_pushs("GF@builtin_result");
        codegen_gen_pushs("GF@builtin_tmp");
        codegen_gen_gts();
        codegen_gen_pushs("bool@false");
        codegen_gen_jumpifeqs("floor_end", id);

        codegen_gen_pushs("GF@builtin_result");
        codegen_gen_pushs("float@0x1p+0");
        codegen_gen_subs();

        codegen_gen_pops("GF@builtin_result");

        codegen_gen_label("floor_end", id);
        codegen_gen_pushs("GF@builtin_result");
        break;
      }

      case MEMBER_LENGTH:
        codegen_gen_pops("GF@builtin_tmp");
        codegen_gen_strlen("GF@builtin_tmp", "GF@builtin_tmp");
        codegen_gen_pushs("GF@builtin_tmp");
        break;

      case MEMBER_EXTENSION: {
        if (sym == NULL || sym->kind != SYM_FUNC || sym->data.func.label == NULL) {
          fprintf(stderr, "Codegen error: invalid extension method symbol\n");
          return ERR_INTERNAL;
        }

        err = codegen_gen_member_arguments(node);
        if (err != ERR_OK) {
          return err;
        }

        const char* label = sym->data.func.label;
        codegen_gen_call(label);

        break;
      }

      default:
        fprintf(stderr, "Codegen error: unsupported member variant\n");
        return ERR_INTERNAL;
    }
  }

  else if (node->kind == KIND_INTERP_STRING) {
    int count = node->data.kind_interp_string.part_count;
    ExprNode** parts = node->data.kind_interp_string.parts;

    if (count == 0) {
      codegen_gen_string("");
      return ERR_OK;
    }

    for (int i = 0; i < count; i++) {
      err = codegen_generate_expression(parts[i]);
      if (err != ERR_OK) {
        return err;
      }

      if (parts[i]->type == TYPE_INT) {
        codegen_gen_int2strs();
      } else if (parts[i]->type == TYPE_DOUBLE) {
        codegen_gen_float2strs();
      } else if (parts[i]->type == TYPE_BOOLEAN) {
        codegen_gen_bool2strs();
      } else if (parts[i]->type == TYPE_STRING) {
        // A String already has the required type.
      } else if (parts[i]->type == TYPE_UNIT) {
        codegen_gen_pops("GF@discard");
        codegen_gen_string("()");
      } else {
        fprintf(stderr, "Codegen error: unsupported interpolation type\n");
        return ERR_INTERNAL;
      }

      if (i > 0) {
        codegen_gen_pops("GF@concat_right");
        codegen_gen_pops("GF@concat_left");

        codegen_gen_concat("GF@concat_result", "GF@concat_left", "GF@concat_right");

        codegen_gen_pushs("GF@concat_result");
      }
    }
  }

  else if (node->kind == KIND_UNIT) {
    codegen_gen_pushs("nil@nil");
    return ERR_OK;
  }

  else {
    fprintf(stderr, "Codegen error: unsupported expression kind\n");
    return ERR_INTERNAL;
  }

  return ERR_OK;
}

/**
 * @brief Generates IFJcode26 for a statement.
 * @param[in] node Semantically analysed statement node.
 * @return ERR_OK on success, or an error code on failure.
 */
ErrorCode codegen_generate_statement(StmtNode* node) {
  ErrorCode err;
  if (node == NULL) {
    fprintf(stderr, "Codegen error: invalid statement node\n");
    return ERR_INTERNAL;
  }

  if (node->kind == STMT_VAR_DEF) {  // Store the initializer in the new variable.
    const Symbol* sym = node->data.stmt_var_def.sym;

    if (sym == NULL || sym->name == NULL || sym->kind != SYM_VAR) {
      fprintf(stderr, "Codegen error: invalid variable symbol\n");
      return ERR_INTERNAL;
    }

    char* var = codegen_get_var_name(sym->name, sym->data.var.unique_id);
    if (var == NULL) {
      return ERR_INTERNAL;
    }

    err = codegen_generate_expression(node->data.stmt_var_def.init);
    if (err != ERR_OK) {
      free(var);
      return err;
    }
    codegen_gen_pops(var);

    free(var);
  }

  else if (node->kind == STMT_ASSIGN) {  // Store the value in an existing variable.
    const Symbol* sym = node->data.stmt_assign.sym;

    if (sym == NULL || sym->name == NULL || sym->kind != SYM_VAR) {
      fprintf(stderr, "Codegen error: invalid variable symbol\n");
      return ERR_INTERNAL;
    }

    char* var = codegen_get_var_name(sym->name, sym->data.var.unique_id);
    if (var == NULL) {
      return ERR_INTERNAL;
    }

    err = codegen_generate_expression(node->data.stmt_assign.value);
    if (err != ERR_OK) {
      free(var);
      return err;
    }

    codegen_gen_pops(var);

    free(var);
  }

  else if (node->kind ==
           STMT_EXPR) {  // Evaluate the expression and discard its result.
    ExprNode* expr = node->data.stmt_expr.expr;

    err = codegen_generate_expression(expr);
    if (err != ERR_OK) {
      return err;
    }
    codegen_gen_pops("GF@discard");
  }

  else if (node->kind == STMT_RETURN) {
    ExprNode* value = node->data.stmt_return.value;

    if (value != NULL) {
      err = codegen_generate_expression(value);
      if (err != ERR_OK) {
        return err;
      }

      if (current_return_type == TYPE_UNIT && value->type != TYPE_UNIT) {
        codegen_gen_pops("GF@discard");
        codegen_gen_pushs("nil@nil");
      }
    } else {
      codegen_gen_pushs("nil@nil");
    }

    codegen_gen_popframe();
    codegen_gen_return();
  }

  else if (node->kind == STMT_IF) {
    int id = ++label_counter;

    err = codegen_generate_expression(node->data.stmt_if.condition);
    if (err != ERR_OK) {
      return err;
    }
    codegen_gen_bool(false);
    codegen_gen_jumpifeqs("else", id);

    err = codegen_generate_block(node->data.stmt_if.then_block);
    if (err != ERR_OK) {
      return err;
    }
    codegen_gen_jump("end_if", id);

    codegen_gen_label("else", id);
    err = codegen_generate_block(node->data.stmt_if.else_block);
    if (err != ERR_OK) {
      return err;
    }

    codegen_gen_label("end_if", id);
  }

  else if (node->kind == STMT_WHILE) {
    int id = ++label_counter;

    codegen_gen_label("while_start", id);

    err = codegen_generate_expression(node->data.stmt_while.condition);
    if (err != ERR_OK) {
      return err;
    }
    codegen_gen_bool(false);
    codegen_gen_jumpifeqs("while_end", id);

    err = codegen_generate_block(node->data.stmt_while.body);
    if (err != ERR_OK) {
      return err;
    }
    codegen_gen_jump("while_start", id);

    codegen_gen_label("while_end", id);
  }

  else {
    fprintf(stderr, "Codegen error: unsupported statement kind\n");
    return ERR_INTERNAL;
  }

  return ERR_OK;
}

/**
 * @brief Generates statements in a block in source order.
 * @param[in] block Block to generate, or NULL for an absent block.
 * @return ERR_OK on success, or an error code on failure.
 */
ErrorCode codegen_generate_block(Block* block) {
  if (block == NULL) {
    return ERR_OK;
  }

  for (int i = 0; i < block->statement_count; i++) {
    ErrorCode err = codegen_generate_statement(block->statements[i]);
    if (err != ERR_OK) {
      return err;
    }
  }

  return ERR_OK;
}

/**
 * @brief Generates a function label, frame, parameters, body and return.
 * @param[in] func Semantically analysed function definition.
 * @return ERR_OK on success, or an error code on failure.
 */
ErrorCode codegen_generate_function(FuncDef* func) {
  ErrorCode err;
  if (func == NULL || func->sym == NULL || func->sym->kind != SYM_FUNC) {
    fprintf(stderr, "Codegen error: invalid function symbol\n");
    return ERR_INTERNAL;
  }

  FuncData func_data = func->sym->data.func;
  const char* label = func_data.label;

  // Emit the function label.
  codegen_gen_function_label(label);

  // Create and activate the function frame.
  codegen_gen_createframe();
  codegen_gen_pushframe();

  // Declare all local variables.
  for (size_t i = 0; i < func_data.local_count; i++) {
    Symbol* local = func_data.locals[i];
    const char* name = local->name;
    int id = local->data.var.unique_id;

    char* var = codegen_get_var_name(name, id);
    if (var == NULL) {
      return ERR_INTERNAL;
    }
    codegen_gen_defvar(var);
    free(var);
  }

  // Pop parameters in reverse order.
  for (size_t i = func_data.local_count; i > 0; i--) {
    Symbol* local = func_data.locals[i - 1];

    if (local->data.var.is_param) {
      const char* name = local->name;
      int id = local->data.var.unique_id;

      char* var = codegen_get_var_name(name, id);
      if (var == NULL) {
        return ERR_INTERNAL;
      }
      codegen_gen_pops(var);
      free(var);
    }
  }

  // Generate the function body.
  current_return_type = func_data.return_type;
  for (int i = 0; i < func->body->statement_count; i++) {
    StmtNode* stmt = func->body->statements[i];
    if (i == func->body->statement_count - 1 && stmt->kind == STMT_EXPR &&
        current_return_type !=
            TYPE_UNIT) {  // The final expression of a non-Unit function supplies its result.
      // Implicit function return.
      err = codegen_generate_expression(stmt->data.stmt_expr.expr);
      if (err != ERR_OK) {
        return err;
      }
    } else {
      err = codegen_generate_statement(stmt);
      if (err != ERR_OK) {
        return err;
      }
    }
  }

  if (current_return_type == TYPE_UNIT) {
    codegen_gen_pushs("nil@nil");
  }

  // Restore the caller frame and return.
  codegen_gen_popframe();
  codegen_gen_return();
  return ERR_OK;
}

/**
 * @brief Generates the complete IFJcode26 program to standard output.
 * @param[in] program Semantically analysed program.
 * @return ERR_OK on success, or an error code on failure.
 */
ErrorCode codegen_generate_program(Program* program) {
  if (program == NULL) {
    fprintf(stderr, "Codegen error: invalid program\n");
    return ERR_INTERNAL;
  }

  // Emit the IFJcode26 header.
  printf(".IFJcode26\n");

  // Declare global temporary variables.
  codegen_init_concat_vars();
  codegen_init_discarded_expr_value();
  codegen_init_builtin_vars();

  // Find and call the main function.
  bool main_found = false;
  for (int i = 0; i < program->function_count; i++) {
    if (program->functions[i]->is_main) {
      main_found = true;

      const char* label = program->functions[i]->sym->data.func.label;

      codegen_gen_call(label);
      break;
    }
  }

  if (!main_found) {
    fprintf(stderr, "Codegen error: missing main function\n");
    return ERR_INTERNAL;
  }

  // Discard the main result and terminate execution.
  codegen_gen_pops("GF@discard");
  codegen_gen_exit(0);

  // Emit all function definitions.
  for (int i = 0; i < program->function_count; i++) {
    ErrorCode err = codegen_generate_function(program->functions[i]);
    if (err != ERR_OK) {
      return err;
    }
  }

  return ERR_OK;
}

/**
 * @brief Emits the implementation of a built-in call with arguments already on the stack.
 * @param[in] node Semantically analysed built-in call expression.
 * @return ERR_OK on success, or an error code on failure.
 */
static ErrorCode codegen_generate_builtin(ExprNode* node) {
  BuiltinId builtin = node->data.kind_call.sym->data.func.builtin;

  switch (builtin) {
    case BI_PRINT: {
      const ExprNode* arg = node->data.kind_call.arg_lists[0].arguments[0];

      codegen_gen_pops("GF@builtin_tmp");

      if (arg->type == TYPE_UNIT) {
        codegen_gen_write("string@()");
      } else {
        codegen_gen_write("GF@builtin_tmp");
      }

      codegen_gen_pushs("nil@nil");
      break;
    }

    case BI_READLINE:
      codegen_gen_read("GF@builtin_tmp", "string");
      codegen_gen_pushs("GF@builtin_tmp");
      break;

    case BI_READINT: {
      int id = ++label_counter;
      codegen_gen_read("GF@builtin_tmp", "int");

      // Check for an invalid nil input.
      codegen_gen_pushs("GF@builtin_tmp");
      codegen_gen_pushs("nil@nil");
      codegen_gen_jumpifeqs("readint_invalid", id);

      // Check the lower bound of the signed 32-bit IFJ26 Int range.
      codegen_gen_pushs("GF@builtin_tmp");
      codegen_gen_pushs("int@-2147483648");
      codegen_gen_lts();
      codegen_gen_pushs("bool@true");
      codegen_gen_jumpifeqs("readint_invalid", id);

      // Check the upper bound of the signed 32-bit IFJ26 Int range.
      codegen_gen_pushs("GF@builtin_tmp");
      codegen_gen_pushs("int@2147483647");
      codegen_gen_gts();
      codegen_gen_pushs("bool@true");
      codegen_gen_jumpifeqs("readint_invalid", id);

      codegen_gen_pushs("GF@builtin_tmp");
      codegen_gen_jump("end", id);

      // Use zero for invalid input.
      codegen_gen_label("readint_invalid", id);
      codegen_gen_pushs("int@0");

      codegen_gen_label("end", id);
      break;
    }

    case BI_READDOUBLE: {
      int id = ++label_counter;
      codegen_gen_read("GF@builtin_tmp", "float");
      codegen_gen_pushs("GF@builtin_tmp");
      codegen_gen_pushs("nil@nil");
      codegen_gen_jumpifeqs("is_nil", id);

      codegen_gen_pushs("GF@builtin_tmp");
      codegen_gen_jump("end", id);

      codegen_gen_label("is_nil", id);
      codegen_gen_pushs("float@0x0p+0");

      codegen_gen_label("end", id);
      break;
    }

    case BI_READBOOLEAN:
      codegen_gen_read("GF@builtin_tmp", "bool");
      codegen_gen_pushs("GF@builtin_tmp");
      break;

    case BI_TOSTR: {
      const ExprNode* arg = node->data.kind_call.arg_lists[0].arguments[0];

      if (arg->type == TYPE_INT) {
        codegen_gen_int2strs();
      } else if (arg->type == TYPE_DOUBLE) {
        codegen_gen_float2strs();
      } else if (arg->type == TYPE_BOOLEAN) {
        codegen_gen_bool2strs();
      } else if (arg->type == TYPE_STRING) {
        // A String already has the required type.
      } else if (arg->type == TYPE_UNIT) {
        codegen_gen_pops("GF@discard");
        codegen_gen_string("()");
      } else {
        fprintf(stderr, "Codegen error: unsupported argument type for toStr\n");
        return ERR_INTERNAL;
      }

      break;
    }

    case BI_TOINT:
      codegen_gen_float2ints();
      break;

    case BI_STRLENGTH:
      codegen_gen_pops("GF@builtin_tmp");
      codegen_gen_strlen("GF@builtin_tmp", "GF@builtin_tmp");
      codegen_gen_pushs("GF@builtin_tmp");
      break;

    case BI_SUBSTR: {
      int id = ++label_counter;

      codegen_gen_pops("GF@builtin_end");
      codegen_gen_pops("GF@builtin_start");
      codegen_gen_pops("GF@builtin_string");

      // start < 0
      codegen_gen_pushs("GF@builtin_start");
      codegen_gen_pushs("int@0");
      codegen_gen_lts();
      codegen_gen_pushs("bool@true");
      codegen_gen_jumpifeqs("substr_invalid", id);

      // end < 0
      codegen_gen_pushs("GF@builtin_end");
      codegen_gen_pushs("int@0");
      codegen_gen_lts();
      codegen_gen_pushs("bool@true");
      codegen_gen_jumpifeqs("substr_invalid", id);

      // start > end
      codegen_gen_pushs("GF@builtin_start");
      codegen_gen_pushs("GF@builtin_end");
      codegen_gen_gts();
      codegen_gen_pushs("bool@true");
      codegen_gen_jumpifeqs("substr_invalid", id);

      // start >= strLength(value)
      codegen_gen_pushs("GF@builtin_start");
      codegen_gen_strlen("GF@builtin_length", "GF@builtin_string");
      codegen_gen_pushs("GF@builtin_length");
      codegen_gen_lts();
      codegen_gen_pushs("bool@false");
      codegen_gen_jumpifeqs("substr_invalid", id);

      // end > strLength(value)
      codegen_gen_pushs("GF@builtin_end");
      codegen_gen_pushs("GF@builtin_length");
      codegen_gen_gts();
      codegen_gen_pushs("bool@true");
      codegen_gen_jumpifeqs("substr_invalid", id);

      // Build the substring one character at a time.
      codegen_gen_move("GF@builtin_result", "string@");

      codegen_gen_label("substr_loop", id);

      codegen_gen_pushs("GF@builtin_start");
      codegen_gen_pushs("GF@builtin_end");
      codegen_gen_jumpifeqs("substr_done", id);

      codegen_gen_getchar("GF@builtin_tmp", "GF@builtin_string", "GF@builtin_start");
      codegen_gen_concat("GF@builtin_result", "GF@builtin_result", "GF@builtin_tmp");

      codegen_gen_add("GF@builtin_start", "GF@builtin_start", "int@1");

      codegen_gen_jump("substr_loop", id);

      // Terminate on invalid substring bounds.
      codegen_gen_label("substr_invalid", id);
      codegen_gen_exit(40);

      codegen_gen_label("substr_done", id);
      codegen_gen_pushs("GF@builtin_result");
      break;
    }

    case BI_ORD: {
      int id = ++label_counter;

      codegen_gen_pops("GF@builtin_index");
      codegen_gen_pops("GF@builtin_string");

      // Determine the string length.
      codegen_gen_strlen("GF@builtin_length", "GF@builtin_string");

      // Reject an empty string.
      codegen_gen_pushs("GF@builtin_length");
      codegen_gen_pushs("int@0");
      codegen_gen_jumpifeqs("ord_invalid", id);

      // Reject a negative index.
      codegen_gen_pushs("GF@builtin_index");
      codegen_gen_pushs("int@0");
      codegen_gen_lts();
      codegen_gen_pushs("bool@true");
      codegen_gen_jumpifeqs("ord_invalid", id);

      // Reject an index at or beyond the string length.
      codegen_gen_pushs("GF@builtin_index");
      codegen_gen_pushs("GF@builtin_length");
      codegen_gen_lts();
      codegen_gen_pushs("bool@false");
      codegen_gen_jumpifeqs("ord_invalid", id);

      // Push the character code at the requested index.
      codegen_gen_stri2int("GF@builtin_tmp", "GF@builtin_string", "GF@builtin_index");
      codegen_gen_pushs("GF@builtin_tmp");
      codegen_gen_jump("ord_end", id);

      // Return -1 for an invalid ord argument.
      codegen_gen_label("ord_invalid", id);
      codegen_gen_pushs("int@-1");

      codegen_gen_label("ord_end", id);
      break;
    }

    case BI_CHR:
      codegen_gen_int2chars();
      break;

    default:
      fprintf(stderr, "Codegen error: unsupported built-in function\n");
      return ERR_INTERNAL;
  }

  return ERR_OK;
}
