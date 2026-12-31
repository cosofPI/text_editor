#include "shared.h"
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>

void move_logic(EditorConfig *E, int key);
void handle_paste(EditorConfig *E);

/* Return true when c is a word separator in word-delete logic. */
static inline bool is_sep(char c) {
    return c == ' ' || c == '\t';
}

/* Return the start column of the word ending before column cx. */
static int word_left(const char *s, int cx) {
    int x = cx;
    while (x > 0 &&  is_sep(s[x - 1])) x--;
    while (x > 0 && !is_sep(s[x - 1])) x--;
    return x;
}

/* Dispatch one keypress to editing, search, navigation, or commands. */
void input(EditorConfig *E, int *c, bool *running) {
    int key = *c;
    if (key != CTRL_KEY('f') && key != CTRL_KEY('n') && key != CTRL_KEY('p')) {
        editor_search_clear(E);
    }
    bool printable = isprint((unsigned char)key) != 0;

    bool replaces_selection = (key == BACKSPACE        ||
                               key == '\b'             ||
                               key == DEL_KEY          ||
                               key == '\r'             ||
                               key == '\n'             ||
                               key == TAB              ||
                               key == BRACKETED_PASTE  ||
                               printable);

    if (E->selection_active && replaces_selection) {
        editor_delete_selection(E);
        if (key == BACKSPACE || key == '\b' || key == DEL_KEY) {
            return;
        }
    }

    if (key == CTRL_KEY('q')) {
        if (E->unsaved) {
            char *choice = editor_prompt(E, "Quit without saving? (y/n): ");
            if (choice != NULL && (choice[0] == 'y' || choice[0] == 'Y')) {
                *running = false;
            }
            if (choice) free(choice);
        } else *running = false;
        return;
    }

    if (key == CTRL_KEY('s')) {
        if (editor_save(E)) {
            E->unsaved = false;
        }
        return;
    }

    if (key == CTRL_KEY('f')) {
        editor_search(E);
        return;
    }

    if (key == CTRL_KEY('n')) {
        editor_search_move(E, true);
        return;
    }

    if (key == CTRL_KEY('p')) {
        editor_search_move(E, false);
        return;
    }

    if (key == CTRL_KEY('c')) {
        if (E->selection_active) {
            editor_copy_selection(E);
            E->selection_active = false;
        }
        return;
    }

    switch (key) {
        case SHIFT_UP:
        case SHIFT_DOWN:
        case SHIFT_LEFT:
        case SHIFT_RIGHT:
            if (!E->selection_active) {
                E->selection_active = true;
                E->sel_anchor_x = E->cx;
                E->sel_anchor_y = E->cy;
            }
            move_logic(E, key);
            break;

        case ARROW_UP:
        case ARROW_DOWN:
        case ARROW_LEFT:
        case ARROW_RIGHT:
        case CTRL_ARROW_UP:
        case CTRL_ARROW_DOWN:
        case CTRL_ARROW_LEFT:
        case CTRL_ARROW_RIGHT:
            E->selection_active = false;
            move_logic(E, key);
            break;

        case BRACKETED_PASTE:
            handle_paste(E);
            E->unsaved = true;
            E->hl_dirty = true;
            break;

        case DEL_KEY:
            if (E->cy < E->numrows) {
                erow *current_row = &E->rows[E->cy];

                if (E->cx < current_row->size) {
                    size_t x = E->cx;

                    while (x < current_row->size &&
                            ((current_row->chars[x] == ' ' ||
                              current_row->chars[x] == '\t') ||
                            !(current_row->chars[x] == ' ' ||
                              current_row->chars[x] == '\t'))) x++;

                    int del_count = x - E->cx;

                    if (del_count == 0) del_count = 1;

                    memmove(&current_row->chars[E->cx],
                            &current_row->chars[E->cx + del_count],
                            current_row->size - (E->cx + del_count) + 1);

                    current_row->size -= del_count;
                    E->unsaved = true;
                    E->hl_dirty = true;
                } else if (E->cy < E->numrows - 1) {

                    erow *next_row = &E->rows[E->cy + 1];
                    erow *curr_row = &E->rows[E->cy];
                    int new_size = curr_row->size + next_row->size;
                    char *new_chars = realloc(curr_row->chars,
                                             (size_t)new_size + 1);

                    if (new_chars == NULL) break;
                    curr_row->chars = new_chars;
                    curr_row->capacity = new_size + 1;
                    memcpy(&curr_row->chars[curr_row->size],
                                            next_row->chars,
                                            next_row->size);

                    curr_row->size = new_size;
                    curr_row->chars[curr_row->size] = '\0';
                    delete_row(E, E->cy + 1);
                    E->unsaved = true;
                    E->hl_dirty = true;
                }
            }
            break;
        case BACKSPACE:
        case '\b':
            if (E->cx > 0) {
                erow *row = &E->rows[E->cy];
                if (key == CTRL_KEY('h')) {
                    int x = word_left(row->chars, E->cx);
                    memmove(row->chars + x,
                            row->chars + E->cx,
                            (size_t)row->size - E->cx + 1);
                    row->size -= E->cx - x;
                    E->cx = x;
                    E->unsaved = true;
                    E->hl_dirty = true;
                } else {
                    memmove(&row->chars[E->cx - 1],
                            &row->chars[E->cx],
                            row->size - E->cx + 1);
                    row->size--;
                    E->cx--;
                    E->unsaved = true;
                    E->hl_dirty = true;
                }
            } else if (E->cy > 0) {
                erow *prev_row = &E->rows[E->cy - 1];
                erow *curr_row = &E->rows[E->cy];
                int target_cx = prev_row->size;
                int new_size = prev_row->size + curr_row->size;

                char *new_chars = realloc(prev_row->chars,
                                         (size_t)new_size + 1);
                if (new_chars == NULL) break;
                prev_row->chars = new_chars;
                prev_row->capacity = new_size + 1;
                memcpy(&prev_row->chars[prev_row->size],
                        curr_row->chars,
                        curr_row->size);
                prev_row->size = new_size;
                prev_row->chars[prev_row->size] = '\0';
                E->cx = target_cx;
                int row_to_del = E->cy;
                E->cy--;
                delete_row(E, row_to_del);
                E->unsaved = true;
                E->hl_dirty = true;
            }
            break;
        case TAB: {
            erow *current_row = &E->rows[E->cy];
            int pad = TAB_SIZE - (E->cx % TAB_SIZE);
            while (current_row->size + pad >= current_row->capacity) {
                current_row->capacity *= 2;
                current_row->chars = realloc(current_row->chars,
                                             current_row->capacity);
            }
            memmove(&current_row->chars[E->cx + pad],
                    &current_row->chars[E->cx],
                    current_row->size - E->cx + 1);
            for (int i = 0; i < pad; i++) current_row->chars[E->cx + i] = ' ';
            E->cx += pad;
            current_row->size += pad;
            current_row->chars[current_row->size] = '\0';
            E->unsaved = true;
            E->hl_dirty = true;
            break;
        }
        case '\r':
        case '\n':
            if (E->cx == E->rows[E->cy].size) add_row(E);
            else break_into_newline(E);
            E->unsaved = true;
            E->hl_dirty = true;
            break;
        default:
            if (printable) {
                erow *current_row = &E->rows[E->cy];
                if (current_row->size + 1 >= current_row->capacity) {
                    current_row->capacity *= 2;
                    current_row->chars = realloc(current_row->chars,
                                                 current_row->capacity);
                }
                memmove(&current_row->chars[E->cx + 1],
                        &current_row->chars[E->cx],
                         current_row->size - E->cx + 1);
                current_row->chars[E->cx] = key;
                E->cx++;
                current_row->size++;
                current_row->chars[current_row->size] = '\0';
                E->unsaved = true;
                E->hl_dirty = true;
            }
            break;
    }
}

/* Move the cursor according to an arrow key, including word jumps. */
void move_logic(EditorConfig *E, int key) {
    if (key == CTRL_ARROW_LEFT) {
        if (E->cy < E->numrows && E->cx > 0) {
            erow *row = &E->rows[E->cy];
            int x = E->cx - 1;
            while (x > 0 &&
                    !(row->chars[x] == ' ' ||
                      row->chars[x] == '\t') &&
                     (row->chars[x - 1] == ' ' ||
                      row->chars[x - 1] == '\t')) x--;
            while (x > 0 &&
                    (row->chars[x - 1] == ' ' ||
                     row->chars[x - 1] == '\t')) x--;
            while (x > 0 &&
                    !(row->chars[x - 1] == ' ' ||
                      row->chars[x - 1] == '\t')) x--;
            E->cx = x;
        } else if (E->cy > 0) {
            E->cy--;
            E->cx = E->rows[E->cy].size;
        }
        return;
    }
    if (key == CTRL_ARROW_RIGHT) {
        if (E->cy < E->numrows) {
            erow *row = &E->rows[E->cy];
            if (E->cx < row->size) {
                size_t x = E->cx;
                while (x < row->size &&
                        (row->chars[x] == ' ' ||
                         row->chars[x] == '\t')) x++;
                while (x < row->size &&
                        !(row->chars[x] == ' ' ||
                          row->chars[x] == '\t')) x++;
                E->cx = x;
            } else if (E->cy < E->numrows - 1) {
                E->cy++;
                E->cx = 0;
            }
        }
        return;
    }

    switch (key) {
        case ARROW_UP:
        case SHIFT_UP:
            if (E->cy > 0) {
                E->cy--;
                if (E->cx > E->rows[E->cy].size) E->cx = E->rows[E->cy].size;
            }
            break;
        case ARROW_DOWN:
        case SHIFT_DOWN:
            if (E->cy < E->numrows - 1) {
                E->cy++;
                if (E->cx > E->rows[E->cy].size) E->cx = E->rows[E->cy].size;
            }
            break;
        case ARROW_LEFT:
        case SHIFT_LEFT:
            if (E->cx > 0) E->cx--;
            else if (E->cy > 0) { E->cy--; E->cx = E->rows[E->cy].size; }
            break;
        case ARROW_RIGHT:
        case SHIFT_RIGHT:
            if (E->cx < E->rows[E->cy].size) E->cx++;
            else if (E->cy < E->numrows - 1) { E->cy++; E->cx = 0; }
            break;
    }
}

/* Show a status-row prompt and return the entered line, or NULL on Esc. */
char *editor_prompt(EditorConfig *E, char *prompt) {
    size_t bufsize = 128;
    char *buf = malloc(bufsize);
    size_t buflen = 0;
    buf[0] = '\0';

    while (1) {
        printf("\x1b[%zu;1H\x1b[K%s%s", E->height, prompt, buf);
        fflush(stdout);

        int ch = editor_readKey();

        if (ch == BACKSPACE || ch == CTRL_KEY('h')) {
            if (buflen != 0) buf[--buflen] = '\0';
        } else if (ch == '\x1b') {
            printf("\x1b[%zu;1H\x1b[K", E->height);
            fflush(stdout);
            free(buf);
            return NULL;
        } else if (ch == '\r') {
            if (buflen != 0) {
                printf("\x1b[%zu;1H\x1b[K%s",
                        E->height,
                        "                             ");
                fflush(stdout);
                return buf;
            }
        } else if (isprint((unsigned char)ch) && ch < 128) {
            if (buflen + 1 >= bufsize) {
                bufsize *= 2;
                buf = realloc(buf, bufsize);
            }
            buf[buflen++] = ch;
            buf[buflen] = '\0';
        }
    }
}

/* Insert len bytes of pasted text at the cursor, splitting on newlines. */
void editorInsertString(EditorConfig *E, char *s, int len) {
    bool last_was_cr = false;

    for (int i = 0; i < len; i++) {
        if (s[i] == '\r') {
            break_into_newline(E);
            last_was_cr = true;
            continue;
        }
        if (s[i] == '\n') {
            if (last_was_cr) {
                last_was_cr = false;
                continue;
            }
            break_into_newline(E);
            last_was_cr = false;
            continue;
        }

        last_was_cr = false;

        erow *row = &E->rows[E->cy];
        if (row->size + 1 >= row->capacity) {
            size_t new_cap = row->capacity > 0 ? row->capacity * 2 : 128;
            while (new_cap < row->size + 2) new_cap *= 2;

            char *new_chars = realloc(row->chars, (size_t)new_cap);
            if (new_chars == NULL) return;
            row->chars = new_chars;
            row->capacity = new_cap;
        }

        memmove(&row->chars[E->cx + 1],
                &row->chars[E->cx],
                row->size - E->cx + 1);
        row->chars[E->cx] = s[i];
        E->cx++;
        row->size++;
    }
}

/* Grow a paste buffer if needed and append len bytes of data. */
static bool paste_buffer_append(char **buf,
                                size_t *buflen,
                                size_t *bufsize,
                                const char *data,
                                size_t len) {
    if (*buflen + len > *bufsize) {
        size_t new_size = *bufsize > 0 ? *bufsize : 128;
        while (new_size < *buflen + len) new_size *= 2;

        char *tmp = realloc(*buf, new_size);
        if (tmp == NULL) return false;
        *buf = tmp;
        *bufsize = new_size;
    }

    memcpy(*buf + *buflen, data, len);
    *buflen += len;
    return true;
}

/* Read bracketed paste data until the end marker and insert it. */
void handle_paste(EditorConfig *E) {
    static const char paste_end[] = "\x1b[201~";
    size_t bufsize = 12000;
    char *buf = malloc(bufsize);
    if (buf == NULL) return;
    size_t buflen = 0;
    char pending[6];
    int matched = 0;

    while (1) {
        char c;
        if (read(STDIN_FILENO, &c, 1) != 1) break;

        if (matched == 0) {
            if (c == '\x1b') {
                pending[0] = c;
                matched = 1;
            } else if (!paste_buffer_append(&buf, &buflen, &bufsize, &c, 1)) {
                break;
            }
            continue;
        }

        if (c == paste_end[matched]) {
            pending[matched++] = c;
            if (matched == 6) {
                matched = 0;
                break;
            }
            continue;
        }

        if (!paste_buffer_append(&buf,
                                &buflen,
                                &bufsize,
                                pending,
                                (size_t)matched)) {
            break;
        }
        matched = 0;

        if (c == '\x1b') {
            pending[0] = c;
            matched = 1;
        } else if (!paste_buffer_append(&buf, &buflen, &bufsize, &c, 1)) {
            break;
        }
    }

    if (matched > 0) {
        paste_buffer_append(&buf, &buflen, &bufsize, pending, (size_t)matched);
    }

    editorInsertString(E, buf, (int)buflen);
    free(buf);
}
