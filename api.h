
// Purple-lib API declarations, Copyright (c) 2026 PurplefinNeptuna. See API-LICENSE.txt (MIT).
#include <stdbool.h>
#include <stdint.h>

enum {
    PURPLELIB_ROW_LABELS = 0,
    PURPLELIB_ROW_NUMBERS = 1,
    PURPLELIB_ROW_TEXT = 2,
    PURPLELIB_ROW_ACTION = 3,
    PURPLELIB_ROW_PAGE = 4,
};
enum { PURPLELIB_ROW_NO_WRAP = 1, PURPLELIB_ROW_LIST = 2, PURPLELIB_ROW_DISABLED = 4 };

typedef struct {
    const char *name; // row name
    const char *help; // help-bar line while the cursor is on the row, or NULL
    const char *const
        *labels; // labels rows: label_count strings; action and page rows: the text on the right
    uint32_t label_count; // labels rows: 2..65535; action and page rows: 0 or 1
    uint32_t kind;        // PURPLELIB_ROW_LABELS (0), _NUMBERS, _TEXT, _ACTION or _PAGE
    uint32_t value_count; // numbers and text rows: 2..65535
    int32_t first;        // numbers rows: the number value 0 shows
    int32_t step;         // numbers rows: added per value, not 0
    const char *suffix;   // numbers rows: text after the number, or NULL
    uint32_t flags;       // any of the three PURPLELIB_ROW_ flags above, or 0
} PurpleLibOptionRow;

typedef struct PurpleLibOptions {
    uint32_t size;                                          // sizeof(PurpleLibOptions): 52
    void *context;                                          // passed back to every callback
    const char *(*title)(void *context, uint32_t language); // window title, usually your mod's name
    uint32_t row_count;                                     // 1..255, fixed
    bool (*row)(void *context, uint32_t language, uint32_t index, PurpleLibOptionRow *out);
    uint32_t (*get)(void *context, uint32_t index);
    void (*set)(void *context, uint32_t index, uint32_t value);
    void (*closed)(void *context); // optional
    // required when a row is PURPLELIB_ROW_TEXT
    const char *(*value_text)(void *context, uint32_t language, uint32_t index, uint32_t value);
    // required when a row is PURPLELIB_ROW_ACTION
    void (*action)(void *context, uint32_t index);
    // optional: the help line of one value of an open picker list, or NULL for the row's help
    const char *(*value_help)(void *context, uint32_t language, uint32_t index, uint32_t value);
    // optional: this page opens from row parent_row of parent; NULL for a page in the list
    const struct PurpleLibOptions *parent;
    uint32_t parent_row;
} PurpleLibOptions;

typedef struct {
    uint32_t size; // sizeof(PurpleLibHelp): 28
    void *context;
    uint32_t category;   // 1..18, see "Help categories"
    uint32_t page_count; // 1..16
    const char *(*title)(void *context, uint32_t language);
    const char *(*page)(void *context, uint32_t language, uint32_t index);
    void (*open)(void *context); // optional
} PurpleLibHelp;

typedef struct {
    uint32_t version; // the installed Purple-lib's API version: 3 or more
    bool (*add_options)(const PurpleLibOptions *options);
    bool (*add_help)(const PurpleLibHelp *help);
    void (*hold_input)(void); // every frame your own window is open
    bool (*options_shown)(const PurpleLibOptions *options);
    int32_t (*options_row)(const PurpleLibOptions *options);
    bool (*add_set_help)(const PurpleLibOptions *options, const PurpleLibHelp *help);
    bool (*help_shown)(const PurpleLibOptions *options); // version 4 and later only
} PurpleLibApi;

// Your plugin defines and exports this. Purple-lib calls it.
void purplelib_on_register(const PurpleLibApi *api);
