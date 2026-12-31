#include "shared.h"

/* Per-row syntax state bits carried across lines. */
enum {
    C_BLOCK_COMMENT = 1 << 0,
    PY_TRIPLE_SINGLE = 1,
    PY_TRIPLE_DOUBLE = 2,
};

/* Languages with dedicated tokenizers. */
typedef enum {
    LANG_NONE,
    LANG_C,
    LANG_PYTHON,
    LANG_SHELL,
    LANG_JSON,
} SyntaxLang;

static const char *const c_keywords[] = {
    "auto", "break", "case", "const", "continue", "default", "do",
    "else", "enum", "extern", "for", "goto", "if", "inline",
    "register", "restrict", "return", "sizeof", "static", "struct",
    "switch", "typedef", "union", "volatile", "while", "_Alignas",
    "_Alignof", "_Atomic", "_Generic", "_Noreturn", "_Static_assert",
    "_Thread_local", "alignas", "alignof", "bool", "constexpr",
    "decltype", "delete", "false", "mutable", "namespace", "new",
    "noexcept", "nullptr", "operator", "private", "protected",
    "public", "static_assert", "template", "this", "thread_local",
    "throw", "true", "try", "typeid", "typename", "using", "virtual",
    NULL,
};

static const char *const c_types[] = {
    "char", "double", "float", "int", "long", "short", "signed",
    "unsigned", "void", "_Bool", "_Complex", "_Imaginary", "size_t",
    "ssize_t", "ptrdiff_t", "int8_t", "int16_t", "int32_t", "int64_t",
    "uint8_t", "uint16_t", "uint32_t", "uint64_t", "FILE", "wchar_t",
    "char16_t", "char32_t", "auto",
    NULL,
};

static const char *const py_keywords[] = {
    "and", "as", "assert", "async", "await", "break", "class",
    "continue", "def", "del", "elif", "else", "except", "finally",
    "for", "from", "global", "if", "import", "in", "is", "lambda",
    "nonlocal", "not", "or", "pass", "raise", "return", "try",
    "while", "with", "yield", "False", "None", "True",
    NULL,
};

static const char *const py_types[] = {
    "bool", "bytes", "complex", "dict", "float", "frozenset", "int",
    "list", "object", "set", "str", "tuple", "type",
    NULL,
};

static const char *const sh_keywords[] = {
    "case", "do", "done", "elif", "else", "esac", "export", "fi",
    "for", "function", "if", "in", "local", "readonly", "return",
    "then", "until", "while",
    NULL,
};

static const char *const json_literals[] = {
    "false", "null", "true",
    NULL,
};

/* Return true when the len-byte word s matches an entry in list. */
static bool match_word(const char *s, size_t len, const char *const *list) {
    for (size_t i = 0; list[i] != NULL; i++) {
        if (strlen(list[i]) == len && memcmp(s, list[i], len) == 0) {
            return true;
        }
    }
    return false;
}

/* Paint columns [from, to) of the visible slice with color. */
static void paint(unsigned char *out, size_t start_col, size_t len,
                  size_t from, size_t to, unsigned char color) {
    if (out == NULL) return;
    if (from < start_col) from = start_col;
    if (to > start_col + len) to = start_col + len;
    for (size_t i = from; i < to; i++) {
        out[i - start_col] = color;
    }
}

/* Return true when name ends with suffix, ignoring ASCII case. */
static bool suffix_ci(const char *name, const char *suffix) {
    size_t nl = strlen(name);
    size_t sl = strlen(suffix);
    if (nl < sl) return false;

    const char *tail = name + nl - sl;
    for (size_t i = 0; i < sl; i++) {
        int a = tolower((unsigned char)tail[i]);
        int b = tolower((unsigned char)suffix[i]);
        if (a != b) return false;
    }
    return true;
}

/* Detect Python or shell from a shebang on the first row. */
static SyntaxLang detect_shebang(const EditorConfig *E) {
    if (E->numrows == 0) return LANG_NONE;
    const erow *row = &E->rows[0];
    if (row->size < 2 || row->chars == NULL) return LANG_NONE;
    if (row->chars[0] != '#' || row->chars[1] != '!') return LANG_NONE;

    if (strstr(row->chars, "python")) return LANG_PYTHON;
    if (strstr(row->chars, "/sh") || strstr(row->chars, "bash") ||
        strstr(row->chars, "zsh") || strstr(row->chars, "dash") ||
        strstr(row->chars, "ksh")) {
        return LANG_SHELL;
    }
    return LANG_NONE;
}

/* Detect the language from the filename extension, then shebang. */
static SyntaxLang detect_lang(const EditorConfig *E) {
    if (E->filename != NULL) {
        if (suffix_ci(E->filename, ".c") || suffix_ci(E->filename, ".h") ||
            suffix_ci(E->filename, ".cc") ||
            suffix_ci(E->filename, ".cpp") ||
            suffix_ci(E->filename, ".cxx") ||
            suffix_ci(E->filename, ".hpp") ||
            suffix_ci(E->filename, ".hh") ||
            suffix_ci(E->filename, ".hxx")) {
            return LANG_C;
        }
        if (suffix_ci(E->filename, ".py") ||
            suffix_ci(E->filename, ".pyw")) {
            return LANG_PYTHON;
        }
        if (suffix_ci(E->filename, ".sh") ||
            suffix_ci(E->filename, ".bash") ||
            suffix_ci(E->filename, ".zsh") ||
            suffix_ci(E->filename, ".ksh")) {
            return LANG_SHELL;
        }
        if (suffix_ci(E->filename, ".json")) return LANG_JSON;
    }
    return detect_shebang(E);
}

/* Color one C/C++ row and return the syntax state at the next row. */
static unsigned char scan_c(const char *s, size_t size, unsigned char state,
                            unsigned char *out, size_t start_col,
                            size_t len) {
    size_t i = 0;
    bool line_start = true;

    while (i < size) {
        if (state & C_BLOCK_COMMENT) {
            size_t start = i;
            bool closed = false;
            while (i < size) {
                if (s[i] == '*' && i + 1 < size && s[i + 1] == '/') {
                    i += 2;
                    closed = true;
                    break;
                }
                i++;
            }
            paint(out, start_col, len, start, i, HL_COMMENT);
            if (closed) state &= (unsigned char)~C_BLOCK_COMMENT;
            line_start = false;
            continue;
        }

        char c = s[i];
        if (line_start && (c == ' ' || c == '\t')) {
            i++;
            continue;
        }
        if (line_start && c == '#') {
            size_t start = i++;
            while (i < size && isalnum((unsigned char)s[i])) i++;
            paint(out, start_col, len, start, i, HL_PREPROC);
            if (i - start == 8 && memcmp(s + start, "#include", 8) == 0) {
                while (i < size && s[i] != '<' && s[i] != '"') i++;
                if (i < size) {
                    char endc = (s[i] == '<') ? '>' : '"';
                    size_t hstart = i++;
                    while (i < size && s[i] != endc) i++;
                    if (i < size) i++;
                    paint(out, start_col, len, hstart, i, HL_STRING);
                }
            }
            line_start = false;
            continue;
        }
        line_start = false;

        if (c == '/' && i + 1 < size && s[i + 1] == '/') {
            paint(out, start_col, len, i, size, HL_COMMENT);
            break;
        }
        if (c == '/' && i + 1 < size && s[i + 1] == '*') {
            size_t start = i;
            bool closed = false;
            i += 2;
            state |= C_BLOCK_COMMENT;
            while (i < size) {
                if (s[i] == '*' && i + 1 < size && s[i + 1] == '/') {
                    i += 2;
                    closed = true;
                    break;
                }
                i++;
            }
            paint(out, start_col, len, start, i, HL_COMMENT);
            if (closed) state &= (unsigned char)~C_BLOCK_COMMENT;
            continue;
        }
        if (c == '"' || c == '\'') {
            char quote = c;
            size_t start = i++;
            while (i < size) {
                if (s[i] == '\\' && i + 1 < size) {
                    i += 2;
                    continue;
                }
                if (s[i] == quote) {
                    i++;
                    break;
                }
                i++;
            }
            paint(out, start_col, len, start, i, HL_STRING);
            continue;
        }
        if (isdigit((unsigned char)c) ||
            (c == '.' && i + 1 < size && isdigit((unsigned char)s[i + 1]))) {
            size_t start = i++;
            while (i < size && (isalnum((unsigned char)s[i]) || s[i] == '.' ||
                                s[i] == '_' ||
                                ((s[i] == '+' || s[i] == '-') &&
                                 (s[i - 1] == 'e' || s[i - 1] == 'E' ||
                                  s[i - 1] == 'p' || s[i - 1] == 'P')))) {
                i++;
            }
            paint(out, start_col, len, start, i, HL_NUMBER);
            continue;
        }
        if (isalpha((unsigned char)c) || c == '_') {
            size_t start = i++;
            while (i < size &&
                   (isalnum((unsigned char)s[i]) || s[i] == '_')) {
                i++;
            }
            unsigned char color = HL_NORMAL;
            if (match_word(s + start, i - start, c_keywords)) {
                color = HL_KEYWORD;
            } else if (match_word(s + start, i - start, c_types)) {
                color = HL_TYPE;
            }
            paint(out, start_col, len, start, i, color);
            continue;
        }
        i++;
    }
    return state;
}

/* Color one Python row and return triple-quote state for the next row. */
static unsigned char scan_python(const char *s, size_t size,
                                 unsigned char state,
                                 unsigned char *out, size_t start_col,
                                 size_t len) {
    size_t i = 0;

    while (i < size) {
        if (state == PY_TRIPLE_SINGLE || state == PY_TRIPLE_DOUBLE) {
            char q = state == PY_TRIPLE_SINGLE ? '\'' : '"';
            size_t start = i;
            while (i < size) {
                if (s[i] == '\\' && i + 1 < size) {
                    i += 2;
                    continue;
                }
                if (s[i] == q && i + 2 < size &&
                    s[i + 1] == q && s[i + 2] == q) {
                    i += 3;
                    state = 0;
                    break;
                }
                i++;
            }
            paint(out, start_col, len, start, i, HL_STRING);
            continue;
        }

        char c = s[i];
        if (c == '#') {
            paint(out, start_col, len, i, size, HL_COMMENT);
            break;
        }
        if ((c == '\'' || c == '"') && i + 2 < size &&
            s[i + 1] == c && s[i + 2] == c) {
            size_t start = i;
            i += 3;
            state = (c == '\'') ? PY_TRIPLE_SINGLE : PY_TRIPLE_DOUBLE;
            while (i < size) {
                if (s[i] == '\\' && i + 1 < size) {
                    i += 2;
                    continue;
                }
                if (s[i] == c && i + 2 < size &&
                    s[i + 1] == c && s[i + 2] == c) {
                    i += 3;
                    state = 0;
                    break;
                }
                i++;
            }
            paint(out, start_col, len, start, i, HL_STRING);
            continue;
        }
        if (c == '\'' || c == '"') {
            char quote = c;
            size_t start = i++;
            while (i < size) {
                if (s[i] == '\\' && i + 1 < size) {
                    i += 2;
                    continue;
                }
                if (s[i] == quote) {
                    i++;
                    break;
                }
                i++;
            }
            paint(out, start_col, len, start, i, HL_STRING);
            continue;
        }
        if (isdigit((unsigned char)c) ||
            (c == '.' && i + 1 < size && isdigit((unsigned char)s[i + 1]))) {
            size_t start = i++;
            while (i < size && (isalnum((unsigned char)s[i]) || s[i] == '.' ||
                                s[i] == '_' ||
                                ((s[i] == '+' || s[i] == '-') &&
                                 (s[i - 1] == 'e' || s[i - 1] == 'E')))) {
                i++;
            }
            paint(out, start_col, len, start, i, HL_NUMBER);
            continue;
        }
        if (isalpha((unsigned char)c) || c == '_') {
            size_t start = i++;
            while (i < size &&
                   (isalnum((unsigned char)s[i]) || s[i] == '_')) {
                i++;
            }
            unsigned char color = HL_NORMAL;
            if (match_word(s + start, i - start, py_keywords)) {
                color = HL_KEYWORD;
            } else if (match_word(s + start, i - start, py_types)) {
                color = HL_TYPE;
            }
            paint(out, start_col, len, start, i, color);
            continue;
        }
        i++;
    }
    return state;
}

/* Color one shell row, returning state unchanged. */
static unsigned char scan_shell(const char *s, size_t size,
                                unsigned char state,
                                unsigned char *out, size_t start_col,
                                size_t len) {
    (void)state;
    size_t i = 0;
    bool at_word_start = true;

    while (i < size) {
        char c = s[i];
        if (c == '\\' && i + 1 < size) {
            i += 2;
            at_word_start = false;
            continue;
        }
        if (c == '#' && at_word_start) {
            paint(out, start_col, len, i, size, HL_COMMENT);
            break;
        }
        if (c == '\'' || c == '"') {
            char quote = c;
            size_t start = i++;
            while (i < size) {
                if (quote == '"' && s[i] == '\\' && i + 1 < size) {
                    i += 2;
                    continue;
                }
                if (s[i] == quote) {
                    i++;
                    break;
                }
                i++;
            }
            paint(out, start_col, len, start, i, HL_STRING);
            at_word_start = false;
            continue;
        }
        if (c == '$') {
            size_t start = i++;
            if (i < size && s[i] == '{') {
                i++;
                while (i < size && s[i] != '}') i++;
                if (i < size) i++;
            } else if (i < size &&
                       (isalpha((unsigned char)s[i]) || s[i] == '_')) {
                while (i < size &&
                       (isalnum((unsigned char)s[i]) || s[i] == '_')) {
                    i++;
                }
            } else if (i < size && isdigit((unsigned char)s[i])) {
                while (i < size && isdigit((unsigned char)s[i])) i++;
            }
            paint(out, start_col, len, start, i, HL_VARIABLE);
            at_word_start = false;
            continue;
        }
        if (isdigit((unsigned char)c)) {
            size_t start = i++;
            while (i < size && isdigit((unsigned char)s[i])) i++;
            paint(out, start_col, len, start, i, HL_NUMBER);
            at_word_start = false;
            continue;
        }
        if (isalpha((unsigned char)c) || c == '_') {
            size_t start = i++;
            while (i < size &&
                   (isalnum((unsigned char)s[i]) || s[i] == '_')) {
                i++;
            }
            if (at_word_start &&
                match_word(s + start, i - start, sh_keywords)) {
                paint(out, start_col, len, start, i, HL_KEYWORD);
            }
            at_word_start = false;
            continue;
        }
        if (isspace((unsigned char)c)) at_word_start = true;
        else at_word_start = false;
        i++;
    }
    return state;
}

/* Color one JSON row, distinguishing keys, strings, numbers, literals. */
static unsigned char scan_json(const char *s, size_t size,
                               unsigned char state,
                               unsigned char *out, size_t start_col,
                               size_t len) {
    (void)state;
    size_t i = 0;

    while (i < size) {
        char c = s[i];
        if (c == '"') {
            size_t start = i++;
            while (i < size) {
                if (s[i] == '\\' && i + 1 < size) {
                    i += 2;
                    continue;
                }
                if (s[i] == '"') {
                    i++;
                    break;
                }
                i++;
            }
            size_t k = i;
            while (k < size && (s[k] == ' ' || s[k] == '\t')) k++;
            paint(out, start_col, len, start, i,
                  (k < size && s[k] == ':') ? HL_KEY : HL_STRING);
            continue;
        }
        if (isdigit((unsigned char)c) ||
            (c == '-' && i + 1 < size && isdigit((unsigned char)s[i + 1]))) {
            size_t start = i++;
            while (i < size && (isdigit((unsigned char)s[i]) || s[i] == '.' ||
                                s[i] == 'e' || s[i] == 'E' ||
                                ((s[i] == '+' || s[i] == '-') &&
                                 (s[i - 1] == 'e' || s[i - 1] == 'E')))) {
                i++;
            }
            paint(out, start_col, len, start, i, HL_NUMBER);
            continue;
        }
        if (isalpha((unsigned char)c)) {
            size_t start = i++;
            while (i < size && isalpha((unsigned char)s[i])) i++;
            if (match_word(s + start, i - start, json_literals)) {
                paint(out, start_col, len, start, i, HL_KEYWORD);
            }
            continue;
        }
        i++;
    }
    return state;
}

/* Dispatch one row to the tokenizer for lang, returning the next state. */
static unsigned char scan_row(SyntaxLang lang, const erow *row,
                              unsigned char state,
                              unsigned char *out, size_t start_col,
                              size_t len) {
    if (row->chars == NULL || row->size == 0) return state;

    switch (lang) {
        case LANG_C:
            return scan_c(row->chars, row->size, state,
                          out, start_col, len);
        case LANG_PYTHON:
            return scan_python(row->chars, row->size, state,
                               out, start_col, len);
        case LANG_SHELL:
            return scan_shell(row->chars, row->size, state,
                              out, start_col, len);
        case LANG_JSON:
            return scan_json(row->chars, row->size, state,
                             out, start_col, len);
        default:
            return state;
    }
}

/* Recompute per-row syntax state when the buffer has changed. */
void editor_highlight_update(EditorConfig *E) {
    if (!E->hl_dirty) return;

    SyntaxLang lang = detect_lang(E);
    unsigned char state = 0;
    for (size_t r = 0; r < E->numrows; r++) {
        E->rows[r].hl_state = state;
        state = scan_row(lang, &E->rows[r], state, NULL, 0, 0);
    }
    E->hl_dirty = false;
}

/* Fill out with color classes for the visible slice of file_row. */
void editor_highlight_row(const EditorConfig *E, size_t file_row,
                          size_t start_col, unsigned char *out, size_t len) {
    if (out == NULL || len == 0 || file_row >= E->numrows) return;
    memset(out, HL_NORMAL, len);

    SyntaxLang lang = detect_lang(E);
    (void)scan_row(lang, &E->rows[file_row],
                   E->rows[file_row].hl_state, out, start_col, len);
}

/* Return the ANSI SGR sequence for a color class and its length. */
const char *editor_highlight_sgr(unsigned char color, size_t *len) {
    const char *sgr = "\x1b[0m";
    switch (color) {
        case HL_COMMENT:  sgr = "\x1b[90m"; break;
        case HL_KEYWORD:  sgr = "\x1b[36m"; break;
        case HL_TYPE:     sgr = "\x1b[35m"; break;
        case HL_STRING:   sgr = "\x1b[32m"; break;
        case HL_NUMBER:   sgr = "\x1b[33m"; break;
        case HL_PREPROC:  sgr = "\x1b[34m"; break;
        case HL_VARIABLE: sgr = "\x1b[95m"; break;
        case HL_KEY:      sgr = "\x1b[36m"; break;
        default: break;
    }
    if (len != NULL) *len = strlen(sgr);
    return sgr;
}
