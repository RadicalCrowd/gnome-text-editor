/* editor-view-mode.h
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

#include <glib.h>

G_BEGIN_DECLS

/**
 * editor_view_mode_should_open_preview:
 * @preview_available: whether markdown preview support is compiled in and available
 * @is_markdown: whether the document language is Markdown
 * @has_file: whether the document has a backing GFile (not an unsaved draft)
 * @pref_enabled: whether the user preference "open-markdown-in-preview" is enabled
 * @user_chose_mode: whether the user explicitly toggled the mode during load
 *
 * Evaluates whether a freshly loaded document should automatically display
 * in Markdown Preview mode by default.
 *
 * Returns: %TRUE if the document should open in preview mode; %FALSE otherwise.
 */
static inline gboolean
editor_view_mode_should_open_preview (gboolean preview_available,
                                      gboolean is_markdown,
                                      gboolean has_file,
                                      gboolean pref_enabled,
                                      gboolean user_chose_mode)
{
  return preview_available && is_markdown && has_file &&
         pref_enabled && !user_chose_mode;
}

/**
 * editor_view_mode_is_markdown_language:
 * @language_id: (nullable): the GtkSourceLanguage ID string, or %NULL
 *
 * Checks whether the given language ID corresponds to Markdown.
 *
 * Returns: %TRUE if @language_id is "markdown"; %FALSE otherwise.
 */
static inline gboolean
editor_view_mode_is_markdown_language (const char *language_id)
{
  return language_id != NULL && g_strcmp0 (language_id, "markdown") == 0;
}

G_END_DECLS
