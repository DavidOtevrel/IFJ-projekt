#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "codegen.h"
#include "symtable.h"
#include "ast.h"
#include "error.h"
#include "types.h"

// Funkce pro generování výrazů
enum {
    INT_OPERAND_SIZE = 25,   // 1 (záporné znaménko) + 19 (maximální počet číslic pro 64bitové záporné long long) + 4 (prefix int@) + 1 (ukončovací znak \0) = 25
    DOUBLE_OPERAND_SIZE = 64 // 6 (prefix float@) + 1 (záporné znaménko) + 2 (0x) + 1 (číslice před tečkou) + 1 (desetinná tečka) + 13 (hexadec. č. za tečkou) + 1 (p) + 1 (znaménko exponentu) + 4 (číslice exponentu) + 1 (\0) = 31 (+ rezerva = 64)
};


static int label_counter = 0;

static void codegen_gen_defvar(const char *var);

// Deklarace globálních proměnných pro konkatenaci řetězců
// Funkce musí být zavolaná jednou na začátku programu (aby byly proměnné dostupné při každém použití CONCAT)
void codegen_init_concat_vars(void) {
    codegen_gen_defvar("GF@concat_left");
    codegen_gen_defvar("GF@concat_right");
    codegen_gen_defvar("GF@concat_result");
}


static void codegen_gen_pushs(const char *symb) {   // static = fci mohou volat pouze funkce ze stejného .c souboru (fce nepotřebuje být v h. souboru)
    printf("PUSHS %s\n", symb);
}

static void codegen_gen_pops(const char *var) {
    printf("POPS %s\n", var);
}

static void codegen_gen_adds(void) {
    printf("ADDS\n");
}

static void codegen_gen_subs(void) {
    printf("SUBS\n");
}

static void codegen_gen_muls(void) {
    printf("MULS\n");
}

static void codegen_gen_idivs(void) {
    printf("IDIVS\n");
}

static void codegen_gen_divs(void){
    printf("DIVS\n");
}

static void codegen_gen_lts(void) {
    printf("LTS\n");
}

static void codegen_gen_gts(void) {
    printf("GTS\n");
}

static void codegen_gen_eqs(void) {
    printf("EQS\n");
}

static void codegen_gen_nots(void){
    printf("NOTS\n");
}

static void codegen_gen_int2floats(void){
    printf("INT2FLOATS\n");
}

static void codegen_gen_variable(const char *name, int id){
    printf("PUSHS LF@%s$%d\n", name, id);
}

static void codegen_gen_string(char *string) {
    printf("PUSHS string@%s\n", string);
}

static void codegen_gen_bool(bool value) {
    printf("PUSHS bool@%s\n", value ? "true" : "false");
}

static void codegen_gen_jumpifeqs(const char *label, int label_counter) { 
    printf("JUMPIFEQS %s_%d\n", label, label_counter);
}

static void codegen_gen_jump(const char *label, int label_counter) { 
    printf("JUMP %s_%d\n", label, label_counter);
}

static void codegen_gen_label(const char *label, int label_counter) { 
    printf("LABEL %s_%d\n", label, label_counter);
}

static void codegen_gen_concat(const char *var, const char *symb1, const char *symb2) {
    printf("CONCAT %s %s %s\n", var, symb1, symb2);
}

static void codegen_gen_defvar(const char *var) {
    printf("DEFVAR %s\n", var);
}

static void codegen_gen_call(const char *label) {
    printf("CALL %s\n", label);
}

static void codegen_gen_return(void) {
    printf("RETURN\n");
}

static void codegen_gen_createframe(void) {
    printf("CREATEFRAME\n");
}

static void codegen_gen_pushframe(void) {
    printf("PUSHFRAME\n");
}

static void codegen_gen_popframe(void) {
    printf("POPFRAME\n");
}

static void codegen_gen_int2strs(void) {
    printf("INT2STRS\n");
}

static void codegen_gen_float2strs(void) {
    printf("FLOAT2STRS\n");
}

// Zavolá funkci codegen_generate_expression pro všechny argumenty volané funkce zleva doprava
static void codegen_gen_call_arguments(ExprNode *node) {
    if (node->kind == KIND_CALL) {
        for (int i = 0; i < node->data.kind_call.arg_list_count; i++) {
            ArgList *list = &node->data.kind_call.arg_lists[i];

            for (int j = 0; j < list->argument_count; j++) {
                codegen_generate_expression(list->arguments[j]);
            }            
        }
    }
}


// Funkce pro generování výrazů
void codegen_generate_expression(ExprNode *node) {
    if (node == NULL) {
        return;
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
                exit(ERR_INTERNAL);
            }

            codegen_generate_expression(node->data.kind_unary.operand);
            codegen_gen_subs();
            
        } else if (op == OP_NOT) {
            codegen_generate_expression(node->data.kind_unary.operand);
            codegen_gen_nots();
        } else {
            fprintf(stderr, "Codegen error: unsupported unary operator\n");
            exit(ERR_INTERNAL);
        }        
    }

    if (node->kind == KIND_BINARY) {
        Operator op = node->data.kind_binary.op;

        if (op == OP_AND) {
            int id = ++label_counter;

            codegen_generate_expression(node->data.kind_binary.left_operand);
            codegen_gen_bool(false);
            codegen_gen_jumpifeqs("and_false", id);

            codegen_generate_expression(node->data.kind_binary.right_operand);
            codegen_gen_jump("and_end", id);

            codegen_gen_label("and_false", id);
            codegen_gen_bool(false);

            codegen_gen_label("and_end", id);

            return;
        }

        if (op == OP_OR) {
            int id = ++label_counter;

            codegen_generate_expression(node->data.kind_binary.left_operand);
            codegen_gen_bool(true);
            codegen_gen_jumpifeqs("or_true", id);

            codegen_generate_expression(node->data.kind_binary.right_operand);
            codegen_gen_jump("or_end", id);
            
            codegen_gen_label("or_true", id);
            codegen_gen_bool(true);

            codegen_gen_label("or_end", id);
            
            return;
        }

        codegen_generate_expression(node->data.kind_binary.left_operand);        
        codegen_generate_expression(node->data.kind_binary.right_operand);
    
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
                    exit(ERR_INTERNAL);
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
                    exit(ERR_INTERNAL);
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
                exit(ERR_INTERNAL);
        }        
    }

    if (node->kind == KIND_VARIABLE) {
        // LF@<name>$<unique_id>

        Symbol *sym = node->data.kind_variable.sym;

         if (sym == NULL || sym->name == NULL || sym->kind != SYM_VAR) {
            fprintf(stderr, "Codegen error: invalid variable symbol\n");
            exit(ERR_INTERNAL);
        }

        char *name = sym->name;
        int unique_id = sym->data.var.unique_id;

        codegen_gen_variable(name, unique_id);
    }

    if (node->kind == KIND_STRING) {
        // string@<string>

        char *string_ifj26 = node->data.kind_string.string_start;
        
        if (string_ifj26 == NULL) {
            fprintf(stderr, "Codegen error: invalid string\n");
            exit(ERR_INTERNAL);
        }
        
        char string_ifjcode26[strlen(string_ifj26) * 4 + 1];    // +1 kvůli \0
        int idx = 0;

        for (size_t i = 0; i < strlen(string_ifj26); i++) {
            unsigned char c = (unsigned char)string_ifj26[i];

            if (c <= 32 || c == 35 || c == 92) {
                string_ifjcode26[idx] = '\\';
                string_ifjcode26[idx + 1] = '0';
                string_ifjcode26[idx + 2] = '0' + (c - (c % 10)) / 10;
                string_ifjcode26[idx + 3] = '0' + (c % 10);
                idx += 4;
            } else {
                string_ifjcode26[idx] = c;
                idx ++;
            }            
        }
        string_ifjcode26[idx] = '\0';

        codegen_gen_string(string_ifjcode26);
    }

    if (node->kind == KIND_BOOL) {
        if (node->data.kind_bool.truth_value) {
            codegen_gen_pushs("bool@true");
        } else {
            codegen_gen_pushs("bool@false");
        }
    }

    if (node->kind == KIND_INT) {
        // např. int@5

        long long value = node->data.kind_int.value;
        char operand[INT_OPERAND_SIZE];
        snprintf(operand, sizeof(operand), "int@%lld", value);

        codegen_gen_pushs(operand);
    }

    if (node->kind == KIND_DOUBLE) {
        // např.  float@0x1.2666666666666p+0

        double value = node->data.kind_double.value;
        char operand[DOUBLE_OPERAND_SIZE];
        snprintf(operand, sizeof(operand), "float@%a", value);

        codegen_gen_pushs(operand);
    }

    if (node->kind == KIND_INT_TO_DOUBLE) {
        codegen_generate_expression(node->data.kind_int_to_double.integer);
        codegen_gen_int2floats();
    }

    if (node->kind == KIND_IF) {
        int id = ++label_counter;

        codegen_generate_expression(node->data.kind_if.condition);
        codegen_gen_bool(false);
        codegen_gen_jumpifeqs("else", id);

        codegen_generate_expression(node->data.kind_if.then_expr);
        codegen_gen_jump("end_if", id);

        codegen_gen_label("else", id);        
        codegen_generate_expression(node->data.kind_if.else_expr);
        
        codegen_gen_label("end_if", id);
    }

    if (node->kind == KIND_CALL) {
        const char *label = node->data.kind_call.sym->data.func.label;

        codegen_gen_call_arguments(node);

        codegen_gen_call(label);
    }

    if (node->kind == KIND_INTERP_STRING) {
        int count = node->data.kind_interp_string.part_count;
        ExprNode **parts = node->data.kind_interp_string.parts;

        if (count == 0) {
            codegen_gen_string("");
            return;
        }
        
        for (int i = 0; i < count; i++) {
            codegen_generate_expression(parts[i]);

            if (parts[i]->type == TYPE_INT) {
                codegen_gen_int2strs();
            } else if (parts[i]->type == TYPE_DOUBLE) {
                codegen_gen_float2strs();
            } else if (parts[i]->type == TYPE_BOOLEAN) {
                int id = ++label_counter;
                codegen_gen_bool(true);
                codegen_gen_jumpifeqs("true_value", id);

                codegen_gen_string("false");
                codegen_gen_jump("end", id);

                codegen_gen_label("true_value", id);
                codegen_gen_string("true");

                codegen_gen_label("end", id);
            } else if (parts[i]->type == TYPE_STRING) {
                // String už je řetězec, nemusí se převádět
            } else {
                fprintf(stderr, "Codegen error: unsupported interpolation type\n");
                exit(ERR_INTERNAL);
            }

            if (i > 0) {
                codegen_gen_pops("GF@concat_right");
                codegen_gen_pops("GF@concat_left");

                codegen_gen_concat("GF@concat_result", "GF@concat_left", "GF@concat_right");

                codegen_gen_pushs("GF@concat_result");
            }
        }
    }
}
