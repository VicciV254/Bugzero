#include "ir.h"
#include "value.h"

#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static char *copy_ir_text(const char *text)
{
    const size_t length = strlen(text);
    char *copy = malloc(length + 1);
    if (copy == NULL) return NULL;
    memcpy(copy, text, length + 1);
    return copy;
}

static bool append_instruction(IRInstr **instructions, size_t *count,
                               size_t *capacity, IRInstr instr)
{
    if (*count >= *capacity) {
        size_t new_capacity = *capacity == 0 ? 32 : *capacity * 2;
        if (new_capacity <= *capacity
            || new_capacity > SIZE_MAX / sizeof **instructions) {
            return false;
        }
        IRInstr *grown = realloc(*instructions,
                                 new_capacity * sizeof *grown);
        if (grown == NULL) return false;
        *instructions = grown;
        *capacity = new_capacity;
    }
    (*instructions)[(*count)++] = instr;
    return true;
}

static void free_instructions(IRInstr *instructions, size_t count)
{
    for (size_t i = 0; i < count; ++i) {
        free(instructions[i].args);
    }
    free(instructions);
}

void ir_init(IRProgram *ir, size_t symbol_count)
{
    memset(ir, 0, sizeof *ir);
    ir->sources = NULL;
    ir->source_count = 0;
    ir->source_capacity = 0;
    ir->entry_source_index = -1;
    ir->strings = NULL;
    ir->string_count = 0;
    ir->string_capacity = 0;
    ir->next_temp = 1;
    ir->next_label = 1;
    ir->source_symbol_count = symbol_count;
    ir->symbol_count = symbol_count;
    ir->global_slot_count = symbol_count;
    ir->source_symbols = NULL;
    ir->functions = NULL;
    ir->function_count = 0;
    ir->function_capacity = 0;
    ir->active_function = -1;
    ir->active_source_index = -1;
}

void ir_free(IRProgram *ir)
{
    if (ir == NULL) return;
    for (size_t i = 0; i < ir->source_count; ++i) {
        free(ir->sources[i].path);
        free(ir->sources[i].identity);
    }
    free(ir->sources);
    ir->sources = NULL;
    ir->source_count = 0;
    ir->source_capacity = 0;
    ir->entry_source_index = -1;
    free_instructions(ir->instructions, ir->count);
    ir->instructions = NULL;
    ir->count = 0;
    ir->capacity = 0;
    for (size_t i = 0; i < ir->string_count; ++i) {
        free(ir->strings[i].bytes);
    }
    free(ir->strings);
    ir->strings = NULL;
    ir->string_count = 0;
    ir->string_capacity = 0;
    for (size_t i = 0; i < ir->function_count; ++i) {
        free(ir->functions[i].params);
        free_instructions(ir->functions[i].instructions,
                          ir->functions[i].count);
    }
    free(ir->functions);
    ir->functions = NULL;
    ir->function_count = 0;
    ir->function_capacity = 0;
    ir->next_temp = 1;
    ir->next_label = 1;
    free(ir->source_symbols);
    ir->source_symbols = NULL;
    ir->source_symbol_count = 0;
    ir->symbol_count = 0;
    ir->global_slot_count = 0;
    ir->active_function = -1;
    ir->active_source_index = -1;
}

int ir_add_source(IRProgram *ir, const char *path, const char *identity,
                  bool is_entry)
{
    if (ir == NULL || path == NULL || identity == NULL) return -1;
    if (ir->source_count == ir->source_capacity) {
        size_t new_capacity = ir->source_capacity == 0
                            ? 4 : ir->source_capacity * 2;
        if (new_capacity <= ir->source_capacity
            || new_capacity > SIZE_MAX / sizeof *ir->sources) {
            return -1;
        }
        IRSource *grown = realloc(ir->sources,
                                  new_capacity * sizeof *grown);
        if (grown == NULL) return -1;
        ir->sources = grown;
        ir->source_capacity = new_capacity;
    }
    char *path_copy = copy_ir_text(path);
    char *identity_copy = copy_ir_text(identity);
    if (path_copy == NULL || identity_copy == NULL) {
        free(path_copy);
        free(identity_copy);
        return -1;
    }
    const int index = (int)ir->source_count;
    IRSource *source = &ir->sources[ir->source_count++];
    source->path = path_copy;
    source->identity = identity_copy;
    source->is_entry = is_entry;
    if (is_entry) ir->entry_source_index = index;
    return index;
}

const IRSource *ir_source_at(const IRProgram *ir, int source_index)
{
    if (ir == NULL || source_index < 0
        || (size_t)source_index >= ir->source_count) {
        return NULL;
    }
    return &ir->sources[source_index];
}

IROperand ir_const(int64_t value, bool is_bool)
{
    IROperand op;
    memset(&op, 0, sizeof op);
    op.kind = IR_OPERAND_CONST;
    op.value = value;
    op.is_bool = is_bool;
    op.slot = -1;
    return op;
}

IROperand ir_var(int slot, const char *name)
{
    IROperand op;
    memset(&op, 0, sizeof op);
    op.kind = IR_OPERAND_VAR;
    op.slot = slot;
    if (name != NULL) {
        snprintf(op.name, sizeof op.name, "%s", name);
    }
    return op;
}

IROperand ir_string(size_t string_id)
{
    IROperand op;
    memset(&op, 0, sizeof op);
    op.kind = IR_OPERAND_STRING;
    op.slot = -1;
    op.string_id = string_id;
    return op;
}

IROperand ir_new_temp(IRProgram *ir)
{
    IROperand op;
    memset(&op, 0, sizeof op);
    op.kind = IR_OPERAND_TEMP;
    op.slot = -1;
    op.temp_id = ir->next_temp++;
    return op;
}

int ir_new_label(IRProgram *ir)
{
    return ir->next_label++;
}

bool ir_intern_string(IRProgram *ir, const char *bytes, size_t length,
                      size_t *out_id)
{
    if (ir == NULL || out_id == NULL) return false;
    if (bytes == NULL && length != 0) return false;
    if (length == SIZE_MAX) return false;
    if (ir->string_count == ir->string_capacity) {
        const size_t new_capacity = ir->string_capacity == 0 ? 8 : ir->string_capacity * 2;
        if (new_capacity <= ir->string_capacity
            || new_capacity > SIZE_MAX / sizeof *ir->strings) return false;
        IRString *grown = realloc(ir->strings, new_capacity * sizeof *grown);
        if (grown == NULL) return false;
        ir->strings = grown;
        ir->string_capacity = new_capacity;
    }
    char *copy = malloc(length + 1);
    if (copy == NULL) return false;
    if (length > 0) memcpy(copy, bytes, length);
    copy[length] = '\0';
    const size_t id = ir->string_count;
    ir->strings[id].bytes = copy;
    ir->strings[id].length = length;
    ir->string_count = id + 1;
    *out_id = id;
    return true;
}

IRFunction *ir_add_function(IRProgram *ir, const char *name,
                            ValueType return_type, int end_line)
{
    if (ir == NULL || name == NULL) return NULL;
    if (ir->function_count == ir->function_capacity) {
        size_t new_capacity = ir->function_capacity == 0 ? 4 : ir->function_capacity * 2;
        if (new_capacity <= ir->function_capacity
            || new_capacity > SIZE_MAX / sizeof *ir->functions) return NULL;
        IRFunction *grown = realloc(ir->functions,
                                    new_capacity * sizeof *grown);
        if (grown == NULL) return NULL;
        ir->functions = grown;
        ir->function_capacity = new_capacity;
    }
    IRFunction *function = &ir->functions[ir->function_count++];
    memset(function, 0, sizeof *function);
    snprintf(function->name, sizeof function->name, "%s", name);
    function->source_index = -1;
    function->return_type = return_type;
    function->end_line = end_line;
    function->first_slot = -1;
    function->end_line = end_line;
    return function;
}

bool ir_function_add_param(IRFunction *function, const char *name,
                           ValueType type, bool is_array, int slot, int line)
{
    if (function == NULL || name == NULL || slot < 0) return false;
    IRParam *grown = realloc(function->params,
                             (function->param_count + 1) * sizeof *grown);
    if (grown == NULL) return false;
    function->params = grown;
    IRParam *param = &function->params[function->param_count++];
    memset(param, 0, sizeof *param);
    snprintf(param->name, sizeof param->name, "%s", name);
    param->type = type;
    param->is_array = is_array;
    param->slot = slot;
    param->line = line;
    return true;
}

bool ir_emit(IRProgram *ir, IRInstr instr)
{
    if (ir == NULL) return false;
    if (ir->active_function >= 0) {
        if ((size_t)ir->active_function >= ir->function_count) return false;
        IRFunction *function = &ir->functions[ir->active_function];
        instr.source_index = function->source_index;
        return append_instruction(&function->instructions, &function->count,
                                  &function->capacity, instr);
    }
    if (ir->active_source_index >= 0) {
        instr.source_index = ir->active_source_index;
    }
    return append_instruction(&ir->instructions, &ir->count, &ir->capacity,
                              instr);
}

static bool valid_rvalue(const IROperand *op, const IRProgram *ir)
{
    switch (op->kind) {
        case IR_OPERAND_CONST:
            return true;
        case IR_OPERAND_VAR:
            return op->slot >= 0 && (size_t)op->slot < ir->symbol_count && op->name[0] != '\0';
        case IR_OPERAND_TEMP:
            return op->temp_id >= 1 && op->temp_id < ir->next_temp;
        case IR_OPERAND_STRING:
            return ir->strings != NULL && op->string_id < ir->string_count
                   && ir->strings[op->string_id].bytes != NULL;
        case IR_OPERAND_NONE:
            return false;
    }
    return false;
}

static bool valid_lvalue(const IROperand *op, const IRProgram *ir)
{
    if (op->kind == IR_OPERAND_VAR) {
        return op->slot >= 0 && (size_t)op->slot < ir->symbol_count && op->name[0] != '\0';
    }
    if (op->kind == IR_OPERAND_TEMP) {
        return op->temp_id >= 1 && op->temp_id < ir->next_temp;
    }
    return false;
}

static bool valid_array_operand(const IROperand *op, const IRProgram *ir)
{
    return op->kind == IR_OPERAND_VAR && valid_rvalue(op, ir);
}

static bool valid_array_element_type(ValueType type)
{
    return type >= VALUE_TYPE_INT && type <= VALUE_TYPE_STRING;
}

static bool temp_operand_defined(const IROperand *op, const IRProgram *ir,
                                 const bool *defined_temps)
{
    return op->kind == IR_OPERAND_TEMP && valid_rvalue(op, ir)
           && defined_temps[op->temp_id];
}

static bool validate_stream(const IRProgram *ir, const IRInstr *instructions,
                            size_t count, int stream_id, int function_index,
                            bool *defined_temps, bool *defined_labels,
                            int *label_owner)
{
    const size_t label_slots = (size_t)(ir->next_label > 0 ? ir->next_label : 1);
    const size_t temp_slots = (size_t)(ir->next_temp > 1 ? ir->next_temp : 1);
    memset(defined_labels, 0, label_slots * sizeof *defined_labels);

    for (size_t i = 0; i < count; ++i) {
        const IRInstr *instr = &instructions[i];
        if (instr->kind != IR_LABEL) continue;
        if (instr->label < 1 || (size_t)instr->label >= label_slots) return false;
        if (defined_labels[instr->label]
            || label_owner[instr->label] != -1) return false;
        if (stream_id != 0 && label_owner[instr->label] == stream_id) return false;
        defined_labels[instr->label] = true;
        label_owner[instr->label] = stream_id;
    }

    /* Labels must be unique across the program, not only within a stream. */
    for (size_t i = 0; i < count; ++i) {
        const IRInstr *instr = &instructions[i];
        if (instr->kind != IR_LABEL) continue;
        if (instr->label < 1 || (size_t)instr->label >= label_slots) return false;
    }

    memset(defined_temps, 0, temp_slots * sizeof *defined_temps);
    for (size_t i = 0; i < count; ++i) {
        const IRInstr *instr = &instructions[i];
        if (ir->source_count > 0
            && (instr->source_index < 0
                || (size_t)instr->source_index >= ir->source_count)) {
            return false;
        }
        switch (instr->kind) {
            case IR_NOP:
                break;
            case IR_COPY:
                if (!valid_lvalue(&instr->dst, ir) || !valid_rvalue(&instr->src1, ir)
                    || (instr->src1.kind == IR_OPERAND_TEMP && !defined_temps[instr->src1.temp_id])
                    || (instr->dst.kind == IR_OPERAND_TEMP && defined_temps[instr->dst.temp_id])) {
                    return false;
                }
                if (instr->dst.kind == IR_OPERAND_TEMP) defined_temps[instr->dst.temp_id] = true;
                break;
            case IR_UNARY:
                if (!valid_lvalue(&instr->dst, ir) || !valid_rvalue(&instr->src1, ir)
                    || (instr->src1.kind == IR_OPERAND_TEMP && !defined_temps[instr->src1.temp_id])
                    || (instr->dst.kind == IR_OPERAND_TEMP && defined_temps[instr->dst.temp_id])) {
                    return false;
                }
                if (instr->dst.kind == IR_OPERAND_TEMP) defined_temps[instr->dst.temp_id] = true;
                break;
            case IR_BINARY:
                if (!valid_lvalue(&instr->dst, ir)
                    || !valid_rvalue(&instr->src1, ir)
                    || !valid_rvalue(&instr->src2, ir)
                    || (instr->src1.kind == IR_OPERAND_TEMP && !defined_temps[instr->src1.temp_id])
                    || (instr->src2.kind == IR_OPERAND_TEMP && !defined_temps[instr->src2.temp_id])
                    || (instr->dst.kind == IR_OPERAND_TEMP && defined_temps[instr->dst.temp_id])) {
                    return false;
                }
                if (instr->dst.kind == IR_OPERAND_TEMP) defined_temps[instr->dst.temp_id] = true;
                break;
            case IR_PRINT:
                if (!valid_rvalue(&instr->src1, ir)
                    || (instr->src1.kind == IR_OPERAND_TEMP && !defined_temps[instr->src1.temp_id])) return false;
                break;
            case IR_LABEL:
                break;
            case IR_JUMP:
                if (instr->label < 1 || (size_t)instr->label >= label_slots
                    || !defined_labels[instr->label]) return false;
                break;
            case IR_JUMP_IF_FALSE:
                if (!valid_rvalue(&instr->src1, ir)
                    || (instr->src1.kind == IR_OPERAND_TEMP && !defined_temps[instr->src1.temp_id])
                    || instr->label < 1 || (size_t)instr->label >= label_slots
                    || !defined_labels[instr->label]) return false;
                break;
            case IR_CALL: {
                if (instr->function_index < 0
                    || (size_t)instr->function_index >= ir->function_count) return false;
                const IRFunction *target = &ir->functions[instr->function_index];
                if (instr->arg_count != target->param_count) return false;
                if (instr->arg_count > 0 && instr->args == NULL) return false;
                const bool returns_value = target->return_type != VALUE_TYPE_VOID;
                if (!returns_value && instr->dst.kind != IR_OPERAND_NONE) return false;
                if (returns_value && instr->dst.kind != IR_OPERAND_NONE) {
                    if (!valid_lvalue(&instr->dst, ir)) return false;
                    if (instr->dst.kind == IR_OPERAND_TEMP
                        && (instr->dst.temp_id < 1 || instr->dst.temp_id >= ir->next_temp
                            || defined_temps[instr->dst.temp_id])) return false;
                }
                bool any_temp = false;
                bool all_temp = true;
                for (size_t a = 0; a < instr->arg_count; ++a) {
                    const IROperand *arg = &instr->args[a];
                    if (!valid_rvalue(arg, ir)) return false;
                    if (target->params[a].is_array) {
                        if (!valid_array_operand(arg, ir)) return false;
                        all_temp = false;
                    } else if (arg->kind == IR_OPERAND_TEMP) {
                        any_temp = true;
                        if (!defined_temps[arg->temp_id]) return false;
                    } else {
                        all_temp = false;
                    }
                }
                if (any_temp && !all_temp) return false;
                if (returns_value && instr->dst.kind == IR_OPERAND_TEMP) {
                    defined_temps[instr->dst.temp_id] = true;
                }
                break;
            }
            case IR_RETURN:
                if (function_index < 0) return false;
                if (ir->functions[function_index].return_type == VALUE_TYPE_VOID) {
                    if (instr->src1.kind != IR_OPERAND_NONE) return false;
                } else {
                    if (!valid_rvalue(&instr->src1, ir)) return false;
                    if (instr->src1.kind == IR_OPERAND_TEMP
                        && !defined_temps[instr->src1.temp_id]) return false;
                }
                break;
            case IR_ARRAY_NEW:
                if (!valid_array_operand(&instr->dst, ir)) return false;
                if (!valid_array_element_type(instr->array_element_type)) return false;
                if (instr->array_length < 1
                    || instr->array_length > BUGZERO_ARRAY_LENGTH_MAX) return false;
                if (instr->arg_count < 1 || instr->args == NULL
                    || (int64_t)instr->arg_count > instr->array_length) return false;
                for (size_t a = 0; a < instr->arg_count; ++a) {
                    if (!temp_operand_defined(&instr->args[a], ir, defined_temps)) {
                        return false;
                    }
                }
                break;
            case IR_ARRAY_GET:
                if (!valid_lvalue(&instr->dst, ir)
                    || (instr->dst.kind == IR_OPERAND_TEMP
                        && defined_temps[instr->dst.temp_id])
                    || !valid_array_operand(&instr->src1, ir)
                    || !temp_operand_defined(&instr->src2, ir, defined_temps)) {
                    return false;
                }
                if (instr->dst.kind == IR_OPERAND_TEMP) {
                    defined_temps[instr->dst.temp_id] = true;
                }
                break;
            case IR_ARRAY_SET:
                if (!valid_array_operand(&instr->dst, ir)
                    || !temp_operand_defined(&instr->src1, ir, defined_temps)
                    || !temp_operand_defined(&instr->src2, ir, defined_temps)) {
                    return false;
                }
                break;
            case IR_ARRAY_LENGTH:
                if (!valid_lvalue(&instr->dst, ir)
                    || (instr->dst.kind == IR_OPERAND_TEMP
                        && defined_temps[instr->dst.temp_id])
                    || !valid_array_operand(&instr->src1, ir)) {
                    return false;
                }
                if (instr->dst.kind == IR_OPERAND_TEMP) {
                    defined_temps[instr->dst.temp_id] = true;
                }
                break;
            case IR_BUILTIN_INPUT:
            case IR_BUILTIN_EOF:
                if (!valid_lvalue(&instr->dst, ir)
                    || (instr->dst.kind == IR_OPERAND_TEMP
                        && defined_temps[instr->dst.temp_id])) {
                    return false;
                }
                if (instr->dst.kind == IR_OPERAND_TEMP) {
                    defined_temps[instr->dst.temp_id] = true;
                }
                break;
            case IR_BUILTIN_TO_INT:
            case IR_BUILTIN_TO_STRING:
            case IR_BUILTIN_LENGTH:
                if (!valid_lvalue(&instr->dst, ir)
                    || (instr->dst.kind == IR_OPERAND_TEMP
                        && defined_temps[instr->dst.temp_id])
                    || !valid_rvalue(&instr->src1, ir)
                    || (instr->src1.kind == IR_OPERAND_TEMP
                        && !defined_temps[instr->src1.temp_id])) {
                    return false;
                }
                if (instr->dst.kind == IR_OPERAND_TEMP) {
                    defined_temps[instr->dst.temp_id] = true;
                }
                break;
        }
    }
    return true;
}

bool ir_validate(const IRProgram *ir)
{
    if (ir == NULL) return false;
    if (ir->source_count > ir->source_capacity
        || (ir->source_count > 0 && ir->sources == NULL)) return false;
    for (size_t i = 0; i < ir->source_count; ++i) {
        if (ir->sources[i].path == NULL || ir->sources[i].identity == NULL) {
            return false;
        }
    }
    if (ir->entry_source_index < -1) return false;
    if (ir->source_count > 0 && ir->entry_source_index < 0) return false;
    if (ir->entry_source_index >= 0
        && (size_t)ir->entry_source_index >= ir->source_count) return false;
    if (ir->count > ir->capacity || (ir->count > 0 && ir->instructions == NULL)
        || ir->next_temp < 1 || ir->next_label < 1) return false;
    if (ir->string_count > ir->string_capacity
        || (ir->string_count > 0 && ir->strings == NULL)) return false;
    for (size_t i = 0; i < ir->string_count; ++i) {
        if (ir->strings[i].bytes == NULL) return false;
    }
    if (ir->source_symbol_count > ir->symbol_count
        || ir->global_slot_count < ir->source_symbol_count
        || ir->global_slot_count > ir->symbol_count) return false;
    if (ir->function_count > ir->function_capacity
        || (ir->function_count > 0 && ir->functions == NULL)) return false;

    for (size_t f = 0; f < ir->function_count; ++f) {
        const IRFunction *function = &ir->functions[f];
        if (function->source_index != -1
            && (function->source_index < 0
                || (size_t)function->source_index >= ir->source_count)) {
            return false;
        }
        if (ir->source_count > 0 && function->source_index < 0) return false;
        if (function->first_slot < 0 || function->slot_count < 0
            || (size_t)function->first_slot > ir->source_symbol_count
            || (size_t)function->slot_count > ir->source_symbol_count
            || (size_t)function->first_slot + (size_t)function->slot_count
               > ir->source_symbol_count) return false;
        if (function->count > function->capacity
            || (function->count > 0 && function->instructions == NULL)) return false;
        if (function->param_count > 0 && function->params == NULL) return false;
        for (size_t p = 0; p < function->param_count; ++p) {
            const IRParam *param = &function->params[p];
            if (param->slot < function->first_slot
                || (size_t)param->slot
                   >= (size_t)function->first_slot + (size_t)function->slot_count) {
                return false;
            }
        }
        if (function->scratch_slot_count < 0) return false;
        if (function->scratch_slot_count > 0) {
            if (function->scratch_base_slot < 0
                || (size_t)function->scratch_base_slot > ir->symbol_count
                || (size_t)function->scratch_slot_count
                   > ir->symbol_count - (size_t)function->scratch_base_slot) {
                return false;
            }
        }
    }

    const size_t temp_slots = (size_t)(ir->next_temp > 1 ? ir->next_temp : 1);
    bool *defined_temps = calloc(temp_slots, sizeof *defined_temps);
    const size_t label_slots = (size_t)(ir->next_label > 0 ? ir->next_label : 1);
    bool *defined_labels = calloc(label_slots, sizeof *defined_labels);
    int *label_owner = malloc(label_slots * sizeof *label_owner);
    if (defined_temps == NULL || defined_labels == NULL || label_owner == NULL) {
        free(defined_temps);
        free(defined_labels);
        free(label_owner);
        return false;
    }
    for (size_t i = 0; i < label_slots; ++i) label_owner[i] = -1;

    bool ok = validate_stream(ir, ir->instructions, ir->count, 0, -1,
                              defined_temps, defined_labels, label_owner);
    for (size_t f = 0; ok && f < ir->function_count; ++f) {
        const IRFunction *function = &ir->functions[f];
        if (!validate_stream(ir, function->instructions, function->count,
                             (int)f + 1, (int)f, defined_temps, defined_labels,
                             label_owner)) {
            ok = false;
        }
    }

    free(label_owner);
    free(defined_labels);
    free(defined_temps);
    return ok;
}

static void print_operand(const IRProgram *ir, const IROperand *op)
{
    switch (op->kind) {
        case IR_OPERAND_CONST:
            if (op->is_bool) {
                printf("%s", op->value != 0 ? "true" : "false");
            } else {
                printf("%" PRId64, op->value);
            }
            break;
        case IR_OPERAND_VAR:
            printf("%s (slot %d)", op->name, op->slot);
            break;
        case IR_OPERAND_TEMP:
            printf("t%d", op->temp_id);
            break;
        case IR_OPERAND_STRING:
            if (ir != NULL && ir->strings != NULL && op->string_id < ir->string_count) {
                value_print_quoted_string(ir->strings[op->string_id].bytes,
                                          ir->strings[op->string_id].length);
            } else {
                printf("<invalid string>");
            }
            break;
        case IR_OPERAND_NONE:
            printf("<none>");
            break;
    }
}

static const char *array_element_type_name(ValueType type)
{
    switch (type) {
        case VALUE_TYPE_INT: return "int";
        case VALUE_TYPE_BOOL: return "bool";
        case VALUE_TYPE_STRING: return "string";
        case VALUE_TYPE_VOID: return "void";
    }
    return "invalid";
}

static const char *unary_op_str(IRUnaryOp op)
{
    return op == IR_UNARY_NEGATE ? "-" : "!";
}

static const char *binary_op_str(IRBinaryOp op)
{
    switch (op) {
        case IR_BINARY_ADD: return "+";
        case IR_BINARY_SUBTRACT: return "-";
        case IR_BINARY_MULTIPLY: return "*";
        case IR_BINARY_DIVIDE: return "/";
        case IR_BINARY_REMAINDER: return "%";
        case IR_BINARY_EQUAL: return "==";
        case IR_BINARY_NOT_EQUAL: return "!=";
        case IR_BINARY_LESS: return "<";
        case IR_BINARY_LESS_EQUAL: return "<=";
        case IR_BINARY_GREATER: return ">";
        case IR_BINARY_GREATER_EQUAL: return ">=";
        case IR_BINARY_CONCAT: return "+";
        case IR_BINARY_STRING_EQUAL: return "==";
        case IR_BINARY_STRING_NOT_EQUAL: return "!=";
    }
    return "?";
}

static void print_function_name(const IRProgram *ir,
                                const IRFunction *function)
{
    const IRSource *source = ir_source_at(ir, function->source_index);
    if (source == NULL || source->is_entry) {
        printf("%s", function->name);
    } else {
        printf("%s.%s", source->identity, function->name);
    }
}

static void dump_instruction(const IRProgram *ir, const IRInstr *instr)
{
    switch (instr->kind) {
        case IR_NOP:
            break;
        case IR_COPY:
            printf("  ");
            print_operand(ir, &instr->dst);
            printf(" = ");
            print_operand(ir, &instr->src1);
            putchar('\n');
            break;
        case IR_UNARY:
            printf("  ");
            print_operand(ir, &instr->dst);
            printf(" = %s", unary_op_str(instr->unary_op));
            print_operand(ir, &instr->src1);
            putchar('\n');
            break;
        case IR_BINARY:
            printf("  ");
            print_operand(ir, &instr->dst);
            printf(" = ");
            print_operand(ir, &instr->src1);
            printf(" %s ", binary_op_str(instr->binary_op));
            print_operand(ir, &instr->src2);
            putchar('\n');
            break;
        case IR_PRINT:
            printf("  print ");
            print_operand(ir, &instr->src1);
            putchar('\n');
            break;
        case IR_LABEL:
            printf("L%d:\n", instr->label);
            break;
        case IR_JUMP:
            printf("  goto L%d\n", instr->label);
            break;
        case IR_JUMP_IF_FALSE:
            printf("  if_false ");
            print_operand(ir, &instr->src1);
            printf(" goto L%d\n", instr->label);
            break;
        case IR_CALL: {
            printf("  ");
            if (instr->dst.kind != IR_OPERAND_NONE) {
                print_operand(ir, &instr->dst);
                printf(" = ");
            }
            printf("call ");
            if (instr->function_index >= 0
                && (size_t)instr->function_index < ir->function_count) {
                print_function_name(ir, &ir->functions[instr->function_index]);
            } else {
                printf("<invalid>");
            }
            putchar('(');
            for (size_t a = 0; a < instr->arg_count; ++a) {
                if (a > 0) printf(", ");
                print_operand(ir, &instr->args[a]);
            }
            printf(")\n");
            break;
        }
        case IR_RETURN:
            printf("  return");
            if (instr->src1.kind != IR_OPERAND_NONE) {
                putchar(' ');
                print_operand(ir, &instr->src1);
            }
            putchar('\n');
            break;
        case IR_ARRAY_NEW:
            printf("  ");
            print_operand(ir, &instr->dst);
            printf(" = array_new %s[%" PRId64 "] {",
                   array_element_type_name(instr->array_element_type),
                   instr->array_length);
            for (size_t a = 0; a < instr->arg_count; ++a) {
                if (a > 0) printf(", ");
                print_operand(ir, &instr->args[a]);
            }
            printf("}\n");
            break;
        case IR_ARRAY_GET:
            printf("  ");
            print_operand(ir, &instr->dst);
            printf(" = ");
            print_operand(ir, &instr->src1);
            printf("[");
            print_operand(ir, &instr->src2);
            printf("]\n");
            break;
        case IR_ARRAY_SET:
            printf("  ");
            print_operand(ir, &instr->dst);
            printf("[");
            print_operand(ir, &instr->src1);
            printf("] = ");
            print_operand(ir, &instr->src2);
            putchar('\n');
            break;
        case IR_ARRAY_LENGTH:
        case IR_BUILTIN_LENGTH:
            printf("  ");
            print_operand(ir, &instr->dst);
            printf(" = length(");
            print_operand(ir, &instr->src1);
            printf(")\n");
            break;
        case IR_BUILTIN_INPUT:
        case IR_BUILTIN_EOF: {
            printf("  ");
            print_operand(ir, &instr->dst);
            printf(" = %s()\n",
                   instr->kind == IR_BUILTIN_INPUT ? "input" : "eof");
            break;
        }
        case IR_BUILTIN_TO_INT:
        case IR_BUILTIN_TO_STRING:
            printf("  ");
            print_operand(ir, &instr->dst);
            printf(" = %s(",
                   instr->kind == IR_BUILTIN_TO_INT ? "to_int" : "to_string");
            print_operand(ir, &instr->src1);
            printf(")\n");
            break;
    }
}

void ir_dump(const IRProgram *ir)
{
    if (ir == NULL) return;
    for (size_t i = 0; i < ir->count; ++i) {
        dump_instruction(ir, &ir->instructions[i]);
    }
    for (size_t f = 0; f < ir->function_count; ++f) {
        const IRFunction *function = &ir->functions[f];
        printf("function ");
        print_function_name(ir, function);
        putchar('\n');
        for (size_t i = 0; i < function->count; ++i) {
            dump_instruction(ir, &function->instructions[i]);
        }
    }
}
