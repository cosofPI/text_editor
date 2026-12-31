#include "shared.h"

/* Find the first occurrence of needle in row within [from, to). */
static bool find_in_row(const erow *row, size_t from, size_t to,
                        const char *needle, size_t nlen, size_t *col_out) {
    if (row->chars == NULL || nlen == 0 || nlen > to || from > to - nlen) {
        return false;
    }
    for (size_t x = from; x <= to - nlen; x++) {
        if (memcmp(row->chars + x, needle, nlen) == 0) {
            *col_out = x;
            return true;
        }
    }
    return false;
}

/* Find the last occurrence of needle in row within [from, to). */
static bool find_last_in_row(const erow *row, size_t from, size_t to,
                             const char *needle, size_t nlen,
                             size_t *col_out) {
    if (row->chars == NULL || nlen == 0 || nlen > to || from > to - nlen) {
        return false;
    }
    size_t max_x = to - nlen;
    for (size_t x = max_x + 1; x-- > from; ) {
        if (memcmp(row->chars + x, needle, nlen) == 0) {
            *col_out = x;
            return true;
        }
    }
    return false;
}

/* Find the next match at or after (start_row, start_col), if any. */
static bool find_next(const EditorConfig *E, size_t start_row,
                      size_t start_col, const char *needle, size_t nlen,
                      size_t *out_row, size_t *out_col) {
    if (E->numrows == 0 || start_row >= E->numrows) return false;
    for (size_t y = start_row; y < E->numrows; y++) {
        size_t from = (y == start_row) ? start_col : 0;
        if (find_in_row(&E->rows[y], from, E->rows[y].size,
                        needle, nlen, out_col)) {
            *out_row = y;
            return true;
        }
    }
    return false;
}

/* Find the previous match at or before (start_row, start_col). */
static bool find_prev(const EditorConfig *E, size_t start_row,
                      size_t start_col, const char *needle, size_t nlen,
                      size_t *out_row, size_t *out_col) {
    if (E->numrows == 0 || start_row >= E->numrows) return false;
    for (size_t y = start_row + 1; y-- > 0; ) {
        size_t to = (y == start_row) ? start_col : E->rows[y].size;
        if (find_last_in_row(&E->rows[y], 0, to,
                             needle, nlen, out_col)) {
            *out_row = y;
            return true;
        }
    }
    return false;
}

/* Count all matches and report the index of the match at (cur_row, cur_col). */
static void count_matches(const EditorConfig *E, const char *needle,
                          size_t nlen, size_t cur_row, size_t cur_col,
                          size_t *count_out, size_t *index_out) {
    size_t count = 0;
    size_t index = 0;
    for (size_t y = 0; y < E->numrows; y++) {
        const erow *row = &E->rows[y];
        if (row->size < nlen) continue;
        for (size_t x = 0; x <= row->size - nlen; x++) {
            if (memcmp(row->chars + x, needle, nlen) != 0) continue;
            if (y == cur_row && x == cur_col) index = count;
            count++;
        }
    }
    *count_out = count;
    *index_out = index;
}

/* Print the match count and current match index on the status row. */
static void editor_search_status(const EditorConfig *E) {
    const SearchState *S = &E->search;
    printf("\x1b[%zu;1H\x1b[K%zu occurrence%s (%zu/%zu): \"%s\"",
           E->height, S->count, S->count == 1 ? "" : "s",
           S->current_index + 1, S->count, S->query);
    fflush(stdout);
}

/* Drop the active search query and clear the search status row. */
void editor_search_clear(EditorConfig *E) {
    SearchState *S = &E->search;
    if (S->query == NULL) return;

    free(S->query);
    S->query = NULL;
    S->len = 0;
    S->count = 0;
    S->current_index = 0;
    S->cur_row = 0;
    S->cur_col = 0;

    printf("\x1b[%zu;1H\x1b[K", E->height);
    fflush(stdout);
}

/* Prompt for a query, jump to the next occurrence, and store match state. */
void editor_search(EditorConfig *E) {
    char *query = editor_prompt(E, "Search: ");
    if (query == NULL) return;

    size_t qlen = strlen(query);
    if (qlen == 0 || E->cy >= E->numrows) {
        free(query);
        return;
    }

    editor_search_clear(E);

    size_t start_row = E->cy;
    size_t row_size = E->rows[E->cy].size;
    size_t start_col = E->cx < row_size ? E->cx + 1 : row_size;
    size_t row = 0;
    size_t col = 0;
    bool found = find_next(E, start_row, start_col, query, qlen, &row, &col);
    if (!found) {
        found = find_next(E, 0, 0, query, qlen, &row, &col);
    }

    if (!found) {
        printf("\x1b[%zu;1H\x1b[KNo match: \"%s\"", E->height, query);
        fflush(stdout);
        free(query);
        return;
    }

    SearchState *S = &E->search;
    S->query = query;
    S->len = qlen;
    count_matches(E, query, qlen, row, col, &S->count, &S->current_index);
    S->cur_row = row;
    S->cur_col = col;
    E->cy = row;
    E->cx = col;
    E->selection_active = false;
    editor_search_status(E);
}

/* Move the cursor to the next or previous match, wrapping at the ends. */
void editor_search_move(EditorConfig *E, bool forward) {
    SearchState *S = &E->search;
    if (S->query == NULL || S->count == 0) return;

    size_t row = 0;
    size_t col = 0;
    if (forward) {
        if (find_next(E, S->cur_row, S->cur_col + 1,
                      S->query, S->len, &row, &col)) {
            S->current_index = (S->current_index + 1) % S->count;
        } else {
            find_next(E, 0, 0, S->query, S->len, &row, &col);
            S->current_index = 0;
        }
    } else {
        if (find_prev(E, S->cur_row, S->cur_col,
                      S->query, S->len, &row, &col)) {
            S->current_index = (S->current_index + S->count - 1) % S->count;
        } else {
            size_t last_row = E->numrows - 1;
            find_prev(E, last_row, E->rows[last_row].size,
                      S->query, S->len, &row, &col);
            S->current_index = S->count - 1;
        }
    }

    S->cur_row = row;
    S->cur_col = col;
    E->cy = row;
    E->cx = col;
    E->selection_active = false;
    editor_search_status(E);
}

/* Mark search hit columns in a visible slice: 0 none, 1 other, 2 current. */
void editor_search_marks(const EditorConfig *E, size_t file_row,
                         size_t start_col, unsigned char *marks, size_t len) {
    memset(marks, 0, len);
    const SearchState *S = &E->search;
    if (S->query == NULL || S->len == 0 || file_row >= E->numrows) return;

    const erow *row = &E->rows[file_row];
    if (row->chars == NULL || row->size < S->len) return;

    size_t slice_end = start_col + len;
    for (size_t x = 0; x <= row->size - S->len; x++) {
        if (memcmp(row->chars + x, S->query, S->len) != 0) continue;

        unsigned char mark = (file_row == S->cur_row && x == S->cur_col)
                                 ? SEARCH_MARK_CURRENT
                                 : SEARCH_MARK_OTHER;
        size_t from = x > start_col ? x : start_col;
        size_t end = x + S->len < slice_end ? x + S->len : slice_end;
        for (size_t c = from; c < end; c++) {
            if (mark == SEARCH_MARK_CURRENT ||
                marks[c - start_col] != SEARCH_MARK_CURRENT) {
                marks[c - start_col] = mark;
            }
        }
    }
}
