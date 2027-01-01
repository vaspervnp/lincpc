// letters.h - letters that the desktop has not, as letters that it has (epub.cpp, plan item 247)
//
// Made once with Python's unicodedata: Latin letters with marks without them; the polytonic Greek of U+1F00 to U+1FFF with
// the one accent of today (0: no letter).
#ifndef DESK_LETTERS_H
#define DESK_LETTERS_H

const char l_latin[193] = "AAAAAAACEEEEIIIIDNOOOOOxOUUUUYTsaaaaaaaceeeeiiiidnooooo/ouuuuytyAaAaAaCcCcCcCcDdDdEeEeEeEeEeGgGg"
                          "GgGgHhHhIiIiIiIiIiIiJjKkkLlLlLlLlLlNnNnNnnNnOoOoOoOoRrRrRrSsSsSsSsTtTtTtUuUuUuUuUuUuWwYyYZzZzZzs";           // U+00C0 to U+017F

const char l_greek[257] =               // U+1F00 to U+1FFF: the letter's place after U+0380
    "\61\61\54\54\54\54\54\54\21\21\6\6\6\6\6\6\65\65\55\55\55\55\0\0\25\25\10\10\10\10\0\0"
    "\67\67\56\56\56\56\56\56\27\27\11\11\11\11\11\11\71\71\57\57\57\57\57\57\31\31\12\12\12\12\12\12"
    "\77\77\114\114\114\114\0\0\37\37\14\14\14\14\0\0\105\105\115\115\115\115\115\115\0\45\0\16\0\16\0\16"
    "\111\111\116\116\116\116\116\116\51\51\17\17\17\17\17\17\54\54\55\55\56\56\57\57\114\114\115\115\116\116\0\0"
    "\61\61\54\54\54\54\54\54\21\21\6\6\6\6\6\6\67\67\56\56\56\56\56\56\27\27\11\11\11\11\11\11"
    "\111\111\116\116\116\116\116\116\51\51\17\17\17\17\17\17\61\61\54\61\54\0\54\54\21\21\6\6\21\0\71\0"
    "\0\0\56\67\56\0\56\56\10\10\11\11\27\0\0\0\71\71\57\57\0\0\57\57\31\31\12\12\0\0\0\0"
    "\105\105\115\115\101\101\115\115\45\45\16\16\41\0\0\0\0\0\116\111\116\0\116\116\14\14\17\17\51\0\0\0";
#endif
