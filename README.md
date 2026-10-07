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
sudo apt install clang-tidy clang-format cppcheck
```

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

# Build
- Makefile obsahuje tyto cíle:

| Target| Funkce |
| :--- | :--- |
| build | zkompiluje C |
| format | přeformátuje C pomocí clang-format |
| check | zkontroluje C pomocí clang-tidy a cppcheck, nic nepřepisuje a jen varuje |
| build-check | build + check |
| test | build + zkompiluje C++ gtesty + spustí gtesty |
| clean | smaže vše vygenerované kompilací |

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

# Git
- dělejte pro jakoukoliv funkční část nové branche
    - s každým .c/.h by měl být i test
- pro merge vašeho branche do mainu musíte založit PR

## Basic commandy
```bash
# pull repa
git clone https://github.com/DavidOtevrel/IFJ-projekt.git

# vytvoření nového branche
git branch new-feature

# přepnutí na branch
git checkout new-feature

# vytvoření nového branche + přepnutí
git checkout -b new-feature

# commit (osobně to dělám radši přes vscode)
git add .
git commit -m "fix: fixed typo"

# push do svého branche
git push origin new-feature
```

## PR
1. po tom co uděláte push do svého branche, jděte na github a měla by na vrchu vyskočit zpráva "new-feature had recent pushes ...", klikněte na zelené "Compare and pull request"
2. ujistěte se že je správně nastavený target "main <- new-feature"
3. napište popis
4. "Create pull request"

- následně by se měly spustit testy a jestli všechny projdou, dá se mergenout
    - zatím bude třeba code review od jednoho z nás, ale jestli si budeme jisti, že testujeme správně, budete to moct udělat rovnou vy
- vždy vyberte možnost "Squash and merge"!
    - spojí to všechny vaše commity do jednoho, ať v historii mainu není bordel typu "fix: fixed typo", ale jen důležité změny
- můžete mít otevřený pull request a při každém pushi do vašeho branche se PR aktualizuje
    - pokud třeba máte feature, kterou jste už chtěli mergenout, ale neprochází testy, nemusíte při pokusech o fix dělat nový PR
    - stačí ve vašem branchi jen commit + push (testy nad PR se spustí znovu)

## Rebase vašeho branche při změnách mainu
- pokud máte rozdělaný branch a main získá nějaké změny, měli byste si je pullnout a udělat rebase vašeho branche
- rebase přepíše historii commitů vašeho branche tak, aby všechny byly nad poslední změnou mainu => celková historie repa bude víc clean
```bash
# 1. přepnutí na lokální main a pullnutí up-to-date verze
git checkout main
git pull origin main

# 2. přepnutí zpět do vašeho branche
git checkout <your-branch-name>

# 3. rebasenutí vašich commitů navrch aktuálního mainu
git rebase main

# 4. pushnutí na github (bez --force-with-lease by vás git nepustil)
git push --force-with-lease origin <your-branch-name>
```


## Popis commitů
- styl Conventional Commits
    - https://www.conventionalcommits.org/en/v1.0.0/ nebo ai