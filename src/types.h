/**
 * IFJ26
 * @file types.h
 *
 * @brief definitions of types shared between multiple compiler modules
 * @author David Otevřel(xotevrd00)
 */
#ifndef TYPES_H
#define TYPES_H

/** @brief all data types of IFJ26 */
typedef enum DataType {
  TYPE_UNKNOWN = 0,  // implicit types to be evaluated by semantics
  TYPE_INT,
  TYPE_DOUBLE,
  TYPE_STRING,
  TYPE_UNIT,  // = void
  TYPE_BOOLEAN,
  TYPE_ANY  // parameters of built-in functions
} DataType;

#endif