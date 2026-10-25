/* editor-markdown-view.h
 *
 * Copyright 2026 GNOME Text Editor contributors
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <http://www.gnu.org/licenses/>.
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#pragma once

#include <gtk/gtk.h>

G_BEGIN_DECLS

#define EDITOR_TYPE_MARKDOWN_VIEW (editor_markdown_view_get_type ())

G_DECLARE_FINAL_TYPE (EditorMarkdownView, editor_markdown_view, EDITOR, MARKDOWN_VIEW, GtkWidget)

GtkWidget  *editor_markdown_view_new           (void);
gboolean    editor_markdown_view_is_available  (void);
void        editor_markdown_view_set_markdown  (EditorMarkdownView *self,
                                                const char         *markdown);
const char *editor_markdown_view_get_markdown  (EditorMarkdownView *self);
void        editor_markdown_view_set_base_uri  (EditorMarkdownView *self,
                                                const char         *base_uri);
const char *editor_markdown_view_get_base_uri  (EditorMarkdownView *self);

G_END_DECLS
