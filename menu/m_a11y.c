/****************************************************************************
 * Copyright 2026 Henry Catalini Smith                                      *
 *                                                                          *
 * The terms are those of ncurses, see COPYING.                             *
 ****************************************************************************/

/***************************************************************************
* Module m_a11y                                                            *
* Describe menus to screen readers                                         *
***************************************************************************/

#include "menu.priv.h"

/* where an item is on the screen */
#define item_col(menu,win,item) \
	(getbegx(win) + (item)->x * ((menu)->itemlen + (menu)->spc_cols))
#define item_row(menu,win,item) \
	(getbegy(win) + ((item)->y - (menu)->toprow) * (menu)->spc_rows)

#define item_width(menu,win,item) \
	Min((menu)->itemlen, getmaxx(win) - (item_col(menu, win, item) - getbegx(win)))

/*
 * The marks which applications write into the names of items.  Those with an M
 * are on too, in another way, which is not the same as being partly checked.
 */
typedef struct
  {
    enum osc508_state checked;
    const char *more;
    const char *label;
  }
LABEL;

static const struct
  {
    char text[4];
    enum osc508_state checked;
  }
marks[] =
{
  {"[ ]", OSC508_FALSE},
  {"[*]", OSC508_TRUE},
  {"[x]", OSC508_TRUE},
  {"[X]", OSC508_TRUE},
  {"< >", OSC508_FALSE},
  {"<*>", OSC508_TRUE},
  {"<X>", OSC508_TRUE},
  {"<M>", OSC508_TRUE},
  {"-*-", OSC508_TRUE},
  {"-M-", OSC508_TRUE},
  {"{ }", OSC508_FALSE},
  {"{*}", OSC508_TRUE},
  {"{M}", OSC508_TRUE}
};

/*
 * An item has a value of its own, but many applications write "[*]" before its
 * name instead, and an arrow after it if it leads to another menu.
 */
static void
parse_label(struct osc508_tree *tree, const char *string, LABEL * result)
{
  const char *text = _nc_a11y_text(tree, string);
  size_t n, len;

  memset(result, 0, sizeof(*result));
  if (text == NULL)
    return;
  for (n = 0; n < SIZEOF(marks); ++n)
    {
      if (!strncmp(text, marks[n].text, 3) && (text[3] == ' ' || !text[3]))
	{
	  result->checked = marks[n].checked;
	  if (text[1] == 'M')
	    result->more = "module";
	  text += text[3] ? 4 : 3;
	  break;
	}
    }
  len = strlen(text);
  if (len > 4
      && (!strcmp(text + len - 4, "--->") || !strcmp(text + len - 4, "----")))
    {
      const char *submenu = (text[len - 1] == '>') ? "submenu" : "empty submenu";

      result->more = ((result->more != NULL)
		      ? osc508_text(tree, "%s, %s", result->more, submenu)
		      : submenu);
      len -= 4;
      while (len > 0 && text[len - 1] == ' ')
	--len;
    }
  result->label = osc508_text(tree, "%.*s", (int)len, text);
}

/*
 * Applications make new items when something about one changes, so go by the
 * name, and count those which have the same one.
 */
static const char *
item_key(const MENU *menu, const ITEM *item, struct osc508_tree *tree,
	 const char *list_key, const char *label)
{
  int same = 0;
  int i;

  for (i = 0; i < item->index; ++i)
    {
      const ITEM *other = menu->items[i];

      if (other->name.length == item->name.length
	  && !strcmp(other->name.str, item->name.str))
	++same;
    }
  return osc508_text(tree, "%s/%d/%s", list_key, same, label ? label : "");
}

static const char *
menu_key(struct osc508_tree *tree, const MENU *menu, const char *heading)
{
  /* another heading means that this is another menu */
  return osc508_text(tree, "menu/%p/%s", (const void *)menu,
		     heading ? heading : "");
}

/*
 * Applications also use menus for the buttons of a dialog, whose names look like
 * "<Yes>" or "[ Yes ]".
 */
static bool
is_button(const ITEM *item)
{
  const char *s = item->name.str;
  size_t len = item->name.length;

  while (len > 0 && *s == ' ')
    ++s, --len;
  while (len > 0 && s[len - 1] == ' ')
    --len;
  return (len > 3
	  && ((s[0] == '<' && s[len - 1] == '>')
	      || (s[0] == '[' && s[len - 1] == ']')));
}

static bool
is_dialog(const MENU *menu)
{
  int i;

  for (i = 0; i < menu->nitems; ++i)
    {
      if (!is_button(menu->items[i]))
	return FALSE;
    }
  return TRUE;
}

static void
describe_buttons(const MENU *menu, struct osc508_tree *tree,
		 struct osc508_element *dialog, const char *dialog_key)
{
  WINDOW *win = Get_Menu_Window(menu);
  int i;

  for (i = 0; i < menu->nitems; ++i)
    {
      const ITEM *item = menu->items[i];
      const char *key;
      struct osc508_element *result;
      const char *text;

      if (item->y < menu->toprow || item->y >= menu->toprow + menu->arows)
	continue;
      key = item_key(menu, item, tree, dialog_key, item->name.str);
      result = osc508_add(tree, dialog, OSC508_ROLE_BUTTON, key);
      text = _nc_a11y_text(tree, item->name.str);
      if (text != NULL)		/* without the brackets */
	text = osc508_text(tree, "%.*s", (int)strlen(text) - 2, text + 1);
      result->label = _nc_a11y_text(tree, text);
      result->disabled = !(item->opt & O_SELECTABLE);
      result->actions = OSC508_ACTION_CLICK;
      osc508_set_bounds(result, item_col(menu, win, item),
			item_row(menu, win, item), item_width(menu, win, item), 1);
      if (item == menu->curitem)
	tree->focus = key;
    }
}

static struct osc508_element *
describe_item(const MENU *menu, const ITEM *item, struct osc508_tree *tree,
	      struct osc508_element *list, const char *list_key)
{
  struct osc508_element *result;
  const char *key;
  const char *more = NULL;
  WINDOW *win = Get_Menu_Window(menu);
  LABEL label;

  parse_label(tree, item->name.str, &label);
  if ((menu->opt & O_SHOWDESC) && item->description.length)
    more = _nc_a11y_text(tree, item->description.str);

  key = item_key(menu, item, tree, list_key, label.label);
  result = osc508_add(tree, list, OSC508_ROLE_OPTION, key);
  if (more != NULL)
    result->label = (label.label
		     ? osc508_text(tree, "%s, %s", label.label, more)
		     : more);
  else
    result->label = label.label;
  result->description = label.more;

  result->checked = label.checked;
  /* if there can be several values, these are what the user has picked */
  result->selected = OSC508_BOOL((menu->opt & O_ONEVALUE)
				 ? item == menu->curitem
				 : item->value);
  result->disabled = !(item->opt & O_SELECTABLE);
  result->pos = item->index + 1;
  result->size = menu->nitems;
  result->actions = OSC508_ACTION_CLICK;
  osc508_set_bounds(result, item_col(menu, win, item),
		    item_row(menu, win, item), item_width(menu, win, item), 1);
  if (item == menu->curitem)
    tree->focus = key;
  return result;
}

static void
describe(void *owner, struct osc508_tree *tree, struct osc508_element *root)
{
  const MENU *menu = (const MENU *)owner;
  WINDOW *win = Get_Menu_Window(menu);
  const char *heading = _nc_a11y_heading(tree, win);
  const char *key = menu_key(tree, menu, heading);
  struct osc508_element *list;
  int i;

  if (is_dialog(menu))
    {
      list = osc508_add(tree, root, OSC508_ROLE_DIALOG, key);
      list->label = heading;
      describe_buttons(menu, tree, list, key);
      return;
    }

  list = osc508_add(tree, root, OSC508_ROLE_LISTBOX, key);
  list->label = heading;
  list->multiselectable = !(menu->opt & O_ONEVALUE);
  if (menu->rows == 1 && menu->cols > 1)
    list->orientation = OSC508_ORIENTATION_HORIZONTAL;
  osc508_set_bounds(list, getbegx(win), getbegy(win),
		    getmaxx(win), getmaxy(win));

  for (i = 0; i < menu->nitems; ++i)
    {
      const ITEM *item = menu->items[i];
      if (item->y >= menu->toprow && item->y < menu->toprow + menu->arows)
	(void)describe_item(menu, item, tree, list, key);
    }
}

/*
 * Move to the item which a screen reader's user clicked on.  The application
 * finds out when it next asks for the current item.
 */
static void
act(void *owner, const struct osc508_action *action)
{
  MENU *menu = (MENU *)owner;
  struct osc508_tree *tree;
  const char *key;
  int i;

  if (action->name != OSC508_ACTION_CLICK
      || (tree = osc508_tree_new()) == NULL)
    return;
  key = menu_key(tree, menu, _nc_a11y_heading(tree, Get_Menu_Window(menu)));
  for (i = 0; i < menu->nitems; ++i)
    {
      ITEM *item = menu->items[i];
      LABEL label;

      if (item->y < menu->toprow || item->y >= menu->toprow + menu->arows)
	continue;
      parse_label(tree, item->name.str, &label);
      if (is_dialog(menu))
	label.label = item->name.str;
      if (!strcmp(item_key(menu, item, tree, key, label.label), action->key))
	{
	  (void)set_current_item(menu, item);
	  wsyncup(Get_Menu_Window(menu));
	  wrefresh(Get_Menu_UserWin(menu));
	  break;
	}
    }
  osc508_tree_free(tree);
}

static const NC_A11Y_TYPE menu_type =
{
  describe, act
};

/*---------------------------------------------------------------------------
|   Facility      :  libnmenu
|   Function      :  void _nc_Describe_Menu(MENU *)
|
|   Description   :  Have a posted menu described to screen readers, until
|                    it is unposted.
|
|   Return Values :  -
+--------------------------------------------------------------------------*/
MENU_EXPORT(void)
_nc_Describe_Menu(MENU *menu)
{
  _nc_a11y_add(menu, Get_Menu_UserWin(menu), Get_Menu_Window(menu),
	       &menu_type);
}

/* m_a11y.c ends here */
