#ifndef BUGZERO_CODEGEN_H
#define BUGZERO_CODEGEN_H

#include "ir.h"
#include "vm.h"

#include <stdbool.h>
#include <stddef.h>

bool codegen_generate(const IRProgram *ir, Instruction *code, size_t max_code,
                      size_t *out_count, VMConstantPool *constants,
                      int end_line, const char *source_path);

#endif
