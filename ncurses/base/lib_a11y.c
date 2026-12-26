/****************************************************************************
 * Copyright 2026 Henry Catalini Smith                                      *
 *                                                                          *
 * The terms are those of ncurses, see COPYING.                             *
 ****************************************************************************/

/*
**	lib_a11y.c
**
**	Describe menus and forms to screen readers.
*/

#include <curses.priv.h>
#include <nc_a11y.h>

#define CSI_MESSAGE	"\033[?"
#define OSC_MESSAGE	"\033]508;"

#define MAX_HEADING	5	/* lines of text to look for above a menu */

typedef struct _nc_a11y_posted {
    struct _nc_a11y_posted *next;
    void *owner;
    WINDOW *win;
    WINDOW *sub;
    const NC_A11Y_TYPE *type;
    unsigned long posted_at;	/* these tell what happened first */
    unsigned long used_at;
} POSTED;

static POSTED *posted;		/* the latest first */
static unsigned long clock_ticks;
static POSTED *front;		/* what the application reads keys for */
static POSTED *used;		/* what it does with them */
static struct osc508_client *client;
static SCREEN *client_sp;
static TRIES *only_messages;	/* for windows without keypad() */

/******************************************************************************
 * What is posted
 ******************************************************************************/

NCURSES_EXPORT(void)
_nc_a11y_add(void *owner, WINDOW *win, WINDOW *sub, const NC_A11Y_TYPE * type)
{
    POSTED *p;

    _nc_a11y_remove(owner);
    if ((p = typeCalloc(POSTED, 1)) != NULL) {
	p->owner = owner;
	p->win = win;
	p->sub = sub;
	p->type = type;
	p->posted_at = ++clock_ticks;
	p->next = posted;
	posted = p;
    }
}

NCURSES_EXPORT(void)
_nc_a11y_remove(void *owner)
{
    POSTED **link;

    for (link = &posted; *link != NULL; link = &(*link)->next) {
	POSTED *p = *link;
	if (p->owner == owner) {
	    *link = p->next;
	    if (front == p)
		front = NULL;
	    if (used == p)
		used = NULL;
	    free(p);
	    break;
	}
    }
}

/*
 * The application passed a key on to a menu or form.
 */
NCURSES_EXPORT(void)
_nc_a11y_use(void *owner)
{
    POSTED *p;

    for (p = posted; p != NULL; p = p->next) {
	if (p->owner == owner)
	    p->used_at = ++clock_ticks;
    }
}

static bool
is_within(const WINDOW *win, const WINDOW *outer)
{
    for (; win != NULL; win = win->_parent) {
	if (win == outer)
	    return TRUE;
    }
    return FALSE;
}

/*
 * Find what the application is reading keys for.  If it reads them from some
 * other window, then something else is in front, which nobody has described.
 * Many applications use getch() for everything, though.
 */
static POSTED *
find_front(SCREEN *sp, const WINDOW *win)
{
    POSTED *p;

    for (p = posted; p != NULL; p = p->next) {
	if (win != sp->_stdscr
	    && (is_within(p->win, win)
		|| is_within(p->sub, win)
		|| is_within(win, p->win)))
	    return p;
    }
    return (win == sp->_stdscr) ? posted : NULL;
}

/*
 * With drop-down menus, some applications always read keys from the window of
 * the menu bar.  The one which they last passed a key to has the focus.
 */
static POSTED *
find_used(POSTED * in_front)
{
    POSTED *result = in_front;
    POSTED *p;

    if (in_front != NULL) {
	unsigned long latest = (in_front->used_at > in_front->posted_at
				? in_front->used_at
				: in_front->posted_at);
	for (p = posted; p != NULL; p = p->next) {
	    if (p->used_at > latest) {
		latest = p->used_at;
		result = p;
	    }
	}
    }
    return result;
}

/******************************************************************************
 * Text
 ******************************************************************************/

/* Append a character as UTF-8, which takes up to four bytes. */
NCURSES_EXPORT(char *)
_nc_a11y_put(char *d, unsigned long ch)
{
    if (ch < 32 || (ch >= 127 && ch < 160)) {
	ch = ' ';
    } else if ((ch >= 0xd800 && ch < 0xe000) || ch > 0x10ffff) {
	ch = 0xfffd;
    }
    if (ch < 0x80) {
	*d++ = (char) ch;
    } else if (ch < 0x800) {
	*d++ = (char) (0xc0 | (ch >> 6));
	*d++ = (char) (0x80 | (ch & 0x3f));
    } else if (ch < 0x10000) {
	*d++ = (char) (0xe0 | (ch >> 12));
	*d++ = (char) (0x80 | ((ch >> 6) & 0x3f));
	*d++ = (char) (0x80 | (ch & 0x3f));
    } else {
	*d++ = (char) (0xf0 | (ch >> 18));
	*d++ = (char) (0x80 | ((ch >> 12) & 0x3f));
	*d++ = (char) (0x80 | ((ch >> 6) & 0x3f));
	*d++ = (char) (0x80 | (ch & 0x3f));
    }
    return d;
}

/* Trim blanks from both ends, and reduce those between words to one. */
static void
trim_blanks(char *string)
{
    char *d = string;
    const char *s;

    for (s = string; *s != '\0'; ++s) {
	if (*s != ' ' || (d != string && d[-1] != ' '))
	    *d++ = *s;
    }
    if (d != string && d[-1] == ' ')
	--d;
    *d = '\0';
}

/*
 * Copy a string in the locale's encoding to a tree, on one line.  The result is
 * null if there is nothing in it.
 */
NCURSES_EXPORT(const char *)
_nc_a11y_text(struct osc508_tree *tree, const char *string)
{
    const char *result = NULL;
    size_t have = (string != NULL) ? strlen(string) : 0;
    char *buffer = typeMalloc(char, 4 * have + 1);

    if (buffer != NULL) {
	char *d = buffer;
#if USE_WIDEC_SUPPORT
	mbstate_t state;

	memset(&state, 0, sizeof(state));
	while (have != 0) {
	    wchar_t wide = 0;
	    size_t len = mbrtowc(&wide, string, have, &state);

	    if (len == 0 || len > have) {
		memset(&state, 0, sizeof(state));
		len = 1;
		wide = 0xfffd;
	    }
	    d = _nc_a11y_put(d, (unsigned long) wide);
	    string += len;
	    have -= len;
	}
#else
	for (; have != 0; --have, ++string)
	    d = _nc_a11y_put(d, (UChar(*string) < 128) ? UChar(*string) : 0xfffd);
#endif
	*d = '\0';
	trim_blanks(buffer);
	if (*buffer != '\0')
	    result = osc508_text(tree, "%s", buffer);
	free(buffer);
    }
    return result;
}

/* Read part of a line of a window, without its borders. */
static char *
line_text(const WINDOW *win, int y, int from, int to)
{
    char *result = typeMalloc(char, 4 * (win->_maxx + 1) + 1);

    if (result != NULL) {
	char *d = result;
	int x;

	for (x = (from > 0) ? from : 0; x < to && x <= win->_maxx; ++x) {
	    const NCURSES_CH_T *cell = &win->_line[y].text[x];
	    unsigned long ch = (unsigned long) CharOf(*cell);

	    if (isWidecExt(*cell))
		continue;
	    if ((AttrOf(*cell) & A_ALTCHARSET) || (ch >= 0x2500 && ch < 0x25a0))
		ch = ' ';
	    d = _nc_a11y_put(d, ch);
	}
	*d = '\0';
	trim_blanks(result);
    }
    return result;
}

static const WINDOW *
outer_window(const WINDOW *win)
{
    while (win->_parent != NULL)
	win = win->_parent;
    return win;
}

/*
 * Get what is on a line between two columns, which are relative to a window but
 * can be outside of it, in the one which it is part of.  The result is null if
 * there is nothing there.
 */
NCURSES_EXPORT(const char *)
_nc_a11y_screen_text(struct osc508_tree *tree, WINDOW *win, int y, int from, int to)
{
    const WINDOW *top = outer_window(win);
    const char *result = NULL;
    int left = win->_begx - top->_begx;
    char *line;

    y += win->_begy - top->_begy;
    if (y < 0 || y > top->_maxy)
	return NULL;
    line = line_text(top, y, left + from, left + to);
    if (line != NULL && *line != '\0')
	result = osc508_text(tree, "%s", line);
    free(line);
    return result;
}

/*
 * Menus and forms have no title, but applications often write one above them.
 * Look for it between there and the top of the window which they are in.
 */
NCURSES_EXPORT(const char *)
_nc_a11y_heading(struct osc508_tree *tree, WINDOW *win)
{
    const char *result = NULL;
    const WINDOW *top = outer_window(win);
    int y, first;

    y = win->_begy - top->_begy;
    first = (y > MAX_HEADING) ? y - MAX_HEADING : 0;
    while (--y >= first) {
	char *line = (y <= top->_maxy) ? line_text(top, y, 0, top->_maxx + 1) : NULL;

	if (line != NULL && *line != '\0') {
	    result = ((result != NULL)
		      ? osc508_text(tree, "%s %s", line, result)
		      : osc508_text(tree, "%s", line));
	}
	free(line);
    }
    return result;
}

/******************************************************************************
 * The terminal
 ******************************************************************************/

#if NCURSES_SP_FUNCS
#define flush_screen(sp) NCURSES_SP_NAME(_nc_flush) (sp)
#else
#define flush_screen(sp) _nc_flush()
#endif

static void
on_demand(void *user)
{
    (void) user;		/* wgetch() calls _nc_a11y_sync() next */
}

static void
on_action(void *user, const struct osc508_action *action)
{
    (void) user;
    if (front != NULL)
	front->type->act(front->owner, action);
    if (used != NULL && used != front)
	used->type->act(used->owner, action);
}

static void
open_client(SCREEN *sp)
{
    static bool disabled = FALSE;
    struct osc508_options options;

    if (disabled || !NC_ISATTY(sp->_ofd) || !NC_ISATTY(sp->_ifd))
	return;
    if (getenv("NCURSES_NO_OSC508") != NULL) {
	disabled = TRUE;
	return;
    }
    memset(&options, 0, sizeof(options));
    options.name = "ncurses";
    options.on_demand = on_demand;
    options.on_action = on_action;
    options.text_actions = 1;
    client = osc508_new(sp->_ifd, sp->_ofd, &options);
    if (client != NULL) {
	client_sp = sp;
	(void) _nc_add_to_try(&sp->_keytry, CSI_MESSAGE, KEY_A11Y_CSI);
	(void) _nc_add_to_try(&sp->_keytry, OSC_MESSAGE, KEY_A11Y_OSC);
	if (only_messages == NULL) {
	    (void) _nc_add_to_try(&only_messages, CSI_MESSAGE, KEY_A11Y_CSI);
	    (void) _nc_add_to_try(&only_messages, OSC_MESSAGE, KEY_A11Y_OSC);
	}
	flush_screen(sp);
	osc508_start(client);
    }
}

/*
 * The application is about to wait for a key, so what it wants to show is on
 * the screen.  Describe that, and return true if the terminal may send
 * messages.
 */
NCURSES_EXPORT(bool)
_nc_a11y_sync(SCREEN *sp, WINDOW *win)
{
    if (client == NULL) {
	if (posted == NULL || sp->_notty || !(IsRaw(sp) || IsCbreak(sp)))
	    return FALSE;
	open_client(sp);
    }
    if (client == NULL || client_sp != sp)
	return FALSE;

    front = find_front(sp, win);
    used = find_used(front);
    if (osc508_wanted(client)) {
	flush_screen(sp);
	if (front == NULL) {
	    (void) osc508_clear(client);
	} else {
	    struct osc508_tree *tree = osc508_tree_new();

	    if (tree != NULL) {
		struct osc508_element *root;

		root = osc508_add(tree, NULL, OSC508_ROLE_GENERIC, "screen");
		if (front != used)
		    front->type->describe(front->owner, tree, root);
		used->type->describe(used->owner, tree, root);
		if (osc508_publish(client, tree) != OSC508_OK)
		    (void) osc508_clear(client);
		osc508_tree_free(tree);
	    }
	}
    }
    return TRUE;
}

NCURSES_EXPORT(TRIES *)
_nc_a11y_keys(void)
{
    return only_messages;
}

/* These return true if there is more of the message to read. */
static bool
feed(const char *string, size_t length)
{
    return (client != NULL
	    && osc508_feed(client, string, length) == OSC508_INPUT_PARTIAL);
}

NCURSES_EXPORT(bool)
_nc_a11y_start_message(int key)
{
    const char *start = (key == KEY_A11Y_CSI) ? CSI_MESSAGE : OSC_MESSAGE;
    return feed(start, strlen(start));
}

NCURSES_EXPORT(bool)
_nc_a11y_feed(int ch)
{
    char byte = (char) ch;
    return feed(&byte, 1);
}

/*
 * End the session, while the terminal still is in raw mode.  That reads the
 * terminal's last messages, which would otherwise show up in the shell.  The
 * next wgetch() starts another.
 */
NCURSES_EXPORT(void)
_nc_a11y_close(SCREEN *sp)
{
    if (client != NULL && client_sp == sp) {
	flush_screen(sp);
	osc508_close(client);
	client = NULL;
	client_sp = NULL;
	front = NULL;
	used = NULL;
    }
}
