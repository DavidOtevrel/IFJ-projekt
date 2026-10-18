# IFJ-projekt
Toto je jenom pro interní info a bude ve finální verzi jinak :)

Jestli toto kontroluje v historii repa nějaký zaměstnanec VUT, tak pardon za možné hlouposti páč zatím nevím co dělám :))))

# Rozdělení
| Část | Človíček |
| :--- | :--- |
| Lexer, LL Parser | Johana |
| Parser | Arný |
| Generátor kódu | Jana |
| Symtable, sémantika příkazů, git | David |


# Tooly pro kompilaci
V makefilu se používá pár toolů, které si musíte sami stáhnout:
```bash
# debian/ubuntu
sudo apt install gcc g++ make clang-tidy clang-format cppcheck libgtest-dev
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
- pokud máte C/C++ vscode extension od microsoftu, tak se vám to může formátovat automaticky při uložení (podle nastavení)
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
| check | zkontroluje C pomocí clang-tidy a cppcheck, nic nepřepisuje |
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
| @param[in,out] | jméno parametru a co je zač |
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

typedef struct Node{
   int val; /**< value the node holds */
   node_t* next; /**< pointer to next node */
   node_t* prev; /**< pointer to previous node */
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
## 1. Základní model: Feature Branch + Squash & Merge

- **`main` je vždy funkční:** V hlavní větvi se nachází pouze kód, který se přeloží a projde testy.
- **Veškerá práce probíhá ve větvích:** Nikdo nepíše kód přímo do `main`.
- **Squash and Merge:** Při schválení a začlenění PR se všechny commity z dané větve sloučí na `main` do **jednoho jediného commitu**.
    - Frekvence/zprávy vašich lokálních commitů (např. `wip`, `fix typo`) nikoho neomezují.
    - Zásadní je **název celého Pull Requestu**, protože ten se stane trvalým záznamem v historii `main`.

## 2. Branche s krátkou životností

- Zkuste na každém čistém branchi (vytvořeného z `main`) pracovat +- 1-3 dny, než otevřete PR a merge
- Každý branch by měl implementovat **1 verifikovaný milestone**
- Váš PR by měl obsahovat testy, které tento funkční milestone ověřují

### Jak rozdělit celou feature na PRka

- Krátká životnost branchů neznamená, že byste měli celý váš modul naprogramovat za 3 dny, ale že byste si měli rozdělit vás modul na několik logických částí
- Nedělejte obrovský branch na celou vaši část compileru, ani mini branche pro individuální funkce
- rozdělte si vaši feature na logické vrstvy:

```plaintext
❌ Moc velké:
`codegen` (Obsahuje celou část generování vnitřního kódu)

❌ Moc malé:
`codegen-emit-add`, `codegen-emit-sub` (Obsahuje cca jednu funkci)

✅ Zlatý střed:
PR 1: Veřejné funkce/datatypy v .h, architektura .c
PR 2: Hlavní implementace + isolované unit testy
PR 3: Pokročilá logika / edge cases
PR 4: Integrace do zbytku compileru
```

- nemusíte to dělit přesně na tyto části a může jich být klidně trochu víc, spíš jde o princip

### Vytvoření nového branche z mainu

```bash
# 1. Pull aktuálního mainu
git checkout main
git pull origin main

# 2. Vytvoření a přepnutí na nový branch
git checkout -b your-new-branch
```

### Pojmenování branche

- Styl conventional commits (více v detailu v sekci níže)

```
Změny náležící modulu compileru:
<type>/<scope>-<popis-změn>
Obecné změny bez modulu:
<type>/<popis-změn>
```

- `<type>`: typ změny, které chcete v branchi docílit
- `<scope>`: Jaké části compileru se to týká
- `<popis-změn>`: extrémně stručně popsaná změna

Příklady:

| **Co děláš** | **Vzor názvu větve** | **Odpovídající název PR / commitu** |
| --- | --- | --- |
| **Nová funkce v modulu** | `feat/symtable-nested-scopes` | `feat(symtable): implement nested scopes` |
| **Oprava chyby v modulu** | `fix/lexer-newline-count` | `fix(lexer): correct line counter on newlines` |
| **Testy pro modul** | `test/parser-while-loops` | `test(parser): add test cases for while loops` |
| **Refaktoring kódu** | `refactor/ast-smart-pointers` | `refactor(ast): replace raw pointers with unique_ptr` |
| **Dokumentace** | `docs/update-readme` | `docs: update build instructions in README` |
| **Údržba repozitáře** | `chore/update-gitignore` | `chore: ignore build artifacts and vscode settings` |
| **Makefile / CMake** | `build/enable-warnings` | `build: enable -Wall -Wextra compiler flags` |
| **GitHub Actions / CI** | `ci/setup-testing-action` | `ci: add automated build check on PR` |

## 3. Práce ve vašem branchi

### Frekvence commitů

- Commitujte často
    - Berte to jako ctrl+s jakmile jste spokojení s jakkoliv krátkou částí kódu, abyste nikdy neztratili svoji práci
    - Pokud byste se báli, že historie vašeho branche působí “amatérsky”, mrkněte se na git commandy pro spojování/mazání commitů (čistě dobrovolné)

### Commit message

- Doporučuju dodržet i ve vašem branchi, ale je to **POVINNÉ** při pojmenování PR a squashnutého commitu který potom mergenete
- Zprávy commitů pište v následujícím formátu (Conventional Commits):

```
<type>(<scope>): <short description in imperative mood>
```

- **`<type>`**: O jaký typ změny se jedná? (Povinné)
- **`(<scope>)`**: Jaké části compileru se to týká? (Doporučené)
- **`<short description>`**: Co změna dělá (Povinné)

#### Typy změn

| **Typ** | **Kdy ho použít** | **Příklad** |
| --- | --- | --- |
| **`feat`** | Nová funkcionalita, datová struktura nebo schopnost překladače | `feat(symtable): add support for nested lexical scopes` |
| **`fix`** | Oprava chyby v existujícím kódu | `fix(lexer): correct line counter on multiline comments` |
| **`test`** | Přidání unit testů, integračních testů nebo testovacích vstupů | `test(parser): add test cases for operator precedence` |
| **`refactor`** | Úprava kódu bez změny funkčnosti a bez opravy chyb | `refactor(ast): replace raw pointers with smart pointers` |
| **`docs`** | Změny pouze v dokumentaci (README, gramatika, architektura) | `docs: document symbol table interface and usage` |
| **`build`** | Změny v sestavovacím systému nebo závislostech (`Makefile`, `CMakeLists.txt`) | `build: enable -Wall -Wextra -Werror flags` |
| **`ci`** | Změny v CI skriptech (GitHub Actions, test runner) | `ci: add automated build and test check on PRs` |
| **`chore`** | Běžná údržba, úpravy `.gitignore`, konfigurace editoru | `chore: ignore build artifacts and .vscode directory` |

#### Rozsahy pro náš compiler

- `(lexer)`
- `(parser)`
- `(ast)`
- `(symtable)`
- `(types)`
- `(semantics)`
- `(codegen)`
- `(runtime)`

Pokud se změna týká celkového projektu nebo nespadá pod konkrétní část, scope vynechte

- `docs: update build instructions for macOS`
- `build: update compiler flag to C++20`

### Udržení aktuálního mainu

- Udržujte si branch aktuální
- Každý den kdy si k tomu sednete udělejte:

```bash
# Ujistěte se, že máte vše commitnuté (git status nehlásí neuložené změny)

#1. Pull aktuálního mainu
git checkout main
git pull origin main

#2. Přepnutí do vašeho branche
git checkout your-branch

#3. Merge aktuální main -> branch
git merge main
# v terminálu na vás vyskočí nano/vim abyste napsali message,
# ale to stejné vám vyskočí i ve VScode, takže můžete napsat message tam
# (klidně nechte default) a editor v terminálu vypněte
# (:qa pro vim, něco lehkého pro nano)
```

## 4. Otevření PR

- Naše repo při merge udělá “squash” všech vašich commitů, takže všechny commity vašeho branche budou spojeny do jednoho commitu v main
- Pokud váš PR obsahuje změny ve funkcionalitě, musí obsahovat nový test
- Hned po merge váš branch lokálně smažte (na github to bude automatické)

### Jak smazat lokální větev

```bash
#1. Pull aktuálního mainu
git checkout main
git pull origin main

#2. Smazání starého branche
git branch -D your-old-branch

#3. Vyčištění lokální reference na smazané větve z GitHubu
git fetch --prune

#4. Pro další práci založte čistou novou větev z aktuálního main
git checkout -b your-new-branch
```

## 5. Shrnutí

1. Vytvořte větev z čerstvého `main` pro **jeden konkrétní milestone** (práce na 1-3 dny).
2. Na větvi si lokálně commitujte, jak potřebujete.
3. Než otevřete PR, ověřte, že projekt jde sestavit a testy prochází.
4. Pojmenujte PR podle **Conventional Commits** (např. `feat(parser): add support for if-else statements`).
5. Po schválení a kliknutí na **Squash and Merge** větev lokálně smažte a pro další úkol založte novou.