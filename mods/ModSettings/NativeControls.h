#pragma once

#ifdef __cplusplus
extern "C" {
#endif

enum { MC_ROWS = 12 };
enum McField {
    MC_TAB_LABEL, MC_TITLE, MC_COMMENT, MC_ROW_TEXT, MC_ROW_VISIBLE, MC_ROW_FOCUSED,
    MC_ROW_VALUE, MC_ROW_VALUE_VISIBLE
};
enum McAction { MC_OPEN, MC_CLOSE, MC_BACK, MC_ACCEPT, MC_SELECT, MC_ADJUST_LEFT, MC_ADJUST_RIGHT, MC_UPDATE, MC_INITIALIZE };

/* Install only on resources created for this pane, before publishing its tree.
   slot is 0..MC_ROWS-1 for row fields/actions and ignored for pane fields/actions. */
int mc_install_binding(void *object, enum McField field, int slot);
int mc_install_action(void *object, enum McAction action, int slot);
/* Associate toolbar/list actions with their own layout. Called before publication. */
void mc_register_pane(void *pane_resource);
int mc_typing_in_pane(void *pane_tag);

#ifdef __cplusplus
}
#endif
