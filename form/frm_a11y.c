/****************************************************************************
 * Copyright 2026 Henry Catalini Smith                                      *
 *                                                                          *
 * The terms are those of ncurses, see COPYING.                             *
 ****************************************************************************/

/***************************************************************************
* Module frm_a11y                                                          *
* Describe forms to screen readers                                         *
***************************************************************************/

#include "form.priv.h"
#include "nc_a11y.h"

/* The field which the user could not leave, because of what is in it. */
static const FIELD *invalid_field;

#define On_Page(form,field) ((field)->page == (form)->curpage)

/* The columns of the window which a field covers in a row of the form. */
#define In_Row(field,row) \
	((row) >= (field)->frow && (row) < (field)->frow + (field)->rows)
#define End_Col(field) ((field)->fcol + (field)->cols)

/*
 * Forms do not say which label belongs to a field.  Those are either written
 * into the window or fields which cannot be selected.  Both are on the screen,
 * so look there: between the field and the one to its left, or else above it.
 */
static const char *
find_label(const FORM *form, const FIELD *field, struct osc508_tree *tree)
{
  WINDOW *win = Get_Form_Window(form);
  const char *result;
  int left = -getbegx(win);	/* as far as the outer window goes */
  int right = getmaxx(win);
  int above = field->frow - 1;
  int i;

  for (i = 0; i < form->maxfield; ++i)
    {
      const FIELD *other = form->field[i];

      if (other == field || !On_Page(form, other)
	  || Field_Is_Not_Selectable(other))
	continue;
      if (In_Row(other, field->frow))
	{
	  if (End_Col(other) <= field->fcol && End_Col(other) > left)
	    left = End_Col(other);
	  if (other->fcol >= End_Col(field) && other->fcol < right)
	    right = other->fcol;
	}
    }
  result = _nc_a11y_screen_text(tree, win, field->frow, left, field->fcol);
  if (result != NULL)
    return result;

  for (i = 0; i < form->maxfield; ++i)
    {
      const FIELD *other = form->field[i];

      if (On_Page(form, other) && Field_Is_Selectable(other)
	  && In_Row(other, above)
	  && other->fcol < right && End_Col(other) > field->fcol)
	return NULL;		/* that is a field rather than a label */
    }
  return _nc_a11y_screen_text(tree, win, above, field->fcol, right);
}

/* Get a character of a field, or -1 if it is the rest of a wide one. */
static long
get_cell(const FORM *form, const FIELD *field, int row, int col)
{
  if (field == form->current && form->w != NULL)
    {				/* its buffer is not up to date */
      const NCURSES_CH_T *cell = &form->w->_line[row].text[col];
      return isWidecExt(*cell) ? -1 : (long)CharOf(*cell);
    }
  else
    {
      const FIELD_CELL *cell = field->buf + row * field->dcols + col;
#if USE_WIDEC_SUPPORT
      return isWidecExt(*cell) ? -1 : (long)CharOf(*cell);
#else
      return UChar(*cell);
#endif
    }
}

/*
 * Copy what is in a field.  Fields are filled with blanks, so leave those out,
 * except where the cursor is behind them.
 */
static void
describe_value(const FORM *form, const FIELD *field,
	       struct osc508_tree *tree, struct osc508_element *result)
{
  bool current = (field == form->current);
  int rows = Single_Line_Field(field) ? 1 : field->drows;
  int last = -1;
  int row, col;
  long count = 0;
  long caret = 0;
  char *buffer;
  char *d;

  for (row = 0; row < rows; ++row)
    {
      for (col = 0; col < field->dcols; ++col)
	{
	  long ch = get_cell(form, field, row, col);
	  if (ch > 0 && ch != C_BLANK && ch != field->pad)
	    last = row;
	}
    }
  if (current && form->currow > last)
    last = form->currow;

  buffer = typeMalloc(char, (last + 1) * (4 * field->dcols + 1) + 1);
  if (buffer == NULL)
    return;
  d = buffer;
  for (row = 0; row <= last; ++row)
    {
      int end = field->dcols;

      while (end > 0)
	{
	  long ch = get_cell(form, field, row, end - 1);
	  if (ch > 0 && ch != C_BLANK && ch != field->pad)
	    break;
	  --end;
	}
      if (current && row == form->currow && end < form->curcol)
	end = form->curcol;
      if (row > 0)
	{
	  *d++ = '\n';
	  ++count;
	}
      for (col = 0; col < end; ++col)
	{
	  long ch = get_cell(form, field, row, col);

	  if (current && row == form->currow && col == form->curcol)
	    caret = count;
	  if (ch < 0)
	    continue;
	  if (ch == 0 || (ch == field->pad && field->pad != C_BLANK))
	    ch = C_BLANK;
	  d = _nc_a11y_put(d, (unsigned long)ch);
	  ++count;
	}
      if (current && row == form->currow && form->curcol >= end)
	caret = count;
    }
  *d = '\0';
  result->value = osc508_text(tree, "%s", buffer);
  if (current)
    osc508_set_selection(result, caret, caret);
  free(buffer);
}

/*
 * If there is nothing above the form, its title may be in its first rows, above
 * the row of labels for the first fields.
 */
static const char *
find_heading(const FORM *form, struct osc508_tree *tree)
{
  WINDOW *win = Get_Form_Window(form);
  const char *result = _nc_a11y_heading(tree, win);
  int first = -1;
  int row;
  int i;

  if (result != NULL)
    return result;
  for (i = 0; i < form->maxfield; ++i)
    {
      const FIELD *field = form->field[i];

      if (On_Page(form, field) && Field_Is_Selectable(field)
	  && (first < 0 || field->frow < first))
	first = field->frow;
    }
  for (row = 0; row < first - 1 && result == NULL; ++row)
    result = _nc_a11y_screen_text(tree, win, row, 0, getmaxx(win));
  return result;
}

static const char *
form_key(struct osc508_tree *tree, const FORM *form, const char *heading)
{
  return osc508_text(tree, "form/%p/%d/%s", (const void *)form,
		     form->curpage, heading ? heading : "");
}

static const char *
field_key(struct osc508_tree *tree, const char *parent, const FIELD *field)
{
  return osc508_text(tree, "%s/%d", parent, field->index);
}

/* A field with fixed choices can be changed without typing. */
enum
{
  NEXT_CHOICE = 1,
  PREV_CHOICE
};

static const struct osc508_custom_action choose[] =
{
  {NEXT_CHOICE, "Next choice"},
  {PREV_CHOICE, "Previous choice"}
};

/* Too many choices would take long to listen to. */
#define MAX_CHOICES 12

/*
 * Say what may be typed into a field, if it has one of a few values or is a
 * number in a range.
 */
static void
describe_type(const FIELD *field, struct osc508_tree *tree,
	      struct osc508_element *result)
{
  long low, high;
  double from, to;

  if (field->type == TYPE_ENUM)
    {
      int count;
      char **choices = _nc_Enum_Choices(field->arg, &count);
      const char *list = NULL;
      int i;

      if (choices == NULL)
	return;
      result->role = OSC508_ROLE_COMBOBOX;
      if (count <= MAX_CHOICES)
	{
	  for (i = 0; i < count; ++i)
	    {
	      const char *choice = _nc_a11y_text(tree, choices[i]);

	      if (choice == NULL)
		continue;
	      list = (list
		      ? osc508_text(tree, "%s, %s", list, choice)
		      : osc508_text(tree, "one of: %s", choice));
	    }
	  result->description = list;
	}
      else
	result->description = osc508_text(tree, "%d choices", count);
      if (!result->readonly)
	{
	  result->custom_actions = choose;
	  result->custom_action_count = SIZEOF(choose);
	}
    }
  else if (field->type == TYPE_INTEGER
	   && _nc_Integer_Range(field->arg, &low, &high))
    {
      result->description = osc508_text(tree, "from %ld to %ld", low, high);
    }
  else if (field->type == TYPE_NUMERIC
	   && _nc_Numeric_Range(field->arg, &from, &to))
    {
      result->description = osc508_text(tree, "from %g to %g", from, to);
    }
}

static void
describe(void *owner, struct osc508_tree *tree, struct osc508_element *root)
{
  const FORM *form = (const FORM *)owner;
  WINDOW *win = Get_Form_Window(form);
  const char *heading = find_heading(form, tree);
  const char *key = form_key(tree, form, heading);
  struct osc508_element *group;
  int i;

  group = osc508_add(tree, root, OSC508_ROLE_GROUP, key);
  group->label = heading;
  osc508_set_bounds(group, getbegx(win), getbegy(win),
		    getmaxx(win), getmaxy(win));

  for (i = 0; i < form->maxfield; ++i)
    {
      const FIELD *field = form->field[i];
      struct osc508_element *result;
      const char *name;

      if (!On_Page(form, field) || Field_Is_Not_Selectable(field))
	continue;
      name = field_key(tree, key, field);
      result = osc508_add(tree, group, OSC508_ROLE_TEXTBOX, name);
      result->label = find_label(form, field, tree);
      result->multiline = !Single_Line_Field(field);
      result->readonly = !Field_Has_Option(field, O_EDIT);
      result->secret = !Field_Has_Option(field, O_PUBLIC);
      /* without O_NULLOK, the field's type also checks it when it is blank */
      result->required = (field->type != NULL
			  && !Field_Has_Option(field, O_NULLOK));
      result->invalid = (field == invalid_field);
      result->actions = OSC508_ACTION_CLICK;
      describe_type(field, tree, result);
      if (!result->secret)
	describe_value(form, field, tree, result);
      osc508_set_bounds(result,
			getbegx(win) + field->fcol, getbegy(win) + field->frow,
			field->cols, field->rows);
      if (field == form->current)
	tree->focus = name;
    }
}

/*---------------------------------------------------------------------------
|   Facility      :  libnform
|   Function      :  void _nc_Say_Choice(const FORM *)
|
|   Description   :  Have screen readers say the choice that is in the current
|                    field now.  They keep quiet when the text of a field
|                    changes without typing.
|
|   Return Values :  -
+--------------------------------------------------------------------------*/
FORM_EXPORT(void)
_nc_Say_Choice(const FORM *form)
{
  const FIELD *field = form->current;
  struct osc508_tree *tree;

  if (Field_Has_Option(field, O_PUBLIC) && (tree = osc508_tree_new()) != NULL)
    {
      struct osc508_element *result = osc508_add(tree, NULL,
						 OSC508_ROLE_TEXTBOX, "choice");
      const char *text;

      describe_value(form, field, tree, result);
      if ((text = _nc_a11y_text(tree, result->value)) != NULL)
	_nc_a11y_announce(text);
      osc508_tree_free(tree);
    }
}

/*
 * Move to the field which a screen reader's user clicked on, or whose value is
 * to be changed.
 */
static void
act(void *owner, const struct osc508_action *action)
{
  FORM *form = (FORM *)owner;
  struct osc508_tree *tree;
  const char *key;
  int i;

  if ((action->name != OSC508_ACTION_CLICK
       && action->name != OSC508_ACTION_CUSTOM)
      || (tree = osc508_tree_new()) == NULL)
    return;
  key = form_key(tree, form, find_heading(form, tree));
  for (i = 0; i < form->maxfield; ++i)
    {
      FIELD *field = form->field[i];

      if (On_Page(form, field) && Field_Is_Selectable(field)
	  && !strcmp(field_key(tree, key, field), action->key))
	{
	  WINDOW *win = Get_Form_Window(form);

	  (void)set_current_field(form, field);
	  if (field == form->current && action->name == OSC508_ACTION_CUSTOM)
	    (void)form_driver(form, ((action->custom_id == PREV_CHOICE)
				     ? REQ_PREV_CHOICE
				     : REQ_NEXT_CHOICE));
	  (void)pos_form_cursor(form);
	  wsyncup(win);
	  wrefresh(form->win ? form->win : win);
	  break;
	}
    }
  osc508_tree_free(tree);
}

static const NC_A11Y_TYPE form_type =
{
  describe, act
};

/*---------------------------------------------------------------------------
|   Facility      :  libnform
|   Function      :  void _nc_Describe_Form(FORM *)
|
|   Description   :  Have a posted form described to screen readers, until
|                    it is unposted.
|
|   Return Values :  -
+--------------------------------------------------------------------------*/
FORM_EXPORT(void)
_nc_Describe_Form(FORM *form)
{
  WINDOW *win = Get_Form_Window(form);

  invalid_field = NULL;
  _nc_a11y_add(form, form->win ? form->win : win, win, &form_type);
}

/*---------------------------------------------------------------------------
|   Facility      :  libnform
|   Function      :  void _nc_Set_Invalid_Field(const FIELD *, bool)
|
|   Description   :  Remember if a field was valid when it last was checked.
|
|   Return Values :  -
+--------------------------------------------------------------------------*/
FORM_EXPORT(void)
_nc_Set_Invalid_Field(const FIELD *field, bool invalid)
{
  if (invalid)
    invalid_field = field;
  else if (invalid_field == field)
    invalid_field = NULL;
}

/* frm_a11y.c ends here */
