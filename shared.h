#ifndef SHARED_H

#include <stddef.h>
#include <stdio.h>
#include <stdbool.h>
#include <stdlib.h>
#include <unistd.h>

#include <termios.h>

#include <string.h>
#include <sys/ioctl.h>
#include <ctype.h>

#define CTRL_KEY(k) ((k) & 0x1f)
#define TAB_SIZE 4

enum hl_color {
    HL_NORMAL = 0,
    HL_COMMENT,
    HL_KEYWORD,
    HL_TYPE,
    HL_STRING,
    HL_NUMBER,
    HL_PREPROC,
    HL_VARIABLE,
    HL_KEY,
};

#define SEARCH_MARK_OTHER 1
#define SEARCH_MARK_CURRENT 2

typedef struct {
    char *chars;
    size_t size;
    size_t capacity;
    unsigned char hl_state;
} erow;

typedef struct {
    char *query;
    size_t len;
    size_t count;
    size_t current_index;
    size_t cur_row;
    size_t cur_col;
} SearchState;

typedef struct {
    size_t cx, cy;
    size_t width, height;
    size_t start_row, start_col;
    size_t sel_anchor_x, sel_anchor_y;
    bool selection_active;
    size_t numrows;
    size_t rows_capacity;
    erow *rows;
    char *filename;
    bool unsaved;
    bool hl_dirty;
    SearchState search;
} EditorConfig;

enum editorKey {
    ARROW_LEFT = 1000,
    ARROW_RIGHT,
    ARROW_UP,
    ARROW_DOWN,

    SHIFT_UP,
    SHIFT_DOWN,
    SHIFT_LEFT,
    SHIFT_RIGHT,

    CTRL_ARROW_UP,
    CTRL_ARROW_DOWN,
    CTRL_ARROW_LEFT,
    CTRL_ARROW_RIGHT,

    BRACKETED_PASTE,

    DEL_KEY,
    CTRL_BACKSPACE,
};

#define BACKSPACE 0x7f
#define TAB 0x09

#ifdef DEBUG_EXISTS
    void editor_config_print(EditorConfig *E);
#endif

// core.c
void enableRawMode(void);
void disableRawMode(void);
void editor_free(EditorConfig *E);
bool editor_save(EditorConfig *E);
void clear_screen(void);
int editor_readKey(void);
void editor_copy_selection(EditorConfig *E);

//input.c
void input(EditorConfig *E, int *c, bool *running);
char *editor_prompt(EditorConfig *E, char *prompt);

//selection.c
bool is_selected(EditorConfig *E, size_t x, size_t y);
char *editor_get_selection_text(EditorConfig *E, size_t *len_out);
void editor_delete_selection(EditorConfig *E);

//highlight.c
void editor_highlight_update(EditorConfig *E);
void editor_highlight_row(const EditorConfig *E, size_t file_row,
                          size_t start_col, unsigned char *out, size_t len);
const char *editor_highlight_sgr(unsigned char color, size_t *len);

//search.c
void editor_search(EditorConfig *E);
void editor_search_move(EditorConfig *E, bool forward);
void editor_search_clear(EditorConfig *E);
void editor_search_marks(const EditorConfig *E, size_t file_row,
                         size_t start_col, unsigned char *marks, size_t len);

//main.c
void add_row(EditorConfig *E);
void delete_row(EditorConfig *E, size_t at);
void insert_row(EditorConfig *E, size_t at, const char *s, size_t len);
void editor_shrink_rows(EditorConfig *E);
void break_into_newline(EditorConfig *E);
void redraw_screen(EditorConfig *E);

#endif // !SHARED_H
