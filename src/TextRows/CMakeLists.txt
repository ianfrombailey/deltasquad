# ghidra text of rows above 0x240000 and small rows below it. compiled so it stays buildable; nothing links it.
add_library(TextRows STATIC TextRows.c TextRowsLow.c TextRowsRest.c TextRowsLast.c)
target_compile_options(TextRows PRIVATE -std=gnu89 -w -Wno-everything -Wno-implicit-function-declaration -Wno-int-conversion -Wno-incompatible-function-pointer-types)
