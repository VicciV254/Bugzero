#ifndef BUGZERO_ICG_H
#define BUGZERO_ICG_H

#include "ast.h"
#include "ir.h"

#include <stdbool.h>
#include <stddef.h>

typedef struct ICGModule {
    const Stmt *program;
    const char *source_path;
    const char *identity;
    bool is_entry;
} ICGModule;

bool icg_generate(const Stmt *program, size_t symbol_count, IRProgram *out_ir);
bool icg_generate_modules(const ICGModule *modules, size_t module_count,
                          size_t symbol_count, IRProgram *out_ir);

#endif
