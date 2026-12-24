
// Purple-lib API declarations, Copyright (c) 2026 PurplefinNeptuna. See API-LICENSE.txt (MIT).
#include <stdbool.h>
#include <stdint.h>

enum {
    ROW_LABELS = 0,
    ROW_NUMBERS = 1,
    ROW_TEXT = 2,
    ROW_ACTION = 3,
    ROW_PAGE = 4,
};
enum { ROW_NO_WRAP = 1, ROW_LIST = 2, ROW_DISABLED = 4 };

typedef struct {
    const char *name; // row name
    const char *help; // help-bar line while the cursor is on the row, or NULL
    const char *const
        *labels; // labels rows: label_count strings; action and page rows: the text on the right
    uint32_t label_count; // labels rows: 2..65535; action and page rows: 0 or 1
    uint32_t kind;        // ROW_LABELS (0), _NUMBERS, _TEXT, _ACTION or _PAGE
    uint32_t value_count; // numbers and text rows: 2..65535
    int32_t first;        // numbers rows: the number value 0 shows
    int32_t step;         // numbers rows: added per value, not 0
    const char *suffix;   // numbers rows: text after the number, or NULL
    uint32_t flags;       // any of the three ROW_ flags above, or 0
} Row;

typedef struct { int page; } Opt;
