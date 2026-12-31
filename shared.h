#ifndef SHARED_H
#define SHARED_H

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

/* Syntax token color classes emitted as ANSI SGR sequences. */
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

/* One line of text plus the syntax state at the start of the line. */
typedef struct {
    char *chars;
    size_t size;
    size_t capacity;
    unsigned char hl_state;
} erow;

/* Active search query, total match count, and current match position. */
typedef struct {
    char *query;
    size_t len;
    size_t count;
    size_t current_index;
    size_t cur_row;
    size_t cur_col;
} SearchState;

/* Whole editor state: cursor, viewport, buffer, selection, search. */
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

/* Special key codes beyond the ASCII range. */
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
    /* Dump editor state and all rows to stderr. */
    void editor_config_print(EditorConfig *E);
#endif

/* core.c: terminal setup, saving, and clipboard. */
/* Enable raw mode and install signal cleanup. */
void enableRawMode(void);
/* Restore terminal settings and disable bracketed paste. */
void disableRawMode(void);
/* Free all editor allocations. */
void editor_free(EditorConfig *E);
/* Save the buffer to disk, returning true on success. */
bool editor_save(EditorConfig *E);
/* Clear the terminal and move the cursor home. */
void clear_screen(void);
/* Read one key, decoding escape sequences. */
int editor_readKey(void);
/* Copy the active selection to the system clipboard. */
void editor_copy_selection(EditorConfig *E);

/* input.c: key dispatch, prompts, and paste handling. */
/* Handle one keypress. */
void input(EditorConfig *E, int *c, bool *running);
/* Show a status-row prompt and return entered text, or NULL on Esc. */
char *editor_prompt(EditorConfig *E, char *prompt);

/* selection.c: selection range and deletion. */
/* Return true when (x, y) is inside the active selection. */
bool is_selected(EditorConfig *E, size_t x, size_t y);
/* Allocate and return the selected text, or NULL when empty. */
char *editor_get_selection_text(EditorConfig *E, size_t *len_out);
/* Delete selected text and clear the selection. */
void editor_delete_selection(EditorConfig *E);

/* highlight.c: syntax detection and token colors. */
/* Recompute per-row syntax state when hl_dirty is set. */
void editor_highlight_update(EditorConfig *E);
/* Fill out with color classes for a visible slice of file_row. */
void editor_highlight_row(const EditorConfig *E, size_t file_row,
                          size_t start_col, unsigned char *out, size_t len);
/* Return the ANSI SGR sequence for a color class and its length. */
const char *editor_highlight_sgr(unsigned char color, size_t *len);

/* search.c: occurrence lookup, navigation, and marks. */
/* Prompt for a query and highlight all matches. */
void editor_search(EditorConfig *E);
/* Move to the next or previous match with wrap-around. */
void editor_search_move(EditorConfig *E, bool forward);
/* Clear search state and the search status row. */
void editor_search_clear(EditorConfig *E);
/* Fill marks with 0 none, 1 other match, or 2 current match. */
void editor_search_marks(const EditorConfig *E, size_t file_row,
                         size_t start_col, unsigned char *marks, size_t len);

/* main.c: row management and screen drawing. */
/* Insert an empty row below the cursor. */
void add_row(EditorConfig *E);
/* Remove the row at index at. */
void delete_row(EditorConfig *E, size_t at);
/* Insert len bytes of s as a new row at index at. */
void insert_row(EditorConfig *E, size_t at, const char *s, size_t len);
/* Shrink the row array to fit the live rows. */
void editor_shrink_rows(EditorConfig *E);
/* Split the current row at the cursor into two rows. */
void break_into_newline(EditorConfig *E);
/* Draw the viewport, gutter, colors, selection, and search marks. */
void redraw_screen(EditorConfig *E);

#endif // !SHARED_H
