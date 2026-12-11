#include <ctype.h>
#include <errno.h>
#include <limits.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAX_LINE 8192
#define MAX_TOKENS 32
#define MAX_TOKEN 1024
#define MAX_PARAMS 32
#define MAX_SYMBOLS 128
#define MAX_BLOCKS 64
#define MAX_BUTTONS 128
#define MAX_CALLBACKS 128

#include "runtime_template.inc"

typedef struct {
    char *data;
    size_t length;
    size_t capacity;
} Buffer;

typedef struct {
    char name[64];
    char value[128];
    bool is_color;
} Symbol;

typedef struct {
    char name[64];
    char c_name[64];
} LoopBinding;

typedef struct {
    char type[8];
    char variable[64];
    char previous_c_name[64];
    bool had_previous;
    bool has_else;
} Block;

typedef struct {
    char key[64];
    char value[MAX_TOKEN];
} Param;

typedef struct {
    char id[64];
    int x;
    int y;
    int width;
    int height;
    char callback[64];
} Button;

typedef struct {
    const char *path;
    int line;
    char error[512];
    Buffer body;
    Symbol symbols[MAX_SYMBOLS];
    size_t symbol_count;
    LoopBinding loops[MAX_BLOCKS];
    size_t loop_count;
    Block blocks[MAX_BLOCKS];
    size_t block_count;
    Button buttons[MAX_BUTTONS];
    size_t button_count;
    char callbacks[MAX_CALLBACKS][64];
    size_t callback_count;
    unsigned loop_counter;
} Compiler;

static void buffer_free(Buffer *buffer) {
    free(buffer->data);
    buffer->data = NULL;
    buffer->length = 0;
    buffer->capacity = 0;
}

static int buffer_append(Buffer *buffer, const char *text, size_t length) {
    if (length > SIZE_MAX - buffer->length - 1) return 0;
    size_t needed = buffer->length + length + 1;
    if (needed > buffer->capacity) {
        size_t capacity = buffer->capacity ? buffer->capacity : 1024;
        while (capacity < needed) {
            if (capacity > SIZE_MAX / 2) return 0;
            capacity *= 2;
        }
        char *data = realloc(buffer->data, capacity);
        if (!data) return 0;
        buffer->data = data;
        buffer->capacity = capacity;
    }
    memcpy(buffer->data + buffer->length, text, length);
    buffer->length += length;
    buffer->data[buffer->length] = '\0';
    return 1;
}

static int buffer_appendf(Buffer *buffer, const char *format, ...) {
    va_list args;
    va_start(args, format);
    va_list copy;
    va_copy(copy, args);
    int needed = vsnprintf(NULL, 0, format, copy);
    va_end(copy);
    if (needed < 0) {
        va_end(args);
        return 0;
    }
    char *temporary = malloc((size_t)needed + 1);
    if (!temporary) {
        va_end(args);
        return 0;
    }
    vsnprintf(temporary, (size_t)needed + 1, format, args);
    va_end(args);
    int result = buffer_append(buffer, temporary, (size_t)needed);
    free(temporary);
    return result;
}

static void set_error(Compiler *compiler, int line, const char *format, ...) {
    if (compiler->error[0]) return;
    compiler->line = line;
    va_list args;
    va_start(args, format);
    vsnprintf(compiler->error, sizeof(compiler->error), format, args);
    va_end(args);
}

static int identifier(const char *text) {
    if (!text[0] || !(isalpha((unsigned char)text[0]) || text[0] == '_')) return 0;
    for (size_t i = 1; text[i]; i++) {
        if (!(isalnum((unsigned char)text[i]) || text[i] == '_')) return 0;
    }
    return 1;
}

static int parse_int(const char *text, int *result) {
    if (!text[0]) return 0;
    errno = 0;
    char *end = NULL;
    long value = strtol(text, &end, 10);
    if (errno == ERANGE || *end != '\0' || value < INT_MIN || value > INT_MAX) return 0;
    *result = (int)value;
    return 1;
}

static char *trim(char *text) {
    while (isspace((unsigned char)*text)) text++;
    size_t length = strlen(text);
    while (length && isspace((unsigned char)text[length - 1])) text[--length] = '\0';
    return text;
}

static void strip_comment(char *line) {
    int quoted = 0;
    int escaped = 0;
    for (size_t i = 0; line[i] && line[i + 1]; i++) {
        char current = line[i];
        if (escaped) escaped = 0;
        else if (quoted && current == '\\') escaped = 1;
        else if (current == '"') quoted = !quoted;
        else if (!quoted && current == '/' && line[i + 1] == '/') {
            line[i] = '\0';
            return;
        }
    }
}

static int tokenize(const char *line, char tokens[MAX_TOKENS][MAX_TOKEN], size_t *count) {
    size_t token_length = 0;
    *count = 0;
    int quoted = 0;
    int escaped = 0;
    int token_started = 0;
    for (size_t i = 0; line[i]; i++) {
        char current = line[i];
        if (escaped) {
            if (current == 'n') current = '\n';
            else if (current == 't') current = '\t';
            if (*count >= MAX_TOKENS || token_length + 1 >= MAX_TOKEN) return 0;
            tokens[*count][token_length++] = current;
            escaped = 0;
        } else if (quoted && current == '\\') {
            escaped = 1;
            token_started = 1;
        } else if (current == '"') {
            quoted = !quoted;
            token_started = 1;
        } else if (isspace((unsigned char)current) && !quoted) {
            if (token_started) {
                if (*count >= MAX_TOKENS) return 0;
                tokens[*count][token_length] = '\0';
                (*count)++;
                token_length = 0;
                token_started = 0;
            }
        } else {
            if (*count >= MAX_TOKENS || token_length + 1 >= MAX_TOKEN) return 0;
            tokens[*count][token_length++] = current;
            token_started = 1;
        }
    }
    if (quoted || escaped) return 0;
    if (token_started) {
        if (*count >= MAX_TOKENS) return 0;
        tokens[*count][token_length] = '\0';
        (*count)++;
    }
    return 1;
}

static int parse_params(Compiler *compiler, char tokens[MAX_TOKENS][MAX_TOKEN], size_t token_count,
                        size_t start, Param params[MAX_PARAMS], size_t *param_count) {
    *param_count = 0;
    for (size_t i = start; i < token_count; i++) {
        char *equals = strchr(tokens[i], '=');
        if (!equals || equals == tokens[i] || !equals[1]) {
            set_error(compiler, compiler->line, "Expected named parameter like `x=10`, got `%s`", tokens[i]);
            return 0;
        }
        if (*param_count >= MAX_PARAMS) {
            set_error(compiler, compiler->line, "Too many parameters");
            return 0;
        }
        size_t key_length = (size_t)(equals - tokens[i]);
        if (key_length >= sizeof(params[0].key)) {
            set_error(compiler, compiler->line, "Parameter name is too long");
            return 0;
        }
        for (size_t j = 0; j < *param_count; j++) {
            if (strlen(params[j].key) == key_length && strncmp(params[j].key, tokens[i], key_length) == 0) {
                set_error(compiler, compiler->line, "Duplicate parameter `%.*s`", (int)key_length, tokens[i]);
                return 0;
            }
        }
        memcpy(params[*param_count].key, tokens[i], key_length);
        params[*param_count].key[key_length] = '\0';
        snprintf(params[*param_count].value, sizeof(params[*param_count].value), "%s", equals + 1);
        (*param_count)++;
    }
    return 1;
}

static const char *param_value(const Param *params, size_t count, const char *key) {
    for (size_t i = 0; i < count; i++) if (strcmp(params[i].key, key) == 0) return params[i].value;
    return NULL;
}

static const char *required_param(Compiler *compiler, const Param *params, size_t count, const char *key) {
    const char *value = param_value(params, count, key);
    if (!value) set_error(compiler, compiler->line, "Missing required parameter `%s`", key);
    return value ? value : "";
}

static int allowed_params(Compiler *compiler, const Param *params, size_t count,
                          const char *const *allowed, size_t allowed_count) {
    for (size_t i = 0; i < count; i++) {
        int found = 0;
        for (size_t j = 0; j < allowed_count; j++) {
            if (strcmp(params[i].key, allowed[j]) == 0) {
                found = 1;
                break;
            }
        }
        if (!found) {
            set_error(compiler, compiler->line, "Unknown parameter `%s`", params[i].key);
            return 0;
        }
    }
    return 1;
}

static Symbol *find_symbol(Compiler *compiler, const char *name) {
    for (size_t i = 0; i < compiler->symbol_count; i++) {
        if (strcmp(compiler->symbols[i].name, name) == 0) return &compiler->symbols[i];
    }
    return NULL;
}

static const char *find_loop(Compiler *compiler, const char *name) {
    for (size_t i = compiler->loop_count; i > 0; i--) {
        if (strcmp(compiler->loops[i - 1].name, name) == 0) return compiler->loops[i - 1].c_name;
    }
    return NULL;
}

static int named_color(const char *name, unsigned *value) {
    static const struct {
        const char *name;
        unsigned value;
    } colors[] = {
        {"black", 0x000000}, {"white", 0xFFFFFF}, {"blue", 0x0078D4},
        {"slate", 0x1E1E1E}, {"gray", 0x2D2D2D}, {"orange", 0xFF8800},
        {"red", 0xD32F2F}, {"green", 0x4CAF50}, {"yellow", 0xFFEB3B},
        {"transparent", 0x000000}
    };
    for (size_t i = 0; i < sizeof(colors) / sizeof(colors[0]); i++) {
        if (strcmp(name, colors[i].name) == 0) {
            *value = colors[i].value;
            return 1;
        }
    }
    return 0;
}

static int parse_color(Compiler *compiler, const char *raw, unsigned *value) {
    char resolved[MAX_TOKEN];
    snprintf(resolved, sizeof(resolved), "%s", raw);
    const char *name = resolved[0] == '$' ? resolved + 1 : resolved;
    Symbol *symbol = find_symbol(compiler, name);
    if (symbol) {
        if (!symbol->is_color) {
            set_error(compiler, compiler->line, "`%s` is not a color", name);
            return 0;
        }
        snprintf(resolved, sizeof(resolved), "%s", symbol->value);
    } else if (resolved[0] == '$') {
        set_error(compiler, compiler->line, "Unknown color variable `%s`", name);
        return 0;
    }

    if (resolved[0] == '#') {
        if (strlen(resolved) != 7) goto invalid;
        for (size_t i = 1; i < 7; i++) if (!isxdigit((unsigned char)resolved[i])) goto invalid;
        *value = (unsigned)strtoul(resolved + 1, NULL, 16);
        return 1;
    }
    if (strncmp(resolved, "0x", 2) == 0 || strncmp(resolved, "0X", 2) == 0) {
        if (!resolved[2]) goto invalid;
        char *end = NULL;
        unsigned long parsed = strtoul(resolved + 2, &end, 16);
        if (*end || parsed > 0xFFFFFF) goto invalid;
        *value = (unsigned)parsed;
        return 1;
    }
    if (named_color(resolved, value)) return 1;

invalid:
    set_error(compiler, compiler->line, "Unknown color `%s`", raw);
    return 0;
}

static int color_symbol(Compiler *compiler, const char *raw, char output[16]) {
    unsigned value;
    if (!parse_color(compiler, raw, &value)) return 0;
    snprintf(output, 16, "0x%08X", value & 0xFFFFFF);
    return 1;
}

static int integer_expression(Compiler *compiler, const char *raw, char output[128]) {
    if (raw[0] == '$') {
        const char *name = raw + 1;
        const char *loop = find_loop(compiler, name);
        if (loop) {
            snprintf(output, 128, "%s", loop);
            return 1;
        }
        Symbol *symbol = find_symbol(compiler, name);
        int parsed;
        if (!symbol) {
            set_error(compiler, compiler->line, "Unknown variable `%s`", name);
            return 0;
        }
        if (symbol->is_color || !parse_int(symbol->value, &parsed)) {
            set_error(compiler, compiler->line, "`%s` is not an integer variable", name);
            return 0;
        }
        snprintf(output, 128, "%s", symbol->value);
        return 1;
    }
    int parsed;
    if (!parse_int(raw, &parsed)) {
        set_error(compiler, compiler->line, "Expected an integer or `$variable`, got `%s`", raw);
        return 0;
    }
    snprintf(output, 128, "%s", raw);
    return 1;
}

static int static_integer(Compiler *compiler, const char *raw, int *value) {
    char expression[128];
    if (!integer_expression(compiler, raw, expression)) return 0;
    if (!parse_int(expression, value)) {
        set_error(compiler, compiler->line, "This parameter must be a fixed integer");
        return 0;
    }
    return 1;
}

static int positive_integer(Compiler *compiler, const char *raw, const char *name, int *value) {
    if (!static_integer(compiler, raw, value)) return 0;
    if (*value <= 0) {
        set_error(compiler, compiler->line, "`%s` must be greater than zero", name);
        return 0;
    }
    return 1;
}

static int emit(Compiler *compiler, const char *format, ...) {
    char statement[4096];
    va_list args;
    va_start(args, format);
    int length = vsnprintf(statement, sizeof(statement), format, args);
    va_end(args);
    if (length < 0 || (size_t)length >= sizeof(statement)) {
        set_error(compiler, compiler->line, "Generated statement is too long");
        return 0;
    }
    int indentation = 4 * (int)(compiler->block_count + 1);
    if (!buffer_appendf(&compiler->body, "%*s%s\n", indentation, "", statement)) {
        set_error(compiler, compiler->line, "Out of memory while generating output");
        return 0;
    }
    return 1;
}

static int c_string(Compiler *compiler, const char *input, char output[MAX_TOKEN * 2]) {
    size_t used = 0;
    for (size_t i = 0; input[i]; i++) {
        unsigned char ch = (unsigned char)input[i];
        const char *escape = NULL;
        if (ch == '\\') escape = "\\\\";
        else if (ch == '"') escape = "\\\"";
        else if (ch == '\n') escape = "\\n";
        else if (ch == '\t') escape = "\\t";
        else if (ch < 32 || ch > 126) {
            set_error(compiler, compiler->line, "Text supports printable ASCII characters only");
            return 0;
        }
        if (escape) {
            size_t length = strlen(escape);
            if (used + length >= MAX_TOKEN * 2) goto too_long;
            memcpy(output + used, escape, length);
            used += length;
        } else {
            if (used + 1 >= MAX_TOKEN * 2) goto too_long;
            output[used++] = (char)ch;
        }
    }
    output[used] = '\0';
    return 1;

too_long:
    set_error(compiler, compiler->line, "Text is too long");
    return 0;
}

static int declare_symbol(Compiler *compiler, const char *kind, char *line) {
    char *rest = trim(line + strlen(kind));
    char *equals = strchr(rest, '=');
    if (!equals) {
        set_error(compiler, compiler->line, "Expected `%s name = value`", kind);
        return 0;
    }
    *equals = '\0';
    char *name = trim(rest);
    char *raw_value = trim(equals + 1);
    if (!identifier(name) || !raw_value[0]) {
        set_error(compiler, compiler->line, "Invalid variable declaration");
        return 0;
    }
    if (find_symbol(compiler, name) || find_loop(compiler, name)) {
        set_error(compiler, compiler->line, "Variable `%s` is already declared", name);
        return 0;
    }
    if (compiler->symbol_count >= MAX_SYMBOLS) {
        set_error(compiler, compiler->line, "Too many variables");
        return 0;
    }
    Symbol *symbol = &compiler->symbols[compiler->symbol_count];
    snprintf(symbol->name, sizeof(symbol->name), "%s", name);
    if (strcmp(kind, "color") == 0) {
        unsigned value;
        if (!parse_color(compiler, raw_value, &value)) return 0;
        snprintf(symbol->value, sizeof(symbol->value), "#%06X", value & 0xFFFFFF);
        symbol->is_color = true;
    } else if (strcmp(raw_value, "true") == 0 || strcmp(raw_value, "false") == 0) {
        snprintf(symbol->value, sizeof(symbol->value), "%d", strcmp(raw_value, "true") == 0);
        symbol->is_color = false;
    } else {
        int value;
        if (parse_int(raw_value, &value)) {
            snprintf(symbol->value, sizeof(symbol->value), "%d", value);
            symbol->is_color = false;
        } else {
            unsigned color;
            if (!parse_color(compiler, raw_value, &color)) return 0;
            snprintf(symbol->value, sizeof(symbol->value), "#%06X", color & 0xFFFFFF);
            symbol->is_color = true;
        }
    }
    compiler->symbol_count++;
    return 1;
}

static int replace_condition_variables(Compiler *compiler, const char *input, char output[1024]) {
    size_t used = 0;
    for (size_t i = 0; input[i];) {
        if (input[i] == '$') {
            size_t start = ++i;
            while (isalnum((unsigned char)input[i]) || input[i] == '_') i++;
            if (i == start) {
                set_error(compiler, compiler->line, "Invalid variable reference in condition");
                return 0;
            }
            char name[64];
            size_t name_length = i - start;
            if (name_length >= sizeof(name)) {
                set_error(compiler, compiler->line, "Variable name is too long");
                return 0;
            }
            memcpy(name, input + start, name_length);
            name[name_length] = '\0';
            const char *value = find_loop(compiler, name);
            if (!value) {
                Symbol *symbol = find_symbol(compiler, name);
                if (!symbol) {
                    set_error(compiler, compiler->line, "Unknown variable `%s`", name);
                    return 0;
                }
                value = symbol->value;
            }
            size_t value_length = strlen(value);
            if (used + value_length >= 1024) goto too_long;
            memcpy(output + used, value, value_length);
            used += value_length;
        } else {
            if (used + 1 >= 1024) goto too_long;
            output[used++] = input[i++];
        }
    }
    output[used] = '\0';
    for (size_t i = 0; output[i]; i++) {
        if (!(isalnum((unsigned char)output[i]) || isspace((unsigned char)output[i]) ||
              strchr("_()+*/%<>=!&|.-", output[i]))) {
            set_error(compiler, compiler->line, "Invalid characters in if condition");
            return 0;
        }
    }
    for (size_t i = 0; output[i];) {
        if (isalpha((unsigned char)output[i]) || output[i] == '_') {
            char word[64];
            size_t start = i;
            while (isalnum((unsigned char)output[i]) || output[i] == '_') i++;
            size_t length = i - start;
            if (length >= sizeof(word)) {
                set_error(compiler, compiler->line, "Identifier in condition is too long");
                return 0;
            }
            memcpy(word, output + start, length);
            word[length] = '\0';
            int allowed = strcmp(word, "true") == 0 || strcmp(word, "false") == 0;
            for (size_t j = 0; j < compiler->loop_count; j++) {
                if (strcmp(word, compiler->loops[j].c_name) == 0) allowed = 1;
            }
            if (!allowed) {
                set_error(compiler, compiler->line, "Unknown value `%s` in if condition", word);
                return 0;
            }
        } else {
            i++;
        }
    }
    for (size_t i = 0; output[i]; i++) {
        if (output[i] != '=') continue;
        if (output[i + 1] == '=') {
            i++;
        } else if (i > 0 && strchr("<>!", output[i - 1])) {
            continue;
        } else {
            set_error(compiler, compiler->line, "Use `==` for equality in if conditions");
            return 0;
        }
    }
    for (size_t i = 0; output[i]; i++) {
        if (strncmp(output + i, "true", 4) == 0 &&
            (i == 0 || !isalnum((unsigned char)output[i - 1])) &&
            !isalnum((unsigned char)output[i + 4])) {
            memmove(output + i + 1, output + i + 4, strlen(output + i + 4) + 1);
            output[i] = '1';
        } else if (strncmp(output + i, "false", 5) == 0 &&
                   (i == 0 || !isalnum((unsigned char)output[i - 1])) &&
                   !isalnum((unsigned char)output[i + 5])) {
            memmove(output + i + 1, output + i + 5, strlen(output + i + 5) + 1);
            output[i] = '0';
        }
    }
    return 1;

too_long:
    set_error(compiler, compiler->line, "If condition is too long");
    return 0;
}

static int open_block(Compiler *compiler, const char *type, const char *variable,
                      const char *generated, int line) {
    (void)line;
    if (compiler->block_count >= MAX_BLOCKS) {
        set_error(compiler, compiler->line, "Blocks are nested too deeply");
        return 0;
    }
    Block *block = &compiler->blocks[compiler->block_count++];
    memset(block, 0, sizeof(*block));
    snprintf(block->type, sizeof(block->type), "%s", type);
    if (variable) snprintf(block->variable, sizeof(block->variable), "%s", variable);
    if (generated) snprintf(block->previous_c_name, sizeof(block->previous_c_name), "%s", generated);
    return 1;
}

static int compile_control_line(Compiler *compiler, char *line) {
    size_t length = strlen(line);
    if (strncmp(line, "for ", 4) == 0) {
        char name[64];
        char range[64];
        int consumed = 0;
        if (sscanf(line, "for %63s in %63s {%n", name, range, &consumed) != 2 ||
            line[consumed] != '\0') {
            set_error(compiler, compiler->line, "Expected `for name in start..end {`");
            return 0;
        }
        char *dots = strstr(range, "..");
        if (!dots) {
            set_error(compiler, compiler->line, "Expected an exclusive range such as `0..10`");
            return 0;
        }
        *dots = '\0';
        int start, end;
        if (!parse_int(range, &start) || !parse_int(dots + 2, &end)) {
            set_error(compiler, compiler->line, "Loop bounds must be integers");
            return 0;
        }
        if (!identifier(name)) {
            set_error(compiler, compiler->line, "Invalid loop variable name");
            return 0;
        }
        if (find_symbol(compiler, name)) {
            set_error(compiler, compiler->line, "Loop variable shadows `%s`", name);
            return 0;
        }
        if (compiler->loop_count >= MAX_BLOCKS) {
            set_error(compiler, compiler->line, "Too many nested loop variables");
            return 0;
        }
        char generated[64];
        snprintf(generated, sizeof(generated), "__oslang_loop_%u", compiler->loop_counter++);
        if (!emit(compiler, "for (int %s = %d; %s < %d; ++%s) {", generated, start, generated, end, generated)) return 0;
        LoopBinding *binding = &compiler->loops[compiler->loop_count++];
        snprintf(binding->name, sizeof(binding->name), "%s", name);
        snprintf(binding->c_name, sizeof(binding->c_name), "%s", generated);
        if (!open_block(compiler, "for", name, generated, compiler->line)) return 0;
        return 1;
    }
    if (strncmp(line, "if ", 3) == 0) {
        if (length < 5 || line[length - 1] != '{') {
            set_error(compiler, compiler->line, "Expected `{` after if condition");
            return 0;
        }
        line[length - 1] = '\0';
        char condition[1024];
        char *expression = trim(line + 3);
        if (!expression[0]) {
            set_error(compiler, compiler->line, "If condition cannot be empty");
            return 0;
        }
        if (!replace_condition_variables(compiler, expression, condition)) return 0;
        if (!emit(compiler, "if (%s) {", condition)) return 0;
        return open_block(compiler, "if", NULL, NULL, compiler->line);
    }
    if (strcmp(line, "} else {") == 0) {
        if (!compiler->block_count || strcmp(compiler->blocks[compiler->block_count - 1].type, "if") != 0) {
            set_error(compiler, compiler->line, "`} else {` must follow an if block");
            return 0;
        }
        Block *block = &compiler->blocks[compiler->block_count - 1];
        if (block->has_else) {
            set_error(compiler, compiler->line, "An if block can only have one else");
            return 0;
        }
        block->has_else = true;
        compiler->block_count--;
        int emitted = emit(compiler, "} else {");
        compiler->block_count++;
        return emitted;
    }
    if (strcmp(line, "}") == 0) {
        if (!compiler->block_count) {
            set_error(compiler, compiler->line, "Unexpected `}`");
            return 0;
        }
        Block block = compiler->blocks[--compiler->block_count];
        if (!emit(compiler, "}")) return 0;
        if (strcmp(block.type, "for") == 0 && compiler->loop_count) compiler->loop_count--;
        return 1;
    }
    return -1;
}

static int add_callback(Compiler *compiler, const char *name) {
    for (size_t i = 0; i < compiler->callback_count; i++) {
        if (strcmp(compiler->callbacks[i], name) == 0) return 1;
    }
    if (compiler->callback_count >= MAX_CALLBACKS) {
        set_error(compiler, compiler->line, "Too many button callbacks");
        return 0;
    }
    snprintf(compiler->callbacks[compiler->callback_count++], 64, "%s", name);
    return 1;
}

static int add_button(Compiler *compiler, const char *id, int x, int y, int width, int height,
                      const char *callback) {
    for (size_t i = 0; i < compiler->button_count; i++) {
        if (strcmp(compiler->buttons[i].id, id) == 0) {
            set_error(compiler, compiler->line, "Duplicate button id `%s`", id);
            return 0;
        }
    }
    if (compiler->button_count >= MAX_BUTTONS) {
        set_error(compiler, compiler->line, "Too many buttons");
        return 0;
    }
    Button *button = &compiler->buttons[compiler->button_count++];
    snprintf(button->id, sizeof(button->id), "%s", id);
    button->x = x;
    button->y = y;
    button->width = width;
    button->height = height;
    snprintf(button->callback, sizeof(button->callback), "%s", callback ? callback : "");
    if (callback && !add_callback(compiler, callback)) return 0;
    return 1;
}

static int compile_line_command(Compiler *compiler, char tokens[MAX_TOKENS][MAX_TOKEN],
                                size_t token_count) {
    const char *command = tokens[0];
    Param params[MAX_PARAMS];
    size_t count = 0;
    static const char *const background_keys[] = {"color"};
    static const char *const pixel_keys[] = {"x", "y", "color"};
    static const char *const line_keys[] = {"x1", "y1", "x2", "y2", "color"};
    static const char *const circle_keys[] = {"x", "y", "radius", "color"};
    static const char *const panel_keys[] = {"x", "y", "width", "height", "color"};
    static const char *const window_keys[] = {"x", "y", "width", "height", "color", "frame", "title"};
    static const char *const button_keys[] = {"x", "y", "width", "height", "color", "id", "text", "on_click"};
    static const char *const progress_keys[] = {"x", "y", "width", "height", "value", "max", "color", "background"};
    static const char *const text_keys[] = {"x", "y", "value", "color", "size"};

    if (strcmp(command, "background") == 0 || strcmp(command, "taskbar") == 0) {
        const char *color = NULL;
        if (token_count == 2 && !strchr(tokens[1], '=')) color = tokens[1];
        else {
            if (!parse_params(compiler, tokens, token_count, 1, params, &count) ||
                !allowed_params(compiler, params, count, background_keys, 1)) return 0;
            color = required_param(compiler, params, count, "color");
        }
        if (!color) return 0;
        char c_color[16];
        if (strcmp(command, "taskbar") == 0 && strcmp(color, "black") == 0) color = "#101010";
        if (!color_symbol(compiler, color, c_color)) return 0;
        if (strcmp(command, "background") == 0)
            return emit(compiler, "draw_rect(0, 0, screen_width, screen_height, %s);", c_color);
        return emit(compiler, "draw_rect(0, screen_height - 40, screen_width, 40, %s);", c_color);
    }

    if (strcmp(command, "start_button") == 0) {
        if (token_count != 1) {
            set_error(compiler, compiler->line, "`start_button` takes no parameters");
            return 0;
        }
        return emit(compiler, "draw_deltakill_logo(20, screen_height - 36);");
    }

    if (!parse_params(compiler, tokens, token_count, 1, params, &count)) return 0;

    if (strcmp(command, "pixel") == 0) {
        char x[128], y[128], color[16];
        if (!allowed_params(compiler, params, count, pixel_keys, 3) ||
            !integer_expression(compiler, required_param(compiler, params, count, "x"), x) ||
            !integer_expression(compiler, required_param(compiler, params, count, "y"), y) ||
            !color_symbol(compiler, required_param(compiler, params, count, "color"), color)) return 0;
        return emit(compiler, "draw_pixel(%s, %s, %s);", x, y, color);
    }
    if (strcmp(command, "line") == 0) {
        char x1[128], y1[128], x2[128], y2[128], color[16];
        if (!allowed_params(compiler, params, count, line_keys, 5) ||
            !integer_expression(compiler, required_param(compiler, params, count, "x1"), x1) ||
            !integer_expression(compiler, required_param(compiler, params, count, "y1"), y1) ||
            !integer_expression(compiler, required_param(compiler, params, count, "x2"), x2) ||
            !integer_expression(compiler, required_param(compiler, params, count, "y2"), y2) ||
            !color_symbol(compiler, required_param(compiler, params, count, "color"), color)) return 0;
        return emit(compiler, "draw_line(%s, %s, %s, %s, %s);", x1, y1, x2, y2, color);
    }
    if (strcmp(command, "circle") == 0) {
        char x[128], y[128], color[16];
        int radius;
        if (!allowed_params(compiler, params, count, circle_keys, 4) ||
            !integer_expression(compiler, required_param(compiler, params, count, "x"), x) ||
            !integer_expression(compiler, required_param(compiler, params, count, "y"), y) ||
            !static_integer(compiler, required_param(compiler, params, count, "radius"), &radius) ||
            !color_symbol(compiler, required_param(compiler, params, count, "color"), color)) return 0;
        if (radius < 0 || radius > 1024) {
            set_error(compiler, compiler->line, "`radius` must be between 0 and 1024");
            return 0;
        }
        return emit(compiler, "draw_circle(%s, %s, %d, %s);", x, y, radius, color);
    }
    if (strcmp(command, "panel") == 0 || strcmp(command, "window") == 0) {
        int window = strcmp(command, "window") == 0;
        const char *const *keys = window ? window_keys : panel_keys;
        size_t key_count = window ? 7 : 5;
        char x[128], y[128], color[16], frame[16], title[MAX_TOKEN * 2];
        int width, height;
        if (!allowed_params(compiler, params, count, keys, key_count) ||
            !integer_expression(compiler, required_param(compiler, params, count, "x"), x) ||
            !integer_expression(compiler, required_param(compiler, params, count, "y"), y) ||
            !positive_integer(compiler, required_param(compiler, params, count, "width"), "width", &width) ||
            !positive_integer(compiler, required_param(compiler, params, count, "height"), "height", &height) ||
            !color_symbol(compiler, required_param(compiler, params, count, "color"), color)) return 0;
        if (!emit(compiler, "draw_rect(%s, %s, %d, %d, %s);", x, y, width, height, color)) return 0;
        if (window) {
            const char *raw_frame = param_value(params, count, "frame");
            if (!color_symbol(compiler, raw_frame ? raw_frame : "orange", frame)) return 0;
            if (!emit(compiler, "draw_rect(%s, %s, %d, %d, %s);", x, y, width,
                      height < 25 ? height : 25, frame)) return 0;
            const char *raw_title = param_value(params, count, "title");
            if (raw_title) {
                if (!c_string(compiler, raw_title, title)) return 0;
                if (!emit(compiler, "draw_text((%s) + 6, (%s) + 6, \"%s\", 0x00FFFFFF, 1);", x, y, title)) return 0;
            }
        }
        return 1;
    }
    if (strcmp(command, "button") == 0) {
        char x[128], y[128], color[16], text[MAX_TOKEN * 2];
        int width, height;
        if (!allowed_params(compiler, params, count, button_keys, 8) ||
            !integer_expression(compiler, required_param(compiler, params, count, "x"), x) ||
            !integer_expression(compiler, required_param(compiler, params, count, "y"), y) ||
            !positive_integer(compiler, required_param(compiler, params, count, "width"), "width", &width) ||
            !positive_integer(compiler, required_param(compiler, params, count, "height"), "height", &height) ||
            !color_symbol(compiler, required_param(compiler, params, count, "color"), color)) return 0;
        if (!emit(compiler, "draw_rect(%s, %s, %d, %d, %s);", x, y, width, height, color)) return 0;
        const char *raw_text = param_value(params, count, "text");
        if (raw_text) {
            if (!c_string(compiler, raw_text, text)) return 0;
            if (!emit(compiler, "draw_text((%s) + (%d - text_width(\"%s\", 1)) / 2, "
                      "(%s) + (%d - 7) / 2, \"%s\", 0x00FFFFFF, 1);",
                      x, width, text, y, height, text)) return 0;
        }
        const char *id = param_value(params, count, "id");
        const char *callback = param_value(params, count, "on_click");
        if (callback && !id) {
            set_error(compiler, compiler->line, "`on_click` requires a button `id`");
            return 0;
        }
        if (id) {
            int button_x, button_y;
            if (!identifier(id) || strlen(id) >= sizeof(compiler->buttons[0].id)) {
                set_error(compiler, compiler->line, "Button id must be a C-compatible identifier");
                return 0;
            }
            if (!static_integer(compiler, required_param(compiler, params, count, "x"), &button_x) ||
                !static_integer(compiler, required_param(compiler, params, count, "y"), &button_y)) return 0;
            if (callback && !identifier(callback)) {
                set_error(compiler, compiler->line, "`on_click` must be a C-compatible function name");
                return 0;
            }
            if (!add_button(compiler, id, button_x, button_y, width, height, callback)) return 0;
        }
        return 1;
    }
    if (strcmp(command, "progress_bar") == 0) {
        char x[128], y[128], color[16], background[16];
        int width, height, value, max;
        if (!allowed_params(compiler, params, count, progress_keys, 8) ||
            !integer_expression(compiler, required_param(compiler, params, count, "x"), x) ||
            !integer_expression(compiler, required_param(compiler, params, count, "y"), y) ||
            !positive_integer(compiler, required_param(compiler, params, count, "width"), "width", &width) ||
            !positive_integer(compiler, required_param(compiler, params, count, "height"), "height", &height) ||
            !static_integer(compiler, required_param(compiler, params, count, "value"), &value) ||
            !positive_integer(compiler, required_param(compiler, params, count, "max"), "max", &max) ||
            !color_symbol(compiler, required_param(compiler, params, count, "color"), color)) return 0;
        const char *raw_background = param_value(params, count, "background");
        if (!color_symbol(compiler, raw_background ? raw_background : "gray", background)) return 0;
        if (value < 0 || value > max) {
            set_error(compiler, compiler->line, "`value` must be between 0 and `max`");
            return 0;
        }
        if (!emit(compiler, "draw_rect(%s, %s, %d, %d, %s);", x, y, width, height, background)) return 0;
        return emit(compiler, "draw_rect(%s, %s, %ld, %d, %s);", x, y,
                    (long)width * value / max, height, color);
    }
    if (strcmp(command, "text") == 0) {
        char x[128], y[128], color[16], text[MAX_TOKEN * 2];
        int size = 1;
        if (!allowed_params(compiler, params, count, text_keys, 5) ||
            !integer_expression(compiler, required_param(compiler, params, count, "x"), x) ||
            !integer_expression(compiler, required_param(compiler, params, count, "y"), y) ||
            !c_string(compiler, required_param(compiler, params, count, "value"), text) ||
            !color_symbol(compiler, required_param(compiler, params, count, "color"), color)) return 0;
        const char *raw_size = param_value(params, count, "size");
        if (raw_size && !static_integer(compiler, raw_size, &size)) return 0;
        if (size <= 0 || size > 8) {
            set_error(compiler, compiler->line, "`size` must be between 1 and 8");
            return 0;
        }
        return emit(compiler, "draw_text(%s, %s, \"%s\", %s, %d);", x, y, text, color, size);
    }

    set_error(compiler, compiler->line, "Unknown command `%s`", command);
    return 0;
}

static int compile_source(Compiler *compiler, FILE *input) {
    char line[MAX_LINE];
    while (fgets(line, sizeof(line), input)) {
        compiler->line++;
        size_t length = strlen(line);
        if (length == sizeof(line) - 1 && line[length - 1] != '\n' && !feof(input)) {
            set_error(compiler, compiler->line, "Line is too long");
            return 0;
        }
        while (length && (line[length - 1] == '\n' || line[length - 1] == '\r')) line[--length] = '\0';
        strip_comment(line);
        char *content = trim(line);
        if (!content[0]) continue;

        if (strncmp(content, "let ", 4) == 0) {
            if (!declare_symbol(compiler, "let", content)) return 0;
            continue;
        }
        if (strncmp(content, "color ", 6) == 0) {
            if (!declare_symbol(compiler, "color", content)) return 0;
            continue;
        }
        if (strncmp(content, "for ", 4) == 0 || strncmp(content, "if ", 3) == 0 ||
            strcmp(content, "}") == 0 || strcmp(content, "} else {") == 0) {
            if (!compile_control_line(compiler, content)) return 0;
            continue;
        }

        char tokens[MAX_TOKENS][MAX_TOKEN];
        size_t token_count;
        if (!tokenize(content, tokens, &token_count)) {
            set_error(compiler, compiler->line, "Invalid or unterminated quoted string");
            return 0;
        }
        if (!token_count) continue;
        if (!compile_line_command(compiler, tokens, token_count) || compiler->error[0]) return 0;
    }
    if (ferror(input)) {
        set_error(compiler, compiler->line, "Could not read source file");
        return 0;
    }
    if (compiler->block_count) {
        set_error(compiler, compiler->line ? compiler->line : 1,
                  "Unclosed `%s` block", compiler->blocks[compiler->block_count - 1].type);
        return 0;
    }
    return 1;
}

static int write_output(Compiler *compiler, FILE *output) {
    if (fputs(runtime_core, output) == EOF || fputs(runtime_font, output) == EOF) return 0;
    for (size_t i = 0; i < compiler->callback_count; i++) {
        if (fprintf(output, "extern void %s(void);\n", compiler->callbacks[i]) < 0) return 0;
    }
    if (fputs("\nvoid _main(void) {\n", output) == EOF) return 0;
    if (compiler->body.data && fputs(compiler->body.data, output) == EOF) return 0;
    if (fputs("    for (;;) { __asm__(\"hlt\"); }\n}\n\n", output) == EOF) return 0;

    if (fputs("static const OslangButton oslang_buttons[] = {\n", output) == EOF) return 0;
    if (!compiler->button_count) {
        if (fputs("    {0, 0, 0, 0, 0, (OslangClickHandler)0}\n", output) == EOF) return 0;
    }
    for (size_t i = 0; i < compiler->button_count; i++) {
        Button *button = &compiler->buttons[i];
        if (fprintf(output, "    {\"%s\", %d, %d, %d, %d, %s},\n",
                    button->id, button->x, button->y, button->width, button->height,
                    button->callback[0] ? button->callback : "(OslangClickHandler)0") < 0) return 0;
    }
    if (fprintf(output,
                "};\nstatic const int oslang_button_count = %zu;\n"
                "const OslangButton *oslang_get_buttons(int *count) {\n"
                "    if (count) *count = oslang_button_count;\n"
                "    return oslang_buttons;\n"
                "}\n", compiler->button_count) < 0) return 0;
    return !ferror(output);
}

static char *default_output_path(const char *input_path) {
    const char *suffix = ".os.lang";
    size_t input_length = strlen(input_path);
    size_t suffix_length = strlen(suffix);
    size_t base_length = input_length;
    if (input_length >= suffix_length &&
        strcmp(input_path + input_length - suffix_length, suffix) == 0) {
        base_length -= suffix_length;
    }
    char *output = malloc(base_length + 3);
    if (!output) return NULL;
    memcpy(output, input_path, base_length);
    memcpy(output + base_length, ".c", 3);
    return output;
}

static void print_usage(FILE *stream) {
    fputs("Usage:\n"
          "  oslang build <file.os.lang> [-o output.c]\n"
          "  oslang check <file.os.lang>\n"
          "  oslang --version\n", stream);
}

int main(int argc, char **argv) {
    if (argc == 2 && strcmp(argv[1], "--version") == 0) {
        puts("OS-Lang compiler 2.0.0");
        return 0;
    }
    if (argc == 2 && (strcmp(argv[1], "--help") == 0 || strcmp(argv[1], "help") == 0)) {
        print_usage(stdout);
        return 0;
    }
    if (argc < 3 || (strcmp(argv[1], "build") != 0 && strcmp(argv[1], "check") != 0)) {
        print_usage(stderr);
        return 2;
    }

    int check_only = strcmp(argv[1], "check") == 0;
    const char *input_path = argv[2];
    const char *output_path = NULL;
    if (check_only && argc != 3) {
        print_usage(stderr);
        return 2;
    }
    if (!check_only) {
        if (argc == 3) {
            output_path = NULL;
        } else if (argc == 5 && strcmp(argv[3], "-o") == 0) {
            output_path = argv[4];
        } else {
            print_usage(stderr);
            return 2;
        }
    }

    Compiler compiler;
    memset(&compiler, 0, sizeof(compiler));
    compiler.path = input_path;
    FILE *input = fopen(input_path, "r");
    if (!input) {
        fprintf(stderr, "%s: error: %s\n", input_path, strerror(errno));
        return 1;
    }
    int valid = compile_source(&compiler, input);
    fclose(input);
    if (!valid) {
        fprintf(stderr, "%s:%d: error: %s\n", input_path, compiler.line, compiler.error);
        buffer_free(&compiler.body);
        return 1;
    }
    if (check_only) {
        printf("%s: syntax OK\n", input_path);
        buffer_free(&compiler.body);
        return 0;
    }

    char *allocated_output = NULL;
    if (!output_path) {
        allocated_output = default_output_path(input_path);
        output_path = allocated_output;
    }
    if (!output_path) {
        fputs("oslang: error: could not allocate output path\n", stderr);
        buffer_free(&compiler.body);
        return 1;
    }
    FILE *output = fopen(output_path, "w");
    if (!output) {
        fprintf(stderr, "%s: error: %s\n", output_path, strerror(errno));
        free(allocated_output);
        buffer_free(&compiler.body);
        return 1;
    }
    int written = write_output(&compiler, output);
    if (fclose(output) != 0) written = 0;
    if (!written) {
        fprintf(stderr, "%s: error: could not write generated C file\n", output_path);
        free(allocated_output);
        buffer_free(&compiler.body);
        return 1;
    }
    printf("%s: compiled to %s\n", input_path, output_path);
    free(allocated_output);
    buffer_free(&compiler.body);
    return 0;
}
