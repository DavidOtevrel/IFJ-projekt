/**
 * IFJ26
 * @file error.h
 *
 * @brief error code declarations according to language specification
 * @author David Otevřel(xotevrd00)
 */
#ifndef ERROR_H
#define ERROR_H

/*
- tyto errorkódy jsou detailně popsány v pdfku specifikace jazyka
    (stránka 18, část 6)
- při úspěchu používejte EXIT_SUCCESS ze <stdlib.h> (=> 0)
 */
typedef enum ErrorCode {
  ERR_OK = 0,         /**< success */
  ERR_LEXICAL = 1,    /**< lexikální analýza */
  ERR_SYNTAX = 2,     /**< syntaktická analýza */
  ERR_UNDEF = 3,      /**< použití nedefinované funkce/proměnné/typu */
  ERR_REDEF = 4,      /**< nepovolená redefinice funkce/proměnné/typu */
  ERR_ARGS = 5,       /**< nesprávný počet nebo typ args při volání funkce */
  ERR_TYPE = 6,       /**< chyba typové kompatibility */
  ERR_IMMUTABLE = 7,  /**< pokus o zápis do nemodifikovatelné proměnné */
  ERR_SEM_OTHER = 10, /**< ostatní sémantické chyby (např. nepovolený return) */
  ERR_RUNTIME = 40,   /**< běhové chyby, které nelze rozhodnout při překladu */
  ERR_INTERNAL = 99   /**< interní chyba neovlivněna vstupem */
} ErrorCode;

// TODO funkce pro vypsání chyby
// TODO funkce pro exit při chybě
#endif