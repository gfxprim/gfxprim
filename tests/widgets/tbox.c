// SPDX-License-Identifier: GPL-2.1-or-later
/*
 * Copyright (C) 2020-2021 Cyril Hrubis <metan@ucw.cz>
 */

#include <string.h>
#include <widgets/gp_widgets.h>
#include "tst_test.h"
#include "common.h"
#include "bearing_font.h"

static int tbox_new(void)
{
	gp_widget *tbox;
	gp_utf8_pos cur_pos;

	tbox = gp_widget_tbox_new("", 0, 10, 0, NULL, 0);
	if (!tbox) {
		tst_msg("Allocation failure");
		return TST_FAILED;
	}

	cur_pos = gp_widget_tbox_cursor_get(tbox);
	if (cur_pos.chars || cur_pos.bytes) {
		tst_msg("Wrong cursor position %zu %zu expected 0",
		        cur_pos.chars, cur_pos.bytes);
		return TST_FAILED;
	}

	gp_widget_free(tbox);

	return TST_PASSED;
}

static int ev_handler(gp_widget_event *ev)
{
	int *flag = ev->self->priv;

	if (ev->type == GP_WIDGET_EVENT_WIDGET &&
	    ev->sub_type == GP_WIDGET_TBOX_TRIGGER) {
		tst_msg("Got action event");
		*flag = 1;
	}

	return 0;
}

/*
 * Checks that pressing enter triggers widget event handler.
 */
static int tbox_event_action(void)
{
	gp_widget *tbox;
	int flag = 0;

	tbox = gp_widget_tbox_new("", 0, 10, 0, NULL, 0);
	if (!tbox) {
		tst_msg("Allocation failure");
		return TST_FAILED;
	}

	gp_widget_on_event_set(tbox, ev_handler, &flag);

	send_keypress(tbox, GP_KEY_ENTER);

	if (flag)
		return TST_PASSED;

	return TST_FAILED;
}

/*
 * Check that typing inserts text and backspace and delete removes it.
 */
static int tbox_typing(void)
{
	gp_widget *tbox;
	const char *str;

	tbox = gp_widget_tbox_new("", 0, 10, 0, NULL, 0);
	if (!tbox) {
		tst_msg("Allocation failure");
		return TST_FAILED;
	}

	type_string(tbox, "hello world");

	str = gp_widget_tbox_text(tbox);
	if (strcmp(str, "hello world")) {
		tst_msg("Got wrong string: '%s'", str);
		return TST_FAILED;
	}

	send_keypress(tbox, GP_KEY_LEFT);
	send_keypress(tbox, GP_KEY_LEFT);
	send_keypress(tbox, GP_KEY_LEFT);
	send_keypress(tbox, GP_KEY_LEFT);
	send_keypress(tbox, GP_KEY_LEFT);
	send_keypress(tbox, GP_KEY_LEFT);
	send_keypress(tbox, GP_KEY_BACKSPACE);

	str = gp_widget_tbox_text(tbox);
	if (strcmp(str, "hell world")) {
		tst_msg("Got wrong string: '%s'", str);
		return TST_FAILED;
	}

	type_string(tbox, "ish");

	str = gp_widget_tbox_text(tbox);
	if (strcmp(str, "hellish world")) {
		tst_msg("Got wrong string: '%s'", str);
		return TST_FAILED;
	}

	send_keypress(tbox, GP_KEY_DELETE);

	str = gp_widget_tbox_text(tbox);
	if (strcmp(str, "hellishworld")) {
		tst_msg("Got wrong string: '%s'", str);
		return TST_FAILED;
	}

	gp_widget_tbox_clear(tbox);

	str = gp_widget_tbox_text(tbox);
	if (strcmp(str, "")) {
		tst_msg("Got wrong string: '%s'", str);
		return TST_FAILED;
	}

	gp_widget_free(tbox);

	return TST_PASSED;
}

/*
 * Checks that cursor is set properly by gp_widget_tbox_cursor_set()
 */
static int tbox_cursor(void)
{
	gp_widget *tbox;
	const char *str;
	gp_utf8_pos cur_pos;

	tbox = gp_widget_tbox_new("world", 0, 10, 0, NULL, 0);
	if (!tbox) {
		tst_msg("Allocation failure");
		return TST_FAILED;
	}

	cur_pos = gp_widget_tbox_cursor_get(tbox);
	if (cur_pos.chars != 5 || cur_pos.bytes != 5) {
		tst_msg("Wrong cursor position %zu %zu expected 5",
			cur_pos.chars, cur_pos.bytes);
		return TST_FAILED;
	}

	gp_widget_tbox_cursor_set(tbox, -5, GP_SEEK_CUR);

	cur_pos = gp_widget_tbox_cursor_get(tbox);
	if (cur_pos.chars || cur_pos.bytes) {
		tst_msg("Wrong cursor position %zu %zu expected 0",
		        cur_pos.chars, cur_pos.bytes);
		return TST_FAILED;
	}

	type_string(tbox, "hello ");

	cur_pos = gp_widget_tbox_cursor_get(tbox);
	if (cur_pos.chars != 6 || cur_pos.bytes != 6) {
		tst_msg("Wrong cursor position %zu %zu expected 6",
		        cur_pos.chars, cur_pos.bytes);
		return TST_FAILED;
	}

	str = gp_widget_tbox_text(tbox);
	if (strcmp(str, "hello world")) {
		tst_msg("Got wrong string: '%s'", str);
		return TST_FAILED;
	}

	gp_widget_free(tbox);

	return TST_PASSED;
}

/*
 * Check that text is inserted properly by gp_widget_tbox_ins()
 */
static int tbox_ins(void)
{
	gp_widget *tbox;
	const char *str;
	gp_utf8_pos cur_pos;

	tbox = gp_widget_tbox_new("world", 0, 10, 0, NULL, 0);
	if (!tbox) {
		tst_msg("Allocation failure");
		return TST_FAILED;
	}

	gp_widget_tbox_ins(tbox, 0, GP_SEEK_SET, "hello ");
	cur_pos = gp_widget_tbox_cursor_get(tbox);
	if (cur_pos.chars != 11 || cur_pos.bytes != 11) {
		tst_msg("Wrong cursor position %zu %zu expected 11",
		        cur_pos.chars, cur_pos.bytes);
		return TST_FAILED;
	}

	str = gp_widget_tbox_text(tbox);
	if (strcmp(str, "hello world")) {
		tst_msg("Got wrong string: '%s'", str);
		return TST_FAILED;
	}

	gp_widget_tbox_ins(tbox, 0, GP_SEEK_END, "s");
	cur_pos = gp_widget_tbox_cursor_get(tbox);
	if (cur_pos.chars != 12 || cur_pos.bytes != 12) {
		tst_msg("Wrong cursor position %zu %zu expected 12",
		        cur_pos.chars, cur_pos.bytes);
		return TST_FAILED;
	}

	str = gp_widget_tbox_text(tbox);
	if (strcmp(str, "hello worlds")) {
		tst_msg("Got wrong string: '%s'", str);
		return TST_FAILED;
	}

	gp_widget_tbox_cursor_set(tbox, -1, GP_SEEK_CUR);
	gp_widget_tbox_ins(tbox, 0, GP_SEEK_END, " ");

	cur_pos = gp_widget_tbox_cursor_get(tbox);
	if (cur_pos.chars != 11 || cur_pos.bytes != 11) {
		tst_msg("Wrong cursor position %zu %zu expected 11",
		        cur_pos.chars, cur_pos.bytes);
		return TST_FAILED;
	}

	gp_widget_free(tbox);

	return TST_PASSED;
}

/*
 * Checks that text is deleted properly by gp_widget_tbox_del()
 */
static int tbox_del(void)
{
	gp_widget *tbox;
	const char *str;
	gp_utf8_pos cur_pos;

	tbox = gp_widget_tbox_new("hello world", 0, 10, 0, NULL, 0);
	if (!tbox) {
		tst_msg("Allocation failure");
		return TST_FAILED;
	}

	gp_widget_tbox_del(tbox, 0, GP_SEEK_SET, 6);
	cur_pos = gp_widget_tbox_cursor_get(tbox);
	if (cur_pos.chars != 5 || cur_pos.bytes != 5) {
		tst_msg("Wrong cursor position %zu %zu expected 5 '%s'",
		        cur_pos.chars, cur_pos.bytes, gp_widget_tbox_text(tbox));
		return TST_FAILED;
	}

	str = gp_widget_tbox_text(tbox);
	if (strcmp(str, "world")) {
		tst_msg("Got wrong string: '%s'", str);
		return TST_FAILED;
	}

	gp_widget_tbox_cursor_set(tbox, 2, GP_SEEK_SET);
	gp_widget_tbox_del(tbox, 0, GP_SEEK_SET, 100);

	cur_pos = gp_widget_tbox_cursor_get(tbox);
	if (cur_pos.chars || cur_pos.bytes) {
		tst_msg("Wrong cursor position %zu %zu expected 0",
		        cur_pos.chars, cur_pos.bytes);
		return TST_FAILED;
	}

	str = gp_widget_tbox_text(tbox);
	if (strcmp(str, "")) {
		tst_msg("Got wrong string: '%s'", str);
		return TST_FAILED;
	}

	gp_widget_free(tbox);

	return TST_PASSED;
}

/*
 * Checks that buffer is replaced properly by gp_widget_tbox_printf().
 */
static int tbox_printf(void)
{
	gp_widget *tbox;
	const char *str;
	gp_utf8_pos cur_pos;

	tbox = gp_widget_tbox_new("hello world", 0, 10, 0, NULL, 0);
	if (!tbox) {
		tst_msg("Allocation failure");
		return TST_FAILED;
	}

	gp_widget_tbox_printf(tbox, "%i", 666);

	cur_pos = gp_widget_tbox_cursor_get(tbox);
	if (cur_pos.chars != 3 || cur_pos.bytes != 3) {
		tst_msg("Wrong cursor position %zu %zu expected 3",
		        cur_pos.chars, cur_pos.bytes);
		return TST_FAILED;
	}

	str = gp_widget_tbox_text(tbox);
	if (strcmp(str, "666")) {
		tst_msg("Got wrong string: '%s'", str);
		return TST_FAILED;
	}

	gp_widget_free(tbox);

	return TST_PASSED;
}

static int tbox_set(void)
{
	gp_widget *tbox;
	const char *str;
	gp_utf8_pos cur_pos;

	tbox = gp_widget_tbox_new("hello world", 0, 10, 0, NULL, 0);
	if (!tbox) {
		tst_msg("Allocation failure");
		return TST_FAILED;
	}

	gp_widget_tbox_set(tbox, "666");

	cur_pos = gp_widget_tbox_cursor_get(tbox);
	if (cur_pos.chars != 3 || cur_pos.bytes != 3) {
		tst_msg("Wrong cursor position %zu %zu expected 3",
		        cur_pos.chars, cur_pos.bytes);
		return TST_FAILED;
	}

	str = gp_widget_tbox_text(tbox);
	if (strcmp(str, "666")) {
		tst_msg("Got wrong string: '%s'", str);
		return TST_FAILED;
	}

	gp_widget_free(tbox);

	return TST_PASSED;
}

static int tbox_sel_all(void)
{
	gp_widget *tbox;
	gp_utf8_pos cur_pos;

	tbox = gp_widget_tbox_new("hello world", 0, 10, 0, NULL, 0);
	if (!tbox) {
		tst_msg("Allocation failure");
		return TST_FAILED;
	}

	gp_widget_tbox_sel_all(tbox);

	cur_pos = gp_widget_tbox_sel_off(tbox);
	if (cur_pos.chars || cur_pos.bytes) {
		tst_msg("Wrong offset %zu %zu after select all",
		        cur_pos.chars, cur_pos.bytes);
		return TST_FAILED;
	}

	cur_pos = gp_widget_tbox_sel_len(tbox);
	if (cur_pos.chars != 11 || cur_pos.bytes != 11) {
		tst_msg("Wrong lenght %zu %zu after select all",
		        cur_pos.chars, cur_pos.bytes);
		return TST_FAILED;
	}

	cur_pos = gp_widget_tbox_cursor_get(tbox);
	if (cur_pos.chars != 11 || cur_pos.bytes != 11) {
		tst_msg("Wrong cursor %zu %zu after select all",
		        cur_pos.chars, cur_pos.bytes);
		return TST_FAILED;
	}

	return TST_PASSED;
}

static int tbox_sel_set(void)
{
	gp_widget *tbox;
	gp_utf8_pos val;

	tbox = gp_widget_tbox_new("hello world", 0, 10, 0, NULL, 0);
	if (!tbox) {
		tst_msg("Allocation failure");
		return TST_FAILED;
	}

	gp_widget_tbox_sel_set(tbox, -2, GP_SEEK_END, 2);

	val = gp_widget_tbox_sel_off(tbox);
	if (val.chars != 9 || val.bytes != 9) {
		tst_msg("Wrong offset %zu %zu after selection",
			val.chars, val.bytes);
		return TST_FAILED;
	}

	val = gp_widget_tbox_sel_len(tbox);
	if (val.chars != 2 || val.bytes != 2) {
		tst_msg("Wrong lenght %zu %zu after selection",
			val.chars, val.bytes);
		return TST_FAILED;
	}

	val = gp_widget_tbox_cursor_get(tbox);
	if (val.chars != 11 || val.bytes != 11) {
		tst_msg("Wrong cursor %zu %zu after selection",
			val.chars, val.bytes);
		return TST_FAILED;
	}

	return TST_PASSED;
}

/*
 * Test for gp_widget_tbox_sel_del() function.
 */
static int tbox_sel_del(void)
{
	gp_widget *tbox;
	gp_utf8_pos val;
	const char *str;

	tbox = gp_widget_tbox_new("hello world", 0, 10, 0, NULL, 0);
	if (!tbox) {
		tst_msg("Allocation failure");
		return TST_FAILED;
	}

	if (gp_widget_tbox_sel(tbox)) {
		tst_msg("Text selected after tbox was created!");
		return TST_FAILED;
	}

	gp_widget_tbox_sel_set(tbox, -2, GP_SEEK_END, 2);

	gp_widget_tbox_sel_del(tbox);

	if (gp_widget_tbox_sel(tbox)) {
		tst_msg("Selection not cleared after delete!");
		return TST_FAILED;
	}

	str = gp_widget_tbox_text(tbox);
	if (strcmp(str, "hello wor")) {
		tst_msg("Wrong text '%s' after selection delete!", str);
		return TST_FAILED;
	}

	val = gp_widget_tbox_cursor_get(tbox);
	if (val.chars != 9 || val.bytes != 9) {
		tst_msg("Cursor (%zu %zu) not updated after selection delete!",
			val.chars, val.bytes);
		return TST_FAILED;
	}

	return TST_PASSED;
}

/*
 * Check that selection is replaced when we start typing.
 */
static int tbox_sel_keys_ascii(void)
{
	gp_widget *tbox;
	gp_utf8_pos val;
	const char *str;

	tbox = gp_widget_tbox_new("hello world", 0, 10, 0, NULL, 0);
	if (!tbox) {
		tst_msg("Allocation failure");
		return TST_FAILED;
	}

	gp_widget_tbox_sel_set(tbox, 0, GP_SEEK_SET, 5);

	type_string(tbox, "goodbye");

	str = gp_widget_tbox_text(tbox);
	if (strcmp(str, "goodbye world")) {
		tst_msg("Wrong text '%s' after selection delete!", str);
		return TST_FAILED;
	}

	if (gp_widget_tbox_sel(tbox)) {
		tst_msg("Selection not cleared after ascii input!");
		return TST_FAILED;
	}

	val = gp_widget_tbox_cursor_get(tbox);
	if (val.chars != 7 || val.bytes != 7) {
		tst_msg("Wrong cursor position %zu %zu after text input!",
			val.chars, val.bytes);
		return TST_FAILED;
	}

	return TST_PASSED;
}

static int sel_whole_left(gp_widget *tbox)
{
	gp_widget_tbox_cursor_set(tbox, 0, GP_SEEK_END);
	state_press(GP_KEY_LEFT_SHIFT);
	send_keypress(tbox, GP_KEY_HOME);

	if (!gp_widget_tbox_sel(tbox)) {
		tst_msg("Text not selected after KEY_HOME + SHIFT");
		return TST_FAILED;
	}

	state_release(GP_KEY_LEFT_SHIFT);

	tst_msg("Selecting whole buffer from left");

	return TST_PASSED;
}

static int sel_whole_right(gp_widget *tbox)
{
	gp_widget_tbox_cursor_set(tbox, 0, GP_SEEK_SET);
	state_press(GP_KEY_LEFT_SHIFT);
	send_keypress(tbox, GP_KEY_END);

	if (!gp_widget_tbox_sel(tbox)) {
		tst_msg("Text not selected after KEY_END + SHIFT");
		return TST_FAILED;
	}

	state_release(GP_KEY_LEFT_SHIFT);

	tst_msg("Selecting whole buffer from right");

	return TST_PASSED;
}

static int check_cleared(gp_widget *tbox, const char *op, size_t cur_pos)
{
	gp_utf8_pos val;

	if (gp_widget_tbox_sel(tbox)) {
		tst_msg("Selection not cleared by %s!", op);
		return TST_FAILED;
	}

	val = gp_widget_tbox_cursor_get(tbox);
	if (val.chars != cur_pos) {
		tst_msg("Wrong cursor %zu ater %s expected %zu!",
		        val.chars, op, cur_pos);
		return TST_FAILED;
	}

	return TST_PASSED;
}

static int check_selected(gp_widget *tbox, const char *op, size_t sel_off, size_t sel_len)
{
	gp_utf8_pos val;

	val = gp_widget_tbox_sel_off(tbox);
	if (val.chars != sel_off) {
		tst_msg("Wrong selection after %s offset %zu expected %zu",
		        op, val.chars, sel_off);
		return TST_FAILED;
	}

	val = gp_widget_tbox_sel_len(tbox);
	if (val.chars != sel_len) {
		tst_msg("Wrong selection after %s lenght %zu expected %zu",
		        op, val.chars, sel_len);
		return TST_FAILED;
	}

	return TST_PASSED;
}

/*
 * Check that cursor movement clears selection.
 */
static int tbox_sel_keys_clear(void)
{
	gp_widget *tbox;

	tbox = gp_widget_tbox_new("hello world", 0, 10, 0, NULL, 0);
	if (!tbox) {
		tst_msg("Allocation failure");
		return TST_FAILED;
	}

	gp_widget_tbox_sel_set(tbox, 1, GP_SEEK_SET, 1);
	send_keypress(tbox, GP_KEY_LEFT);
	if (check_cleared(tbox, "KEY_LEFT", 1))
		return TST_FAILED;

	gp_widget_tbox_sel_set(tbox, 1, GP_SEEK_SET, 1);
	send_keypress(tbox, GP_KEY_RIGHT);
	if (check_cleared(tbox, "KEY_RIGHT", 2))
		return TST_FAILED;

	gp_widget_tbox_sel_set(tbox, 1, GP_SEEK_SET, 1);
	send_keypress(tbox, GP_KEY_HOME);
	if (check_cleared(tbox, "KEY_HOME", 0))
		return TST_FAILED;

	gp_widget_tbox_sel_set(tbox, 1, GP_SEEK_SET, 1);
	send_keypress(tbox, GP_KEY_END);
	if (check_cleared(tbox, "KEY_END", 11))
		return TST_FAILED;

	gp_widget_tbox_sel_all(tbox);
	gp_widget_tbox_cursor_set(tbox, 5, GP_SEEK_SET);
	if (check_cleared(tbox, "gp_widget_tbox_cursor_set()", 5))
		return TST_FAILED;

	return TST_PASSED;
}

/*
 * Check that functions that modify the buffer clears the selection.
 */
static int tbox_sel_change_clear(void)
{
	gp_widget *tbox;

	tbox = gp_widget_tbox_new("hello world", 0, 10, 0, NULL, 0);
	if (!tbox) {
		tst_msg("Allocation failure");
		return TST_FAILED;
	}

	gp_widget_tbox_sel_all(tbox);
	gp_widget_tbox_printf(tbox, "new text");
	if (check_cleared(tbox, "gp_widget_tbox_printf()", 8))
		return TST_FAILED;

	gp_widget_tbox_sel_all(tbox);
	gp_widget_tbox_ins(tbox, 3, GP_SEEK_SET, "ins");
	if (check_cleared(tbox, "gp_widget_tbox_ins()", 11))
		return TST_FAILED;

	gp_widget_tbox_sel_all(tbox);
	gp_widget_tbox_del(tbox, 3, GP_SEEK_SET, 3);
	if (check_cleared(tbox, "gp_widget_tbox_del()", 8))
		return TST_FAILED;

	gp_widget_tbox_sel_all(tbox);
	gp_widget_tbox_clear(tbox);
	if (check_cleared(tbox, "gp_widget_tbox_clear()", 0))
		return TST_FAILED;

	return TST_PASSED;
}

/*
 * Check that selection is cleared as well when a key to move cursor is pressed
 * but cursor cannot move. In this case the whole buffer is selected and as the
 * cursor can be either at left side of the selection or at a right side of it
 * it cannot move in half of the cases.
 */
static int tbox_sel_keys_clear_end(void)
{
	gp_widget *tbox;

	tbox = gp_widget_tbox_new("hello world", 0, 10, 0, NULL, 0);
	if (!tbox) {
		tst_msg("Allocation failure");
		return TST_FAILED;
	}

	/* Select from left attempt to move left */
	if (sel_whole_left(tbox))
		return TST_FAILED;

	send_keypress(tbox, GP_KEY_LEFT);
	if (check_cleared(tbox, "KEY_LEFT", 0))
		return TST_FAILED;

	if (sel_whole_left(tbox))
		return TST_FAILED;

	send_keypress(tbox, GP_KEY_HOME);
	if (check_cleared(tbox, "KEY_HOME", 0))
		return TST_FAILED;

	/* Select from left attempt to move right */
	if (sel_whole_left(tbox))
		return TST_FAILED;

	send_keypress(tbox, GP_KEY_RIGHT);
	if (check_cleared(tbox, "KEY_RIGHT", 11))
		return TST_FAILED;

	if (sel_whole_left(tbox))
		return TST_FAILED;

	send_keypress(tbox, GP_KEY_END);
	if (check_cleared(tbox, "KEY_END", 11))
		return TST_FAILED;

	/* Select from right attempt to move left */
	if (sel_whole_right(tbox))
		return TST_FAILED;

	send_keypress(tbox, GP_KEY_LEFT);
	if (check_cleared(tbox, "KEY_LEFT", 0))
		return TST_FAILED;

	if (sel_whole_right(tbox))
		return TST_FAILED;

	send_keypress(tbox, GP_KEY_HOME);
	if (check_cleared(tbox, "KEY_HOME", 0))
		return TST_FAILED;

	/* Select from right attempt to move right */
	if (sel_whole_right(tbox))
		return TST_FAILED;

	send_keypress(tbox, GP_KEY_RIGHT);
	if (check_cleared(tbox, "KEY_RIGHT", 11))
		return TST_FAILED;

	if (sel_whole_right(tbox))
		return TST_FAILED;

	send_keypress(tbox, GP_KEY_END);
	if (check_cleared(tbox, "KEY_END", 11))
		return TST_FAILED;

	return TST_PASSED;
}

/*
 * Check that backspace and delete removed selected text.
 */
static int tbox_sel_key_del_backspace(int key)
{
	gp_widget *tbox;
	const char *str;
	gp_utf8_pos val;

	tbox = gp_widget_tbox_new("hello world", 0, 10, 0, NULL, 0);
	if (!tbox) {
		tst_msg("Allocation failure");
		return TST_FAILED;
	}

	gp_widget_tbox_sel_set(tbox, 2, GP_SEEK_SET, 7);
	send_keypress(tbox, key);

	str = gp_widget_tbox_text(tbox);
	if (strcmp(str, "held")) {
		tst_msg("Wrong text '%s' after deleted selection!", str);
		return TST_FAILED;
	}

	val = gp_widget_tbox_cursor_get(tbox);
	if (val.chars != 2 || val.bytes != 2) {
		tst_msg("Wrong cursor position %zu %zu after deleted selection!",
		        val.chars, val.bytes);
		return TST_FAILED;
	}

	return TST_PASSED;
}

static int tbox_sel_key_del(void)
{
	return tbox_sel_key_del_backspace(GP_KEY_DELETE);
}

static int tbox_sel_key_backspace(void)
{
	return tbox_sel_key_del_backspace(GP_KEY_BACKSPACE);
}

/*
 * Check that sequence of SHIFT + LEFT, SHIFT + RIGHT and the other way around
 * actually clears the selection.
 */
static int tbox_sel_key_forth_back(void)
{
	gp_widget *tbox;
	size_t cursor = 5;

	tbox = gp_widget_tbox_new("hello world", 0, 10, 0, NULL, 0);
	if (!tbox) {
		tst_msg("Allocation failure");
		return TST_FAILED;
	}

	gp_widget_tbox_cursor_set(tbox, cursor, GP_SEEK_SET);
	state_press(GP_KEY_LEFT_SHIFT);

	send_keypress(tbox, GP_KEY_LEFT);
	if (check_selected(tbox, "KEY_LEFT", cursor - 1, 1))
		return TST_FAILED;

	send_keypress(tbox, GP_KEY_RIGHT);
	if (check_cleared(tbox, "KEY_RIGHT", cursor))
		return TST_FAILED;

	send_keypress(tbox, GP_KEY_RIGHT);
	if (check_selected(tbox, "KEY_RIGHT", cursor, 1))
		return TST_FAILED;

	send_keypress(tbox, GP_KEY_LEFT);
	if (check_cleared(tbox, "KEY_LEFT", cursor))
		return TST_FAILED;

	return TST_PASSED;
}

/*
 * Checks that comibination of shift+left and shift+end selects from selection
 * starting point not from cursor.
 */
static int tbox_sel_key_left_end(void)
{
	gp_widget *tbox;
	size_t cursor = 5;

	tbox = gp_widget_tbox_new("hello world", 0, 10, 0, NULL, 0);
	if (!tbox) {
		tst_msg("Allocation failure");
		return TST_FAILED;
	}

	gp_widget_tbox_cursor_set(tbox, cursor, GP_SEEK_SET);
	state_press(GP_KEY_LEFT_SHIFT);

	send_keypress(tbox, GP_KEY_LEFT);
	if (check_selected(tbox, "KEY_LEFT", cursor - 1, 1))
		return TST_FAILED;

	send_keypress(tbox, GP_KEY_END);
	if (check_selected(tbox, "KEY_END", cursor, 6))
		return TST_FAILED;

	return TST_PASSED;
}

/*
 * Checks that comibination of shift+left and shift+home extends selection.
 */
static int tbox_sel_key_left_home(void)
{
	gp_widget *tbox;
	size_t cursor = 5;

	tbox = gp_widget_tbox_new("hello world", 0, 10, 0, NULL, 0);
	if (!tbox) {
		tst_msg("Allocation failure");
		return TST_FAILED;
	}

	gp_widget_tbox_cursor_set(tbox, cursor, GP_SEEK_SET);
	state_press(GP_KEY_LEFT_SHIFT);

	send_keypress(tbox, GP_KEY_LEFT);
	if (check_selected(tbox, "KEY_LEFT", cursor - 1, 1))
		return TST_FAILED;

	send_keypress(tbox, GP_KEY_HOME);
	if (check_selected(tbox, "KEY_HOME", 0, cursor))
		return TST_FAILED;

	return TST_PASSED;
}

/*
 * Checks that comibination of shift+right and shift+home selects from selection
 * starting point not from cursor.
 */
static int tbox_sel_key_right_home(void)
{
	gp_widget *tbox;
	size_t cursor = 5;

	tbox = gp_widget_tbox_new("hello world", 0, 10, 0, NULL, 0);
	if (!tbox) {
		tst_msg("Allocation failure");
		return TST_FAILED;
	}

	gp_widget_tbox_cursor_set(tbox, cursor, GP_SEEK_SET);
	state_press(GP_KEY_LEFT_SHIFT);

	send_keypress(tbox, GP_KEY_RIGHT);
	if (check_selected(tbox, "KEY_RIGHT", cursor, 1))
		return TST_FAILED;

	send_keypress(tbox, GP_KEY_HOME);
	if (check_selected(tbox, "KEY_HOME", 0, 5))
		return TST_FAILED;

	return TST_PASSED;
}

/*
 * Checks that comibination of shift+right and shift+end extends selection.
 */
static int tbox_sel_key_right_end(void)
{
	gp_widget *tbox;
	size_t cursor = 5;

	tbox = gp_widget_tbox_new("hello world", 0, 10, 0, NULL, 0);
	if (!tbox) {
		tst_msg("Allocation failure");
		return TST_FAILED;
	}

	gp_widget_tbox_cursor_set(tbox, cursor, GP_SEEK_SET);
	state_press(GP_KEY_LEFT_SHIFT);

	send_keypress(tbox, GP_KEY_RIGHT);
	if (check_selected(tbox, "KEY_RIGHT", cursor, 1))
		return TST_FAILED;

	send_keypress(tbox, GP_KEY_END);
	if (check_selected(tbox, "KEY_END", cursor, 6))
		return TST_FAILED;

	return TST_PASSED;
}

/*
 * Check that Ctrl+a select whole buffer and esc clears the selection.
 */
static int tbox_sel_ctrl_a_esc(void)
{
	gp_widget *tbox;

	tbox = gp_widget_tbox_new("hello world", 0, 10, 0, NULL, 0);
	if (!tbox) {
		tst_msg("Allocation failure");
		return TST_FAILED;
	}

	state_press(GP_KEY_LEFT_CTRL);
	send_keypress(tbox, GP_KEY_A);
	state_release(GP_KEY_LEFT_CTRL);

	if (check_selected(tbox, "KEY_CTRL + KEY_A", 0, 11))
		return TST_FAILED;

	send_keypress(tbox, GP_KEY_ESC);

	if (check_cleared(tbox, "KEY_ESC", 11))
		return TST_FAILED;

	return TST_PASSED;
}

/*
 * Check that when hidden text flag is on text cannot be selected.
 */
static int tbox_hidden_no_sel(void)
{
	gp_widget *tbox;

	tbox = gp_widget_tbox_new("hello world", 0, 10, 0, NULL,
	                          GP_WIDGET_TBOX_HIDDEN);
	if (!tbox) {
		tst_msg("Allocation failure");
		return TST_FAILED;
	}

	gp_widget_tbox_cursor_set(tbox, 2, GP_SEEK_SET);

	state_press(GP_KEY_LEFT_SHIFT);

	send_keypress(tbox, GP_KEY_LEFT);
	if (gp_widget_tbox_sel(tbox)) {
		tst_msg("Hidden text was selected with KEY_LEFT");
		return TST_FAILED;
	}

	send_keypress(tbox, GP_KEY_RIGHT);
	if (gp_widget_tbox_sel(tbox)) {
		tst_msg("Hidden text was selected with KEY_RIGHT");
		return TST_FAILED;
	}

	send_keypress(tbox, GP_KEY_HOME);
	if (gp_widget_tbox_sel(tbox)) {
		tst_msg("Hidden text was selected with KEY_HOME");
		return TST_FAILED;
	}

	send_keypress(tbox, GP_KEY_END);
	if (gp_widget_tbox_sel(tbox)) {
		tst_msg("Hidden text was selected with KEY_END");
		return TST_FAILED;
	}

	gp_widget_tbox_sel_all(tbox);
	if (gp_widget_tbox_sel(tbox)) {
		tst_msg("Hidden text was selected with sel_all()");
		return TST_FAILED;
	}

	gp_widget_tbox_sel_set(tbox, 0, GP_SEEK_SET, 2);
	if (gp_widget_tbox_sel(tbox)) {
		tst_msg("Hidden text was selected with sel_set()");
		return TST_FAILED;
	}

	return TST_PASSED;
}

static int tbox_utf_del(void)
{
	gp_widget *tbox;

	tbox = gp_widget_tbox_new("hello \u00d7", 0, 10, 0, NULL, 0);
	if (!tbox) {
		tst_msg("Allocation failure");
		return TST_FAILED;
	}

	gp_widget_tbox_del(tbox, -1, GP_SEEK_CUR, 1);

	if (strcmp(gp_widget_tbox_text(tbox), "hello ")) {
		tst_msg("Wrong tbox text after deleting utf8 char '%s'",
		        gp_widget_tbox_text(tbox));
		return TST_FAILED;
	}

	return TST_PASSED;
}

static int tbox_utf_del_key(void)
{
	gp_widget *tbox;

	tbox = gp_widget_tbox_new("hello \u00d7!", 0, 10, 0, NULL, 0);
	if (!tbox) {
		tst_msg("Allocation failure");
		return TST_FAILED;
	}

	send_keypress(tbox, GP_KEY_LEFT);
	send_keypress(tbox, GP_KEY_LEFT);
	send_keypress(tbox, GP_KEY_DELETE);

	if (strcmp(gp_widget_tbox_text(tbox), "hello !")) {
		tst_msg("Wrong tbox text after deleting utf8 char '%s'",
		        gp_widget_tbox_text(tbox));
		return TST_FAILED;
	}

	return TST_PASSED;
}

static int tbox_utf_backspace_key(void)
{
	gp_widget *tbox;

	tbox = gp_widget_tbox_new("hello \u00d7!", 0, 10, 0, NULL, 0);
	if (!tbox) {
		tst_msg("Allocation failure");
		return TST_FAILED;
	}

	send_keypress(tbox, GP_KEY_LEFT);
	send_keypress(tbox, GP_KEY_BACKSPACE);

	if (strcmp(gp_widget_tbox_text(tbox), "hello !")) {
		tst_msg("Wrong tbox text after deleting utf8 char '%s'",
		        gp_widget_tbox_text(tbox));
		return TST_FAILED;
	}

	return TST_PASSED;
}

static int clip_handler(gp_backend *self, gp_clipboard *op)
{
	(void) self;

	switch (op->op) {
	case GP_CLIPBOARD_GET:
		op->ret = strdup("world");
	break;
	default:
	break;
	}

	return 0;
}

static gp_backend paste_backend = {
	.name = "Paste backend",
	.clipboard = clip_handler,
};

static int tbox_paste(void)
{
	gp_widget *tbox;

	gp_widgets_backend_set(&paste_backend);

	tbox = gp_widget_tbox_new("hello ", 0, 10, 0, NULL, 0);
	if (!tbox) {
		tst_msg("Allocation failure");
		return TST_FAILED;
	}

	paste_event(tbox);

	if (strcmp(gp_widget_tbox_text(tbox), "hello world")) {
		tst_msg("Wrong tbox text after pasting 'world' '%s'",
		        gp_widget_tbox_text(tbox));
		return TST_FAILED;
	}

	return TST_PASSED;
}

static int tbox_sel_paste(void)
{
	gp_widget *tbox;

	gp_widgets_backend_set(&paste_backend);

	tbox = gp_widget_tbox_new("hello ", 0, 10, 0, NULL, 0);
	if (!tbox) {
		tst_msg("Allocation failure");
		return TST_FAILED;
	}

	gp_widget_tbox_sel_set(tbox, -2, GP_SEEK_END, 2);

	paste_event(tbox);

	if (strcmp(gp_widget_tbox_text(tbox), "hellworld")) {
		tst_msg("Wrong tbox text after pasting 'world' '%s'",
		        gp_widget_tbox_text(tbox));
		return TST_FAILED;
	}

	return TST_PASSED;
}

static int tbox_clear_on_input_paste(void)
{
	gp_widget *tbox;

	gp_widgets_backend_set(&paste_backend);

	tbox = gp_widget_tbox_new("hello ", 0, 10, 0, NULL, 0);
	if (!tbox) {
		tst_msg("Allocation failure");
		return TST_FAILED;
	}

	gp_widget_tbox_clear_on_input(tbox);

	paste_event(tbox);

	if (strcmp(gp_widget_tbox_text(tbox), "world")) {
		tst_msg("Wrong tbox text after pasting 'world' '%s'",
		        gp_widget_tbox_text(tbox));
		return TST_FAILED;
	}

	return TST_PASSED;
}

static int del_ev_handler(gp_widget_event *ev)
{
	int *flag = ev->self->priv;

	if (ev->type == GP_WIDGET_EVENT_WIDGET &&
	    ev->sub_type == GP_WIDGET_TBOX_EDIT) {
		tst_msg("Got delete event");
		*flag = 1;
	}

	return 0;
}

static int tbox_sel_cut(void)
{
	gp_widget *tbox;
	int flag = 0;

	gp_widgets_backend_set(&paste_backend);

	tbox = gp_widget_tbox_new("hello ", 0, 10, 0, NULL, 0);
	if (!tbox) {
		tst_msg("Allocation failure");
		return TST_FAILED;
	}

	gp_widget_on_event_set(tbox, del_ev_handler, &flag);

	gp_widget_tbox_sel_set(tbox, -2, GP_SEEK_END, 2);

	state_press(GP_KEY_LEFT_CTRL);
	send_keypress(tbox, GP_KEY_X);
	state_release(GP_KEY_LEFT_CTRL);

	if (!flag) {
		tst_msg("Edit event not generated!");
		return TST_FAILED;
	}

	if (strcmp(gp_widget_tbox_text(tbox), "hell")) {
		tst_msg("Wrong tbox text after pasting 'world' '%s'",
		        gp_widget_tbox_text(tbox));
		return TST_FAILED;
	}

	return TST_PASSED;
}

static int check_text(gp_widget *tbox, const char *exp, const char *what)
{
	const char *str = gp_widget_tbox_text(tbox);

	if (strcmp(str, exp)) {
		tst_msg("Wrong text '%s' after %s expected '%s'", str, what, exp);
		return 1;
	}

	return 0;
}

static int send_key_handled(gp_widget *tbox, int key)
{
	gp_event ev = {
		.type = GP_EV_KEY,
		.code = GP_EV_KEY_DOWN,
		.key = {.key = key},
		.st = &events_state,
	};

	return gp_widget_ops_event(tbox, &dummy_ctx, &ev);
}

static void commit(gp_widget *tbox, const char *text)
{
	gp_widget_tbox_set(tbox, text);
	gp_widget_tbox_history_commit(tbox);
}

/*
 * Without a history commit just clears the text and up and down are not
 * handled.
 */
static int tbox_history_disabled(void)
{
	gp_widget *tbox;

	tbox = gp_widget_tbox_new("", 0, 10, 0, NULL, 0);
	if (!tbox) {
		tst_msg("Allocation failure");
		return TST_FAILED;
	}

	commit(tbox, "hello");

	if (check_text(tbox, "", "commit"))
		return TST_FAILED;

	if (send_key_handled(tbox, GP_KEY_UP) || send_key_handled(tbox, GP_KEY_DOWN)) {
		tst_msg("Up or down handled without a history");
		return TST_FAILED;
	}

	if (check_text(tbox, "", "up and down"))
		return TST_FAILED;

	gp_widget_free(tbox);

	return TST_PASSED;
}

/*
 * Commited texts are recalled with up and down, the oldest text is dropped
 * when the history is full and down past the newest text restores the edited
 * text.
 */
static int tbox_history(void)
{
	static const struct {
		int key;
		const char *exp;
	} keys[] = {
		{GP_KEY_UP, "d"},
		{GP_KEY_UP, "c"},
		{GP_KEY_UP, "b"},
		/* The oldest text "a" was dropped */
		{GP_KEY_UP, "b"},
		{GP_KEY_DOWN, "c"},
		{GP_KEY_DOWN, "d"},
		{GP_KEY_DOWN, "draft"},
		{GP_KEY_DOWN, "draft"},
		{GP_KEY_UP, "d"},
	};
	gp_widget *tbox;
	size_t i;

	tbox = gp_widget_tbox_new("", 0, 10, 0, NULL, 0);
	if (!tbox) {
		tst_msg("Allocation failure");
		return TST_FAILED;
	}

	gp_widget_tbox_history_set(tbox, 3);

	commit(tbox, "a");
	commit(tbox, "b");
	/* Empty texts are not stored */
	commit(tbox, "");
	commit(tbox, "c");
	commit(tbox, "d");

	gp_widget_tbox_set(tbox, "draft");

	for (i = 0; i < GP_ARRAY_SIZE(keys); i++) {
		if (!send_key_handled(tbox, keys[i].key)) {
			tst_msg("Key %zu not handled", i);
			return TST_FAILED;
		}

		if (check_text(tbox, keys[i].exp, "a key"))
			return TST_FAILED;
	}

	/* The cursor is at the end of the recalled text */
	if (gp_widget_tbox_cursor_get(tbox).chars != 1) {
		tst_msg("Wrong cursor position %zu", gp_widget_tbox_cursor_get(tbox).chars);
		return TST_FAILED;
	}

	/* A recalled and edited text is committed as a new text */
	gp_widget_tbox_append(tbox, "e");
	gp_widget_tbox_history_commit(tbox);

	if (check_text(tbox, "", "commit"))
		return TST_FAILED;

	send_keypress(tbox, GP_KEY_UP);
	if (check_text(tbox, "de", "up after commit"))
		return TST_FAILED;

	send_keypress(tbox, GP_KEY_UP);
	if (check_text(tbox, "d", "second up after commit"))
		return TST_FAILED;

	gp_widget_free(tbox);

	return TST_PASSED;
}

/*
 * A text set by the application while the history is browsed ends the
 * browsing, the down key must not restore the text edited before it.
 */
static int tbox_history_set_text(void)
{
	gp_widget *tbox;
	int i;

	tbox = gp_widget_tbox_new("", 0, 10, 0, NULL, 0);
	if (!tbox) {
		tst_msg("Allocation failure");
		return TST_FAILED;
	}

	gp_widget_tbox_history_set(tbox, 3);

	commit(tbox, "a");
	commit(tbox, "b");

	/* Once with gp_widget_tbox_set() and once with gp_widget_tbox_printf() */
	for (i = 0; i < 2; i++) {
		gp_widget_tbox_set(tbox, "draft");

		send_keypress(tbox, GP_KEY_UP);
		if (check_text(tbox, "b", "up"))
			return TST_FAILED;

		if (i)
			gp_widget_tbox_printf(tbox, "%s", "new");
		else
			gp_widget_tbox_set(tbox, "new");

		/* Not browsing anymore, nothing newer to go to */
		send_keypress(tbox, GP_KEY_DOWN);
		if (check_text(tbox, "new", "down after set"))
			return TST_FAILED;

		/* The set text is the draft now */
		send_keypress(tbox, GP_KEY_UP);
		if (check_text(tbox, "b", "up after set"))
			return TST_FAILED;

		send_keypress(tbox, GP_KEY_DOWN);
		if (check_text(tbox, "new", "down to the draft"))
			return TST_FAILED;
	}

	/* Free while browsing, the draft must not leak */
	send_keypress(tbox, GP_KEY_UP);
	gp_widget_free(tbox);

	return TST_PASSED;
}

static gp_text_style view_font = GP_DEFAULT_TEXT_STYLE;

static gp_widget_render_ctx view_ctx = {
	.pixel_type = GP_PIXEL_RGB888,
	.font = &view_font,
	.font_bold = &view_font,
	.font_mono = &view_font,
	.font_mono_bold = &view_font,
};

static void view_render(gp_widget *tbox)
{
	gp_offset offset = {};

	gp_widget_ops_render(tbox, &offset, &view_ctx, 0);
}

/* Clicks at the left edge of the tbox and returns the cursor position */
static size_t click_left_edge(gp_widget *tbox)
{
	gp_event ev = {
		.type = GP_EV_KEY,
		.code = GP_EV_KEY_DOWN,
		.key = {.key = GP_BTN_LEFT},
		.st = &events_state,
	};

	events_state.cursor_x = 0;
	events_state.cursor_y = 0;

	gp_widget_ops_event(tbox, &view_ctx, &ev);

	return gp_widget_tbox_cursor_get(tbox).chars;
}

/*
 * A text that does not fit scrolls the view to the right, a shorter text
 * set or recalled afterwards has to be shown from the start again.
 */
static int tbox_view_shorter_text(void)
{
	const char *long_text = "0123456789abcdefghijklmnopqrstuvwxyz";
	gp_pixmap *pixmap;
	gp_widget *tbox;
	int ret = TST_FAILED;
	size_t pos;

	pixmap = gp_pixmap_alloc(1000, 100, GP_PIXEL_RGB888);
	if (!pixmap) {
		tst_msg("Pixmap allocation failure");
		return TST_UNTESTED;
	}

	view_ctx.buf = pixmap;

	tbox = gp_widget_tbox_new("", 0, 10, 0, NULL, 0);
	if (!tbox) {
		tst_msg("Allocation failure");
		goto exit;
	}

	tbox->w = gp_text_width(&view_font, GP_TEXT_BOX, "0123456789");
	tbox->h = gp_text_height(&view_font);

	gp_widget_tbox_history_set(tbox, 3);
	commit(tbox, "abc");
	commit(tbox, long_text);

	/* The newest, long text shown with the cursor at the end */
	send_keypress(tbox, GP_KEY_UP);
	view_render(tbox);

	pos = click_left_edge(tbox);
	if (pos == 0) {
		tst_msg("Long text view not scrolled");
		goto exit;
	}

	/* The short text fits and is shown from the start */
	send_keypress(tbox, GP_KEY_UP);
	if (check_text(tbox, "abc", "up"))
		goto exit;

	view_render(tbox);

	pos = click_left_edge(tbox);
	if (pos != 0) {
		tst_msg("Recalled short text view starts at %zu", pos);
		goto exit;
	}

	/* The same for a text set by the application */
	gp_widget_tbox_set(tbox, long_text);
	view_render(tbox);
	gp_widget_tbox_set(tbox, "def");
	view_render(tbox);

	pos = click_left_edge(tbox);
	if (pos != 0) {
		tst_msg("Set short text view starts at %zu", pos);
		goto exit;
	}

	gp_widget_tbox_set(tbox, long_text);
	view_render(tbox);
	gp_widget_tbox_printf(tbox, "%s", "ghi");
	view_render(tbox);

	pos = click_left_edge(tbox);
	if (pos != 0) {
		tst_msg("Printed short text view starts at %zu", pos);
		goto exit;
	}

	ret = TST_PASSED;
exit:
	gp_widget_free(tbox);
	gp_pixmap_free(pixmap);
	return ret;
}

/* Checks that the view is the same as if the text was just set */
static int check_view(gp_widget *tbox, const char *what)
{
	char text[64];
	size_t pos, exp_pos;

	view_render(tbox);
	pos = click_left_edge(tbox);

	snprintf(text, sizeof(text), "%s", gp_widget_tbox_text(tbox));
	gp_widget_tbox_set(tbox, text);
	view_render(tbox);
	exp_pos = click_left_edge(tbox);

	gp_widget_tbox_cursor_set(tbox, 0, GP_SEEK_END);
	view_render(tbox);

	if (pos != exp_pos) {
		tst_msg("View starts at %zu after %s expected %zu", pos, what, exp_pos);
		return 1;
	}

	return 0;
}

/*
 * Deleting the end of a text that does not fit has to keep the tbox full.
 */
static int tbox_view_delete(void)
{
	gp_pixmap *pixmap;
	gp_widget *tbox;
	int i, fail = 0;
	size_t pos;

	pixmap = gp_pixmap_alloc(1000, 100, GP_PIXEL_RGB888);
	if (!pixmap) {
		tst_msg("Pixmap allocation failure");
		return TST_UNTESTED;
	}

	view_ctx.buf = pixmap;

	tbox = gp_widget_tbox_new("0123456789 abcdefghij klmnopqrst uvwxyz", 0, 10, 0, NULL, 0);
	if (!tbox) {
		tst_msg("Allocation failure");
		gp_pixmap_free(pixmap);
		return TST_FAILED;
	}

	tbox->w = gp_text_width(&view_font, GP_TEXT_BOX, "0123456789");
	tbox->h = gp_text_height(&view_font);

	view_render(tbox);

	for (i = 0; i < 3; i++) {
		send_keypress(tbox, GP_KEY_BACKSPACE);
		view_render(tbox);
	}

	fail += check_view(tbox, "backspace");

	gp_widget_tbox_del(tbox, -2, GP_SEEK_END, 2);
	fail += check_view(tbox, "tbox_del()");

	gp_widget_tbox_cursor_set(tbox, -2, GP_SEEK_END);
	send_keypress(tbox, GP_KEY_DELETE);
	send_keypress(tbox, GP_KEY_DELETE);
	fail += check_view(tbox, "delete");

	state_press(GP_KEY_LEFT_CTRL);
	send_keypress(tbox, GP_KEY_BACKSPACE);
	state_release(GP_KEY_LEFT_CTRL);
	fail += check_view(tbox, "ctrl+backspace");

	/* The view does not move when there is a text after the cursor */
	pos = click_left_edge(tbox);
	gp_widget_tbox_cursor_set(tbox, 3, GP_SEEK_CUR);
	send_keypress(tbox, GP_KEY_DELETE);
	view_render(tbox);

	if (click_left_edge(tbox) != pos) {
		tst_msg("View moved after delete in the middle");
		fail++;
	}

	gp_widget_free(tbox);
	gp_pixmap_free(pixmap);

	return fail ? TST_FAILED : TST_PASSED;
}

/*
 * The cursor at the end of a scrolled text and the text itself must not be
 * drawn over the right padding. The cursor is one pixel wide and may touch the
 * first pixel of the padding.
 */
static int tbox_view_padding(void)
{
	const char *text = "tAgejwk]P~1+q$`4pGx'S6";
	gp_widget_render_ctx ctx = view_ctx;
	gp_offset offset = {};
	gp_pixmap *pixmap;
	unsigned int w, y;
	int fail = 0;

	pixmap = gp_pixmap_alloc(200, 40, GP_PIXEL_RGB888);
	if (!pixmap) {
		tst_msg("Pixmap allocation failure");
		return TST_UNTESTED;
	}

	ctx.buf = pixmap;
	ctx.padd = 4;
	ctx.cur_thick = 1;
	ctx.fg_color = 0xffffff;
	ctx.bg_color = 0xffffff;

	for (w = 40; w < 120; w++) {
		gp_widget *tbox = gp_widget_tbox_new(text, 0, 10, 0, NULL, 0);

		tbox->w = w;
		tbox->h = gp_text_ascent(&view_font) + 2 * ctx.padd;
		tbox->focused = 1;
		gp_widget_tbox_cursor_set(tbox, 0, GP_SEEK_END);

		gp_widget_ops_render(tbox, &offset, &ctx, 0);

		for (y = ctx.padd; y < tbox->h - ctx.padd; y++) {
			if (gp_getpixel(pixmap, w - ctx.padd + 1, y) != 0xffffff) {
				tst_msg("Width %u: padding overdrawn", w);
				fail++;
				break;
			}
		}

		gp_widget_free(tbox);
	}

	gp_pixmap_free(pixmap);

	return fail ? TST_FAILED : TST_PASSED;
}

/*
 * Renders a textbox with the bearing_font, selected text is not highlighted.
 */
static void bearing_render(gp_widget *tbox, gp_widget_render_ctx *ctx, gp_pixmap *pixmap)
{
	gp_offset offset = {};

	*ctx = view_ctx;
	ctx->buf = pixmap;
	ctx->font = &bearing_font;
	ctx->padd = 4;
	ctx->fg_color = 0xffffff;
	ctx->bg_color = 0xffffff;
	ctx->sel_color = 0xffffff;

	tbox->w = pixmap->w;
	tbox->h = gp_text_height(&bearing_font) + 2 * ctx->padd;

	gp_fill(pixmap, 0xffffff);
	gp_widget_ops_render(tbox, &offset, ctx, GP_WIDGET_REDRAW);
}

/*
 * A first letter with a negative bearing must not be drawn over the left
 * padding and a click has to match what was drawn.
 */
static int tbox_view_bearing(void)
{
	gp_widget_render_ctx ctx;
	gp_pixmap *pixmap = gp_pixmap_alloc(60, 20, GP_PIXEL_RGB888);
	gp_widget *tbox = gp_widget_tbox_new("jab", 0, 10, 0, NULL, 0);
	gp_coord y;
	int ret = TST_FAILED;

	if (!pixmap || !tbox) {
		tst_msg("Allocation failure");
		goto exit;
	}

	bearing_render(tbox, &ctx, pixmap);

	for (y = ctx.padd; y < (gp_coord)tbox->h - ctx.padd; y++) {
		if (gp_getpixel(pixmap, ctx.padd - 1, y) != 0xffffff) {
			tst_msg("Left padding overdrawn");
			goto exit;
		}
	}

	if (gp_getpixel(pixmap, ctx.padd, ctx.padd) == 0xffffff) {
		tst_msg("The 'j' does not start at the padding");
		goto exit;
	}

	/*
	 * The pen starts two pixels after the padding and the 'j' advance is
	 * six, this is the last pixel that is closer to the start of the 'j'.
	 */
	events_state.cursor_x = ctx.padd + 2 + 6/2 - 1;
	events_state.cursor_y = ctx.padd;

	gp_event ev = {
		.type = GP_EV_KEY,
		.code = GP_EV_KEY_DOWN,
		.key = {.key = GP_BTN_LEFT},
		.st = &events_state,
	};

	gp_widget_ops_event(tbox, &ctx, &ev);
	if (gp_widget_tbox_cursor_get(tbox).chars) {
		tst_msg("Click on the left half of 'j' moved the cursor after it");
		goto exit;
	}

	ret = TST_PASSED;
exit:
	events_state.cursor_x = 0;
	events_state.cursor_y = 0;
	gp_pixmap_free(pixmap);
	gp_widget_free(tbox);
	return ret;
}

/*
 * A selected letter has to be drawn at the same place as a not selected one,
 * regardless of the bearing of the letters around.
 *
 * The 'j' is only at the start, elsewhere it would reach over the previous
 * letter and the selection background is drawn over that part.
 */
static int tbox_view_sel(void)
{
	static const char *const texts[] = {"ab", "ba", "jab"};
	gp_pixmap *plain = gp_pixmap_alloc(80, 20, GP_PIXEL_RGB888);
	gp_pixmap *sel = gp_pixmap_alloc(80, 20, GP_PIXEL_RGB888);
	gp_widget *tbox = gp_widget_tbox_new("", 0, 10, 0, NULL, 0);
	gp_widget_render_ctx ctx;
	unsigned int t, i;
	int fail = 0;

	if (!plain || !sel || !tbox) {
		tst_msg("Allocation failure");
		fail++;
		goto exit;
	}

	for (t = 0; t < GP_ARRAY_SIZE(texts); t++) {
		gp_widget_tbox_set(tbox, texts[t]);
		bearing_render(tbox, &ctx, plain);

		for (i = 0; i < strlen(texts[t]); i++) {
			gp_widget_tbox_sel_set(tbox, i, GP_SEEK_SET, 1);
			bearing_render(tbox, &ctx, sel);

			if (memcmp(plain->pixels, sel->pixels,
			           plain->bytes_per_row * plain->h)) {
				tst_msg("'%s' selected letter %u '%c' moved",
				        texts[t], i, texts[t][i]);
				fail++;
			}
		}
	}

exit:
	gp_pixmap_free(plain);
	gp_pixmap_free(sel);
	gp_widget_free(tbox);
	return fail ? TST_FAILED : TST_PASSED;
}

/*
 * A selection must not survive a change of the text, it could end up after the
 * end of a shorter one.
 */
static int tbox_set_clears_sel(void)
{
	gp_widget *tbox;
	int ret = TST_FAILED;

	tbox = gp_widget_tbox_new("abcdef", 0, 10, 0, NULL, 0);
	if (!tbox) {
		tst_msg("Allocation failure");
		return TST_FAILED;
	}

	gp_widget_tbox_sel_set(tbox, 3, GP_SEEK_SET, 3);
	gp_widget_tbox_set(tbox, "xy");

	if (gp_widget_tbox_sel(tbox)) {
		tst_msg("Selection not cleared by gp_widget_tbox_set()");
		goto exit;
	}

	gp_widget_tbox_sel_set(tbox, 0, GP_SEEK_SET, 2);
	gp_widget_tbox_printf(tbox, "%s", "z");

	if (gp_widget_tbox_sel(tbox)) {
		tst_msg("Selection not cleared by gp_widget_tbox_printf()");
		goto exit;
	}

	ret = TST_PASSED;
exit:
	gp_widget_free(tbox);
	return ret;
}

/*
 * Resizing the history keeps the newest texts, size 0 disables it.
 */
static int tbox_history_resize(void)
{
	gp_widget *tbox;

	tbox = gp_widget_tbox_new("", 0, 10, 0, NULL, 0);
	if (!tbox) {
		tst_msg("Allocation failure");
		return TST_FAILED;
	}

	gp_widget_tbox_history_set(tbox, 3);

	commit(tbox, "a");
	commit(tbox, "b");
	commit(tbox, "c");

	gp_widget_tbox_history_set(tbox, 2);

	send_keypress(tbox, GP_KEY_UP);
	send_keypress(tbox, GP_KEY_UP);
	send_keypress(tbox, GP_KEY_UP);
	if (check_text(tbox, "b", "shrinking"))
		return TST_FAILED;

	gp_widget_tbox_clear(tbox);
	gp_widget_tbox_history_set(tbox, 4);
	commit(tbox, "d");

	send_keypress(tbox, GP_KEY_UP);
	send_keypress(tbox, GP_KEY_UP);
	send_keypress(tbox, GP_KEY_UP);
	send_keypress(tbox, GP_KEY_UP);
	if (check_text(tbox, "b", "growing"))
		return TST_FAILED;

	gp_widget_tbox_clear(tbox);
	gp_widget_tbox_history_set(tbox, 0);

	if (send_key_handled(tbox, GP_KEY_UP)) {
		tst_msg("Up handled with the history disabled");
		return TST_FAILED;
	}

	gp_widget_free(tbox);

	return TST_PASSED;
}

static int tbox_history_json(void)
{
	gp_widget *tbox;

	tbox = gp_widget_from_json_str(
		"{\"info\": {\"version\": 1, \"license\": \"GPL-2.1-or-later\"},\n"
		" \"layout\": {\"type\": \"tbox\", \"len\": 10, \"history\": 2}}",
		NULL, NULL);

	if (!tbox) {
		tst_msg("Failed to load JSON");
		return TST_FAILED;
	}

	commit(tbox, "a");
	commit(tbox, "b");
	commit(tbox, "c");

	send_keypress(tbox, GP_KEY_UP);
	send_keypress(tbox, GP_KEY_UP);
	send_keypress(tbox, GP_KEY_UP);
	if (check_text(tbox, "b", "up"))
		return TST_FAILED;

	gp_widget_free(tbox);

	return TST_PASSED;
}

struct completion_state {
	int cnt;
	long dir;
	/* Text to insert on completion */
	const char *ins;
	/* Value returned from the handler */
	int ret;
};

static int completion_handler(gp_widget_event *ev)
{
	struct completion_state *st = ev->self->priv;

	if (ev->type != GP_WIDGET_EVENT_WIDGET ||
	    ev->sub_type != GP_WIDGET_TBOX_COMPLETION)
		return 0;

	st->cnt++;
	st->dir = ev->val;

	if (st->ins)
		gp_widget_tbox_append(ev->self, st->ins);

	return st->ret;
}

/*
 * Sends tab and checks the result, the alert is checked by the redraw it
 * requests, that is only valid when the handler does not modify the text.
 */
static int check_tab(gp_widget *tbox, struct completion_state *st,
                     int exp_handled, int exp_cnt, long exp_dir,
                     int exp_redraw, const char *what)
{
	int handled;

	tbox->redraw = 0;

	handled = send_key_handled(tbox, GP_KEY_TAB);

	if (handled != exp_handled) {
		tst_msg("%s: tab handled=%i expected %i", what, handled, exp_handled);
		return 1;
	}

	if (st->cnt != exp_cnt) {
		tst_msg("%s: completion event sent %i times expected %i", what, st->cnt, exp_cnt);
		return 1;
	}

	if (st->dir != exp_dir) {
		tst_msg("%s: completion dir %li expected %li", what, st->dir, exp_dir);
		return 1;
	}

	if (tbox->redraw != exp_redraw) {
		tst_msg("%s: redraw=%i expected %i", what, tbox->redraw, exp_redraw);
		return 1;
	}

	return 0;
}

/*
 * Tab sends the completion event only when the completion is enabled, then the
 * key is always handled and non-zero from the handler shows an alert.
 */
static int tbox_completion(void)
{
	struct completion_state st = {};
	gp_widget *tbox;
	int ret = TST_FAILED;

	tbox = gp_widget_tbox_new("ab", 0, 10, 0, NULL, 0);
	if (!tbox) {
		tst_msg("Allocation failure");
		return TST_FAILED;
	}

	gp_widget_on_event_set(tbox, completion_handler, &st);

	if (check_tab(tbox, &st, 0, 0, 0, 0, "disabled"))
		goto exit;

	if (tbox->accepts_tab) {
		tst_msg("accepts_tab set by default");
		goto exit;
	}

	gp_widget_tbox_completion_set(tbox, 1);
	if (!tbox->accepts_tab) {
		tst_msg("accepts_tab not set");
		goto exit;
	}

	if (check_tab(tbox, &st, 1, 1, 1, 0, "nothing to complete"))
		goto exit;

	st.ret = 1;
	if (check_tab(tbox, &st, 1, 2, 1, 1, "no completion"))
		goto exit;

	if (check_text(tbox, "ab", "no completion"))
		goto exit;

	st.ret = 0;
	st.ins = "x";
	if (check_tab(tbox, &st, 1, 3, 1, 1, "tab"))
		goto exit;

	state_press(GP_KEY_LEFT_SHIFT);
	if (check_tab(tbox, &st, 1, 4, -1, 1, "shift+tab")) {
		state_release(GP_KEY_LEFT_SHIFT);
		goto exit;
	}
	state_release(GP_KEY_LEFT_SHIFT);

	if (check_text(tbox, "abxx", "completion"))
		goto exit;

	gp_widget_tbox_completion_set(tbox, 0);
	if (tbox->accepts_tab) {
		tst_msg("accepts_tab not cleared");
		goto exit;
	}

	if (check_tab(tbox, &st, 0, 4, -1, 0, "disabled again"))
		goto exit;

	ret = TST_PASSED;
exit:
	gp_widget_free(tbox);
	return ret;
}

static int tbox_completion_json(void)
{
	gp_widget *tbox, *tbox_off;
	int ret = TST_FAILED;

	tbox = gp_widget_from_json_str(
		"{\"info\": {\"version\": 1, \"license\": \"GPL-2.1-or-later\"},\n"
		" \"layout\": {\"type\": \"tbox\", \"len\": 10, \"completion\": true}}",
		NULL, NULL);

	tbox_off = gp_widget_from_json_str(
		"{\"info\": {\"version\": 1, \"license\": \"GPL-2.1-or-later\"},\n"
		" \"layout\": {\"type\": \"tbox\", \"len\": 10, \"completion\": false}}",
		NULL, NULL);

	if (!tbox || !tbox_off) {
		tst_msg("Failed to load JSON");
		goto exit;
	}

	if (!tbox->accepts_tab) {
		tst_msg("Completion not enabled from JSON");
		goto exit;
	}

	if (tbox_off->accepts_tab) {
		tst_msg("Completion enabled with \"completion\": false");
		goto exit;
	}

	ret = TST_PASSED;
exit:
	gp_widget_free(tbox);
	gp_widget_free(tbox_off);
	return ret;
}

/*
 * Sends a key that produces a character, e.g. a space, as the backends do.
 */
static void send_utf_keypress(gp_widget *widget, int value, uint32_t utf)
{
	gp_event ev_down = {
		.type = GP_EV_KEY,
		.code = GP_EV_KEY_DOWN,
		.key = {.key = value, .utf = utf},
		.st = &events_state,
	};

	gp_event ev_up = {
		.type = GP_EV_KEY,
		.code = GP_EV_KEY_UP,
		.key = {.key = value},
		.st = &events_state,
	};

	gp_widget_ops_event(widget, &dummy_ctx, &ev_down);
	gp_widget_ops_event(widget, &dummy_ctx, &ev_up);
}

static int check_cursor(gp_widget *tbox, const char *op, size_t chars, size_t bytes)
{
	gp_utf8_pos val = gp_widget_tbox_cursor_get(tbox);

	if (val.chars != chars || val.bytes != bytes) {
		tst_msg("Wrong cursor %zu %zu after %s expected %zu %zu",
		        val.chars, val.bytes, op, chars, bytes);
		return TST_FAILED;
	}

	return TST_PASSED;
}

/*
 * Space typed while the shift is still held after a ')' is a space, it used
 * to select the word before the cursor.
 */
static int tbox_shift_space(void)
{
	gp_widget *tbox;
	int ret = TST_FAILED;

	tbox = gp_widget_tbox_new("", 0, 10, 0, NULL, 0);
	if (!tbox) {
		tst_msg("Allocation failure");
		return TST_FAILED;
	}

	type_string(tbox, "a (b)");

	state_press(GP_KEY_LEFT_SHIFT);
	send_utf_keypress(tbox, GP_KEY_SPACE, ' ');
	state_release(GP_KEY_LEFT_SHIFT);

	if (gp_widget_tbox_sel(tbox)) {
		tst_msg("Text selected by shift+space");
		goto exit;
	}

	type_string(tbox, "c");

	if (check_text(tbox, "a (b) c", "shift+space"))
		goto exit;

	ret = TST_PASSED;
exit:
	gp_widget_free(tbox);
	return ret;
}

/*
 * Sends the key the way the main loop does, i.e. including the focus handling.
 */
static void send_input_key(gp_widget *layout, int key)
{
	gp_event ev = {
		.type = GP_EV_KEY,
		.code = GP_EV_KEY_DOWN,
		.key = {.key = key},
		.st = &events_state,
	};

	gp_widget_input_event(layout, &dummy_ctx, &ev);
}

static int word_move(gp_widget *tbox, int key, int shift, size_t chars, size_t bytes)
{
	const char *op = key == GP_KEY_LEFT ? "ctrl+left" : "ctrl+right";

	state_press(GP_KEY_LEFT_CTRL);
	if (shift)
		state_press(GP_KEY_LEFT_SHIFT);

	send_input_key(tbox, key);

	state_release(GP_KEY_LEFT_CTRL);
	if (shift)
		state_release(GP_KEY_LEFT_SHIFT);

	return check_cursor(tbox, op, chars, bytes);
}

/*
 * Ctrl+left and ctrl+right move to the start of a word and stop at the same
 * positions.
 */
static int tbox_word_move(void)
{
	gp_widget *tbox;
	int ret = TST_FAILED;

	tbox = gp_widget_tbox_new("foo bar  baz", 0, 10, 0, NULL, 0);
	if (!tbox) {
		tst_msg("Allocation failure");
		return TST_FAILED;
	}

	gp_widget_tbox_cursor_set(tbox, 0, GP_SEEK_END);

	if (word_move(tbox, GP_KEY_LEFT, 0, 9, 9) ||
	    word_move(tbox, GP_KEY_LEFT, 0, 4, 4) ||
	    word_move(tbox, GP_KEY_LEFT, 0, 0, 0) ||
	    word_move(tbox, GP_KEY_LEFT, 0, 0, 0) ||
	    word_move(tbox, GP_KEY_RIGHT, 0, 4, 4) ||
	    word_move(tbox, GP_KEY_RIGHT, 0, 9, 9) ||
	    word_move(tbox, GP_KEY_RIGHT, 0, 12, 12) ||
	    word_move(tbox, GP_KEY_RIGHT, 0, 12, 12))
		goto exit;

	/* From the middle of a word */
	gp_widget_tbox_cursor_set(tbox, 5, GP_SEEK_SET);
	if (word_move(tbox, GP_KEY_LEFT, 0, 4, 4))
		goto exit;

	gp_widget_tbox_cursor_set(tbox, 5, GP_SEEK_SET);
	if (word_move(tbox, GP_KEY_RIGHT, 0, 9, 9))
		goto exit;

	/* A selection is cleared */
	gp_widget_tbox_sel_set(tbox, 4, GP_SEEK_SET, 3);
	if (word_move(tbox, GP_KEY_LEFT, 0, 4, 4) ||
	    check_cleared(tbox, "ctrl+left", 4))
		goto exit;

	ret = TST_PASSED;
exit:
	gp_widget_free(tbox);
	return ret;
}

/*
 * Words are counted in characters, not bytes and the delimiters are the same
 * as for the double-click selection.
 */
static int tbox_word_move_utf(void)
{
	gp_widget *tbox;
	int ret = TST_FAILED;

	tbox = gp_widget_tbox_new("žluťoučký kůň", 0, 10, 0, NULL, 0);
	if (!tbox) {
		tst_msg("Allocation failure");
		return TST_FAILED;
	}

	gp_widget_tbox_cursor_set(tbox, 0, GP_SEEK_END);

	if (word_move(tbox, GP_KEY_LEFT, 0, 10, 14) ||
	    word_move(tbox, GP_KEY_LEFT, 0, 0, 0) ||
	    word_move(tbox, GP_KEY_RIGHT, 0, 10, 14))
		goto exit;

	gp_widget_free(tbox);

	tbox = gp_widget_tbox_new("/usr/local/bin", 0, 10, 0, NULL, GP_WIDGET_TBOX_PATH);
	if (!tbox) {
		tst_msg("Allocation failure");
		return TST_FAILED;
	}

	gp_widget_tbox_cursor_set(tbox, 0, GP_SEEK_END);

	if (word_move(tbox, GP_KEY_LEFT, 0, 11, 11) ||
	    word_move(tbox, GP_KEY_LEFT, 0, 5, 5) ||
	    word_move(tbox, GP_KEY_LEFT, 0, 1, 1) ||
	    word_move(tbox, GP_KEY_LEFT, 0, 0, 0) ||
	    word_move(tbox, GP_KEY_RIGHT, 0, 1, 1) ||
	    word_move(tbox, GP_KEY_RIGHT, 0, 5, 5) ||
	    word_move(tbox, GP_KEY_RIGHT, 0, 11, 11))
		goto exit;

	ret = TST_PASSED;
exit:
	gp_widget_free(tbox);
	return ret;
}

/*
 * Ctrl+shift+left and ctrl+shift+right extend the selection a word at a time,
 * the selection end the cursor is not at stays.
 */
static int tbox_word_sel(void)
{
	gp_widget *tbox;
	int ret = TST_FAILED;

	tbox = gp_widget_tbox_new("foo bar  baz", 0, 10, 0, NULL, 0);
	if (!tbox) {
		tst_msg("Allocation failure");
		return TST_FAILED;
	}

	gp_widget_tbox_cursor_set(tbox, 0, GP_SEEK_END);

	if (word_move(tbox, GP_KEY_LEFT, 1, 9, 9) ||
	    check_selected(tbox, "ctrl+shift+left", 9, 3) ||
	    word_move(tbox, GP_KEY_LEFT, 1, 4, 4) ||
	    check_selected(tbox, "ctrl+shift+left", 4, 8) ||
	    word_move(tbox, GP_KEY_RIGHT, 1, 9, 9) ||
	    check_selected(tbox, "ctrl+shift+right", 9, 3) ||
	    word_move(tbox, GP_KEY_RIGHT, 1, 12, 12))
		goto exit;

	if (gp_widget_tbox_sel(tbox)) {
		tst_msg("Selection not empty after moving back to its start");
		goto exit;
	}

	/* Over the anchor */
	gp_widget_tbox_cursor_set(tbox, 4, GP_SEEK_SET);
	if (word_move(tbox, GP_KEY_LEFT, 1, 0, 0) ||
	    word_move(tbox, GP_KEY_RIGHT, 1, 4, 4))
		goto exit;

	if (gp_widget_tbox_sel(tbox)) {
		tst_msg("Selection not empty after moving back to its start");
		goto exit;
	}

	if (word_move(tbox, GP_KEY_RIGHT, 1, 9, 9) ||
	    check_selected(tbox, "ctrl+shift+right", 4, 5))
		goto exit;

	/* Over the anchor in the middle of a word */
	gp_widget_tbox_cursor_set(tbox, 5, GP_SEEK_SET);
	if (word_move(tbox, GP_KEY_LEFT, 1, 4, 4) ||
	    check_selected(tbox, "ctrl+shift+left", 4, 1) ||
	    word_move(tbox, GP_KEY_RIGHT, 1, 9, 9) ||
	    check_selected(tbox, "ctrl+shift+right", 5, 4))
		goto exit;

	ret = TST_PASSED;
exit:
	gp_widget_free(tbox);
	return ret;
}

/*
 * Ctrl+left and ctrl+right stay in the textbox even if there is nowhere to move
 * the cursor, ctrl+down moves the focus out.
 */
static int tbox_word_focus(void)
{
	gp_widget *grid, *tbox, *right, *down;
	int ret = TST_FAILED;

	grid = gp_widget_grid_new(2, 2, 0);
	tbox = gp_widget_tbox_new("foo", 0, 10, 0, NULL, 0);
	right = gp_widget_button_new("right", GP_BUTTON_LABEL);
	down = gp_widget_button_new("down", GP_BUTTON_LABEL);
	if (!grid || !tbox || !right || !down) {
		tst_msg("Allocation failure");
		return TST_FAILED;
	}

	gp_widget_grid_put(grid, 0, 0, tbox);
	gp_widget_grid_put(grid, 1, 0, right);
	gp_widget_grid_put(grid, 0, 1, down);

	gp_widget_ops_render_focus(grid, GP_FOCUS_NEXT);
	gp_widget_tbox_cursor_set(tbox, 0, GP_SEEK_END);

	state_press(GP_KEY_LEFT_CTRL);

	send_input_key(grid, GP_KEY_RIGHT);
	if (!tbox->focused || right->focused) {
		tst_msg("Ctrl+right moved the focus out of the textbox");
		goto exit;
	}

	send_input_key(grid, GP_KEY_DOWN);
	if (tbox->focused || !down->focused) {
		tst_msg("Ctrl+down did not move the focus");
		goto exit;
	}

	ret = TST_PASSED;
exit:
	state_release(GP_KEY_LEFT_CTRL);
	gp_widget_free(grid);
	return ret;
}

static int word_del(gp_widget *tbox, int key, const char *exp, size_t cur)
{
	const char *op = key == GP_KEY_BACKSPACE ? "ctrl+backspace" : "ctrl+delete";

	state_press(GP_KEY_LEFT_CTRL);
	send_input_key(tbox, key);
	state_release(GP_KEY_LEFT_CTRL);

	if (check_text(tbox, exp, op))
		return TST_FAILED;

	return check_cursor(tbox, op, cur, cur);
}

/*
 * Ctrl+backspace deletes to the start of a word, ctrl+delete to the start
 * of the next one and both delete the selection if there is one.
 */
static int tbox_word_del(void)
{
	gp_widget *tbox;
	int ret = TST_FAILED;

	tbox = gp_widget_tbox_new("foo bar  baz", 0, 10, 0, NULL, 0);
	if (!tbox) {
		tst_msg("Allocation failure");
		return TST_FAILED;
	}

	gp_widget_tbox_cursor_set(tbox, 0, GP_SEEK_END);

	if (word_del(tbox, GP_KEY_BACKSPACE, "foo bar  ", 9) ||
	    word_del(tbox, GP_KEY_BACKSPACE, "foo ", 4))
		goto exit;

	gp_widget_tbox_cursor_set(tbox, 0, GP_SEEK_SET);

	if (word_del(tbox, GP_KEY_DELETE, "", 0) ||
	    word_del(tbox, GP_KEY_DELETE, "", 0) ||
	    word_del(tbox, GP_KEY_BACKSPACE, "", 0))
		goto exit;

	gp_widget_tbox_set(tbox, "foo bar baz");
	gp_widget_tbox_cursor_set(tbox, 0, GP_SEEK_SET);

	if (word_del(tbox, GP_KEY_DELETE, "bar baz", 0))
		goto exit;

	gp_widget_tbox_set(tbox, "foo bar baz");
	gp_widget_tbox_sel_set(tbox, 4, GP_SEEK_SET, 2);

	if (word_del(tbox, GP_KEY_BACKSPACE, "foo r baz", 4))
		goto exit;

	ret = TST_PASSED;
exit:
	gp_widget_free(tbox);
	return ret;
}

/*
 * Words are not revealed in a hidden textbox, the whole text is a word and is
 * not selected.
 */
static int tbox_hidden_word(void)
{
	gp_widget *tbox;
	int ret = TST_FAILED;

	tbox = gp_widget_tbox_new("hello world", 0, 10, 0, NULL,
	                          GP_WIDGET_TBOX_HIDDEN);
	if (!tbox) {
		tst_msg("Allocation failure");
		return TST_FAILED;
	}

	gp_widget_tbox_cursor_set(tbox, 8, GP_SEEK_SET);

	if (word_move(tbox, GP_KEY_LEFT, 1, 0, 0))
		goto exit;

	if (gp_widget_tbox_sel(tbox)) {
		tst_msg("Hidden text was selected with ctrl+shift+left");
		goto exit;
	}

	if (word_move(tbox, GP_KEY_RIGHT, 0, 11, 11))
		goto exit;

	gp_widget_tbox_cursor_set(tbox, 8, GP_SEEK_SET);

	if (word_del(tbox, GP_KEY_BACKSPACE, "rld", 0))
		goto exit;

	ret = TST_PASSED;
exit:
	gp_widget_free(tbox);
	return ret;
}

const struct tst_suite tst_suite = {
	.suite_name = "tbox testsuite",
	.tests = {
		{.name = "tbox new free",
		 .tst_fn = tbox_new,
		 .flags = TST_CHECK_MALLOC},

		{.name = "tbox event action",
		 .tst_fn = tbox_event_action},

		{.name = "tbox typing",
		 .tst_fn = tbox_typing},

		{.name = "tbox cursor",
		 .tst_fn = tbox_cursor},

		{.name = "tbox insert",
		 .tst_fn = tbox_ins},

		{.name = "tbox delete",
		 .tst_fn = tbox_del},

		{.name = "tbox printf",
		 .tst_fn = tbox_printf},

		{.name = "tbox set",
		 .tst_fn = tbox_set},

		{.name = "tbox sel all",
		 .tst_fn = tbox_sel_all},

		{.name = "tbox sel set",
		 .tst_fn = tbox_sel_set},

		{.name = "tbox sel del",
		 .tst_fn = tbox_sel_del},

		{.name = "tbox sel keys ascii",
		 .tst_fn = tbox_sel_keys_ascii},

		{.name = "tbox sel keys clear",
		 .tst_fn = tbox_sel_keys_clear},

		{.name = "tbox sel change clear",
		 .tst_fn = tbox_sel_change_clear},

		{.name = "tbox sel keys clear end",
		 .tst_fn = tbox_sel_keys_clear_end},

		{.name = "tbox sel ctrl a + esc",
		 .tst_fn = tbox_sel_ctrl_a_esc},

		{.name = "tbox sel key del",
		 .tst_fn = tbox_sel_key_del},

		{.name = "tbox sel key backspace",
		 .tst_fn = tbox_sel_key_backspace},

		{.name = "tbox sel key forth back",
		 .tst_fn = tbox_sel_key_forth_back},

		{.name = "tbox sel key left end",
		 .tst_fn = tbox_sel_key_left_end},

		{.name = "tbox sel key left home",
		 .tst_fn = tbox_sel_key_left_home},

		{.name = "tbox sel key right home",
		 .tst_fn = tbox_sel_key_right_home},

		{.name = "tbox sel key right end",
		 .tst_fn = tbox_sel_key_right_end},

		{.name = "tbox hidden no sel",
		 .tst_fn = tbox_hidden_no_sel},

		{.name = "tbox shift space",
		 .tst_fn = tbox_shift_space,
		 .flags = TST_CHECK_MALLOC},

		{.name = "tbox word move",
		 .tst_fn = tbox_word_move,
		 .flags = TST_CHECK_MALLOC},

		{.name = "tbox word move utf",
		 .tst_fn = tbox_word_move_utf,
		 .flags = TST_CHECK_MALLOC},

		{.name = "tbox word sel",
		 .tst_fn = tbox_word_sel,
		 .flags = TST_CHECK_MALLOC},

		{.name = "tbox word focus",
		 .tst_fn = tbox_word_focus,
		 .flags = TST_CHECK_MALLOC},

		{.name = "tbox word del",
		 .tst_fn = tbox_word_del,
		 .flags = TST_CHECK_MALLOC},

		{.name = "tbox hidden word",
		 .tst_fn = tbox_hidden_word,
		 .flags = TST_CHECK_MALLOC},

		{.name = "tbox utf del",
		 .tst_fn = tbox_utf_del},

		{.name = "tbox utf del key",
		 .tst_fn = tbox_utf_del_key},

		{.name = "tbox utf backspace key",
		 .tst_fn = tbox_utf_backspace_key},

		{.name = "tbox paste",
		 .tst_fn = tbox_paste},

		{.name = "tbox sel paste",
		 .tst_fn = tbox_sel_paste},

		{.name = "tbox clear on input paste",
		 .tst_fn = tbox_clear_on_input_paste},

		{.name = "tbox sel cut",
		 .tst_fn = tbox_sel_cut},

		{.name = "tbox history disabled",
		 .tst_fn = tbox_history_disabled,
		 .flags = TST_CHECK_MALLOC},

		{.name = "tbox history",
		 .tst_fn = tbox_history,
		 .flags = TST_CHECK_MALLOC},

		{.name = "tbox history set text",
		 .tst_fn = tbox_history_set_text,
		 .flags = TST_CHECK_MALLOC},

		{.name = "tbox view shorter text",
		 .tst_fn = tbox_view_shorter_text},

		{.name = "tbox view delete",
		 .tst_fn = tbox_view_delete},

		{.name = "tbox view padding",
		 .tst_fn = tbox_view_padding},

		{.name = "tbox view bearing",
		 .tst_fn = tbox_view_bearing},

		{.name = "tbox view selection",
		 .tst_fn = tbox_view_sel},

		{.name = "tbox set clears selection",
		 .tst_fn = tbox_set_clears_sel,
		 .flags = TST_CHECK_MALLOC},

		{.name = "tbox history resize",
		 .tst_fn = tbox_history_resize,
		 .flags = TST_CHECK_MALLOC},

		{.name = "tbox history json",
		 .tst_fn = tbox_history_json,
		 .flags = TST_CHECK_MALLOC},

		{.name = "tbox completion",
		 .tst_fn = tbox_completion,
		 .flags = TST_CHECK_MALLOC},

		{.name = "tbox completion json",
		 .tst_fn = tbox_completion_json,
		 .flags = TST_CHECK_MALLOC},

		{.name = NULL},
	}
};
