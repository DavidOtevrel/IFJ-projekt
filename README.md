# IFJ-projekt
Toto je jenom pro interní info a bude ve finální verzi jinak :)

Jestli toto kontroluje v historii repa nějaký zaměstnanec VUT, tak pardon za možné hlouposti páč zatím nevím co dělám :))))

# Rozdělení
| Část | Človíček |
| :--- | :--- |
| Lexer | Johana |
| Parser | Arný |
| Generátor kódu | Jana |
| Symtable, git | David |


# Tooly pro kompilaci
V makefilu se používá pár toolů, které si musíte sami stáhnout:
```bash
# debian/ubuntu
sudo apt install bear clang-tidy clang-format cppcheck
```

### bear
- vytvoří databázi compile příkazů (prakticky flagů gcc) pro každý file, kterou potřebuje clang-tidy pro svou analýzu

### clang-tidy
- kontroluje naming konvence
```bash
# tohle varování pochází z knihoven C mimo náš projekt, ignorujte to dokud nenajdu jak to vypnout :)
n warnings generated.
Suppressed n warnings (n in non-user code).
```

### clang-format
- kontroluje např. odsazení, závorkování, atd.
- pokud máte C/C++ vscode extension od microsoftu, tak se vám to bude formátovat automaticky při uložení :)
- preset google
- můžete si pohrát s nastavením tady: https://clang-format-configurator.site/

### cppcheck
- měl by na vás křičet pokud najde nějakou chybu, kterou gcc nemusí najít (hlavně logické chyby, špatná práce s pamětí, atd.)

# Styl kódu
- dá se vyčíst z .clang-tidy a mělo by vám to říct když něco nesedí
- funkce v .h pojmenujte s předponou modulu kam patří
    - např. v parser.h by se funkce měla jmenovat parser_něco_něco()


# Styl komentářů
Prosím používejte Javadoc styl komentování, je to hezu a bude se z toho přes doxygen jednodušeji dělat dokumentace
### Přehled tagů (@)
| Tag | Použití | 
| :--- | :--- |
| @file | pojmenování souboru (píše se úplně navrch) |
| @author | jméno autora souboru (může být několik) |
| @brief | popis v jedné větě |
| @param[in, out] | jméno parametru a co je zač |
| @return | popis co se vrací (normálně i při chybě) |

### Příklad
```c
/**
 * IFJ26
 * @file example.c
 * 
 * @brief this file shows you our comment style :)
 * @author David Otevřel(xotevrd00)
 * @author Claude(xclaude00)
 */

// this single-line comment wont be read by doxygen

/*
this multi-line comment wont be read by doxygen
*/

typedef struct {
   int val; /**< value the node holds */
   Node* next; /**< pointer to next node */
   Node* prev; /**< pointer to previous node */
} node_t;

/**
 * @brief divides two numbers and passes the remainder (krátkej popis v jedné větě)
 * 
 * here you can write a longer description
 * in case you need to give a more detailed explanation
 * you can make it as long as you want but pls dont yap too much :)
 * 
 * @param[in] dividend the int to divide
 * @param[in] divisor the int it gets divided by
 * @param[out] rem pointer to where the division remainder will be stored
 * 
 * @return calculated division
 */
int divide(int dividend, int divisor, int *rem) {
    if (rem != NULL) {
        *rem = dividend % divisor;
    }
    return dividend / divisor;
}
```

# Git info
- dělejte si branche!

## Popis commitů
- styl Conventional Commits
    - https://www.conventionalcommits.org/en/v1.0.0/ nebo ai