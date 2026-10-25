/* editor-markdown-stub.c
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

#include "config.h"

#include "editor-markdown-view.h"

struct _EditorMarkdownView
{
  GtkWidget parent_instance;
};

G_DEFINE_FINAL_TYPE (EditorMarkdownView, editor_markdown_view, GTK_TYPE_WIDGET)

static void
editor_markdown_view_class_init (EditorMarkdownViewClass *klass)
{
}

static void
editor_markdown_view_init (EditorMarkdownView *self)
{
}

GtkWidget *
editor_markdown_view_new (void)
{
  return g_object_new (EDITOR_TYPE_MARKDOWN_VIEW, NULL);
}

gboolean
editor_markdown_view_is_available (void)
{
  return FALSE;
}

void
editor_markdown_view_set_markdown (EditorMarkdownView *self,
                                   const char         *markdown)
{
}

const char *
editor_markdown_view_get_markdown (EditorMarkdownView *self)
{
  return NULL;
}

void
editor_markdown_view_set_base_uri (EditorMarkdownView *self,
                                   const char         *base_uri)
{
}

const char *
editor_markdown_view_get_base_uri (EditorMarkdownView *self)
{
  return NULL;
}
