/* editor-folder-ops.h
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

#include <gio/gio.h>
#include <string.h>

G_BEGIN_DECLS

typedef enum
{
  EDITOR_FOLDER_NAME_VALID = 0,
  EDITOR_FOLDER_NAME_EMPTY,
  EDITOR_FOLDER_NAME_DOT,
  EDITOR_FOLDER_NAME_HAS_SEPARATOR,
  EDITOR_FOLDER_NAME_INVALID_CHARS,
  EDITOR_FOLDER_NAME_EDGE_WHITESPACE,
} EditorFolderNameStatus;

/**
 * editor_folder_validate_name:
 * @name: candidate filename bytes
 * @len: byte length of @name
 *
 * Validates a single path segment for folder sidebar file operations.
 *
 * Returns: an #EditorFolderNameStatus indicating validity or failure reason.
 */
static inline EditorFolderNameStatus
editor_folder_validate_name (const char *name,
                             gsize       len)
{
  const char *last_ptr;
  gunichar first_ch;
  gunichar last_ch;
  gsize i;

  if (name == NULL || len == 0)
    return EDITOR_FOLDER_NAME_EMPTY;

  if (len > (gsize) G_MAXSSIZE)
    return EDITOR_FOLDER_NAME_INVALID_CHARS;

  for (i = 0; i < len; i++)
    {
      guchar ch = (guchar) name[i];

      if (ch == '\0')
        return EDITOR_FOLDER_NAME_INVALID_CHARS;

      if (ch == '/')
        return EDITOR_FOLDER_NAME_HAS_SEPARATOR;

      if (ch < 0x20 || ch == 0x7F)
        return EDITOR_FOLDER_NAME_INVALID_CHARS;
    }

  if (!g_utf8_validate (name, (gssize) len, NULL))
    return EDITOR_FOLDER_NAME_INVALID_CHARS;

  if ((len == 1 && name[0] == '.') ||
      (len == 2 && name[0] == '.' && name[1] == '.'))
    return EDITOR_FOLDER_NAME_DOT;

  first_ch = g_utf8_get_char (name);
  last_ptr = g_utf8_find_prev_char (name, name + len);
  last_ch = (last_ptr != NULL) ? g_utf8_get_char (last_ptr) : first_ch;

  if (g_unichar_isspace (first_ch) || g_unichar_isspace (last_ch))
    return EDITOR_FOLDER_NAME_EDGE_WHITESPACE;

  return EDITOR_FOLDER_NAME_VALID;
}

/**
 * editor_folder_resolve_target_dir:
 * @clicked_file: (nullable): clicked file or folder, or %NULL for empty space
 * @clicked_is_dir: %TRUE if @clicked_file represents a directory
 * @workspace_root: (nullable): active workspace root directory
 *
 * Resolves the directory in which create operations should take place.
 *
 * Returns: (transfer full) (nullable): target directory #GFile or %NULL.
 */
static inline GFile *
editor_folder_resolve_target_dir (GFile    *clicked_file,
                                  gboolean  clicked_is_dir,
                                  GFile    *workspace_root)
{
  GFile *parent;

  if (clicked_file == NULL)
    return workspace_root != NULL ? g_object_ref (workspace_root) : NULL;

  if (clicked_is_dir)
    return g_object_ref (clicked_file);

  parent = g_file_get_parent (clicked_file);
  if (parent != NULL)
    return parent;

  return workspace_root != NULL ? g_object_ref (workspace_root) : NULL;
}

/**
 * editor_folder_file_is_affected:
 * @candidate: (nullable): open document file or folder root to test
 * @target: (nullable): renamed or deleted file/folder
 * @target_is_dir: %TRUE if @target is a directory
 *
 * Checks whether @candidate equals @target or is a descendant of @target.
 *
 * Returns: %TRUE if @candidate is affected by an operation on @target.
 */
static inline gboolean
editor_folder_file_is_affected (GFile    *candidate,
                                GFile    *target,
                                gboolean  target_is_dir)
{
  if (candidate == NULL || target == NULL)
    return FALSE;

  if (g_file_equal (candidate, target))
    return TRUE;

  if (target_is_dir && g_file_has_prefix (candidate, target))
    return TRUE;

  return FALSE;
}

/**
 * editor_folder_rebase_file:
 * @candidate: (nullable): open document file or folder root to rebase
 * @old_target: (nullable): original file or directory before rename
 * @new_target: (nullable): destination file or directory after rename
 * @target_is_dir: %TRUE if the renamed target is a directory
 *
 * Rebases @candidate onto @new_target if it matches or descends from @old_target.
 *
 * Returns: (transfer full) (nullable): rebased #GFile, or %NULL if unaffected.
 */
static inline GFile *
editor_folder_rebase_file (GFile    *candidate,
                           GFile    *old_target,
                           GFile    *new_target,
                           gboolean  target_is_dir)
{
  g_autofree char *rel = NULL;

  if (candidate == NULL || old_target == NULL || new_target == NULL)
    return NULL;

  if (g_file_equal (candidate, old_target))
    return g_object_ref (new_target);

  if (target_is_dir && g_file_has_prefix (candidate, old_target))
    {
      rel = g_file_get_relative_path (old_target, candidate);
      if (rel != NULL)
        return g_file_resolve_relative_path (new_target, rel);
    }

  return NULL;
}

/**
 * editor_folder_rename_selection_end:
 * @basename: (nullable): current item basename
 * @is_dir: %TRUE if the item is a directory
 *
 * Computes the end character offset (UTF-8 characters) for pre-selecting the
 * editable stem in a Rename prompt.
 *
 * Returns: character offset >= 0, or -1 if @basename is %NULL or empty.
 */
static inline int
editor_folder_rename_selection_end (const char *basename,
                                    gboolean    is_dir)
{
  const char *last_dot;
  int total_chars;

  if (basename == NULL || *basename == '\0')
    return -1;

  total_chars = (int) g_utf8_strlen (basename, -1);

  if (is_dir)
    return total_chars;

  last_dot = strrchr (basename, '.');
  if (last_dot == NULL || last_dot == basename || last_dot[1] == '\0')
    return total_chars;

  return (int) g_utf8_strlen (basename, (gssize)(last_dot - basename));
}

G_END_DECLS
