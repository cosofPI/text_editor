#include "shared.h"

/* Print one row's index, size, and text to stderr. */
void erow_print(erow *row, int index) {
    fprintf(stderr, "Row %d: size=%zu, text=\"%s\"\r\n",
            index, row->size, row->chars ? row->chars : "NULL");
}

/* Dump the editor configuration and all rows to stderr. */
void editor_config_print(EditorConfig *E) {
    fprintf(stderr, "--- Editor Config ---\r\n");
    fprintf(stderr, "Cursor: cx=%zu, cy=%zu\r\n", E->cx, E->cy);
    fprintf(stderr, "Num Rows: %zu\r\n", E->numrows);
    fprintf(stderr, "Width: %zu\r\n", E->width);
    fprintf(stderr, "Height: %zu\r\n", E->height);
    fprintf(stderr, "Starting row: %zu\r\n", E->start_row);
    fprintf(stderr, "relative cursor position: %zu\r\n",
            E->cy - E->start_row);
    fprintf(stderr, "filename: %s\r\n",
            E->filename ? E->filename : "(none)");
    for (size_t i = 0; i < E->numrows; i++) {
        erow_print(&E->rows[i], (int)i);
    }
    fprintf(stderr, "--------------------\r\n");
}
