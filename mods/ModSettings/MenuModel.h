#pragma once

#ifdef __cplusplus
extern "C" {
#endif

enum MsKind { MS_GROUP, MS_BOOLEAN, MS_VALUE, MS_INFO };
enum MsResult { MS_NOOP, MS_UPDATED, MS_EDIT };
/* UTF-8 strings remain valid until the next action. Render on the menu thread. */
typedef struct MsRow {
    const char *label;
    const char *value;
    const char *comment;
    enum MsKind kind;
} MsRow;

void ms_open(void);
void ms_close(void);
int ms_count(void);
MsRow ms_row(int index);
const char *ms_title(void);
const char *ms_status(void);
enum MsResult ms_activate(int index);
const char *ms_edit_value(void);
enum MsResult ms_commit(const char *utf8);
void ms_cancel_edit(void);
int ms_back(void);

#ifdef __cplusplus
}
#endif
