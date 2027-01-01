/****************************************************************************
 * Copyright 2026 Henry Catalini Smith                                      *
 *                                                                          *
 * The terms are those of ncurses, see COPYING.                             *
 ****************************************************************************/

/*
 * Descriptions of menus and forms for screen readers, sent to the terminal with
 * OSC 508.
 *
 * The menu and form libraries register what they have posted.  wgetch() sends
 * the description of whichever one it reads keys for, and keeps the terminal's
 * replies from the application.
 */

#ifndef NC_A11Y_H_incl
#define NC_A11Y_H_incl 1

/*
 * Applications can have a copy of the OSC 508 library of their own, so the one
 * in here goes by other names.
 */
#define osc508_add           _nc_osc508_add
#define osc508_announce      _nc_osc508_announce
#define osc508_byte_index    _nc_osc508_byte_index
#define osc508_clear         _nc_osc508_clear
#define osc508_clip_bounds   _nc_osc508_clip_bounds
#define osc508_close         _nc_osc508_close
#define osc508_code_points   _nc_osc508_code_points
#define osc508_connect_list  _nc_osc508_connect_list
#define osc508_feed          _nc_osc508_feed
#define osc508_format        _nc_osc508_format
#define osc508_new           _nc_osc508_new
#define osc508_next_part     _nc_osc508_next_part
#define osc508_one_line      _nc_osc508_one_line
#define osc508_publish       _nc_osc508_publish
#define osc508_resume        _nc_osc508_resume
#define osc508_set_bounds    _nc_osc508_set_bounds
#define osc508_set_cell      _nc_osc508_set_cell
#define osc508_set_number    _nc_osc508_set_number
#define osc508_set_region    _nc_osc508_set_region
#define osc508_set_selection _nc_osc508_set_selection
#define osc508_set_step      _nc_osc508_set_step
#define osc508_start         _nc_osc508_start
#define osc508_strerror      _nc_osc508_strerror
#define osc508_supported     _nc_osc508_supported
#define osc508_suspend       _nc_osc508_suspend
#define osc508_text          _nc_osc508_text
#define osc508_tree_free     _nc_osc508_tree_free
#define osc508_tree_new      _nc_osc508_tree_new
#define osc508_union_bounds  _nc_osc508_union_bounds
#define osc508_utf8          _nc_osc508_utf8
#define osc508_wanted        _nc_osc508_wanted

#include "osc508.h"

#ifndef OSC508_LIBRARY_ONLY

typedef struct {
    /* Add an element for what was posted to the root, and set the focus. */
    void (*describe) (void *owner, struct osc508_tree *, struct osc508_element *root);
    /* Do what a screen reader asked for. */
    void (*act) (void *owner, const struct osc508_action *);
} NC_A11Y_TYPE;

/* for libmenu and libform */
extern NCURSES_EXPORT(void) _nc_a11y_add (void *owner, WINDOW *win, WINDOW *sub, const NC_A11Y_TYPE *);
extern NCURSES_EXPORT(void) _nc_a11y_remove (void *owner);
extern NCURSES_EXPORT(void) _nc_a11y_use (void *owner);
extern NCURSES_EXPORT(const char *) _nc_a11y_text (struct osc508_tree *, const char *);
extern NCURSES_EXPORT(char *) _nc_a11y_put (char *, unsigned long);
extern NCURSES_EXPORT(const char *) _nc_a11y_screen_text (struct osc508_tree *, WINDOW *, int, int, int);
extern NCURSES_EXPORT(const char *) _nc_a11y_heading (struct osc508_tree *, WINDOW *);
extern NCURSES_EXPORT(void) _nc_a11y_announce (const char *);

/* for wgetch() and endwin() */
#define KEY_A11Y_CSI	(KEY_MAX + 0x1000)	/* far from extended keys */
#define KEY_A11Y_OSC	(KEY_MAX + 0x1001)
#define is_a11y_key(ch)	((ch) == KEY_A11Y_CSI || (ch) == KEY_A11Y_OSC)

extern NCURSES_EXPORT(bool) _nc_a11y_sync (SCREEN *, WINDOW *);
extern NCURSES_EXPORT(TRIES *) _nc_a11y_keys (void);
extern NCURSES_EXPORT(bool) _nc_a11y_start_message (int);
extern NCURSES_EXPORT(bool) _nc_a11y_feed (int);
extern NCURSES_EXPORT(void) _nc_a11y_close (SCREEN *);

#endif /* OSC508_LIBRARY_ONLY */
#endif /* NC_A11Y_H_incl */
