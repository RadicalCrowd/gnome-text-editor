/* editor-markdown-link.h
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
  EDITOR_MARKDOWN_LINK_NONE = 0,
  EDITOR_MARKDOWN_LINK_ANCHOR,
  EDITOR_MARKDOWN_LINK_EXTERNAL,
  EDITOR_MARKDOWN_LINK_LOCAL_FILE,
  EDITOR_MARKDOWN_LINK_BLOCKED,
} EditorMarkdownLinkKind;

static inline gboolean
editor_markdown_link_is_same_document_anchor (const char  *uri,
                                              const char  *base_uri,
                                              const char **out_fragment)
{
  const char *hash;
  const char *base_hash;
  gsize base_len;

  if (out_fragment != NULL)
    *out_fragment = NULL;

  if (uri == NULL || *uri == '\0')
    return FALSE;

  /* Direct #fragment */
  if (*uri == '#')
    {
      if (out_fragment != NULL)
        *out_fragment = uri;
      return TRUE;
    }

  hash = strchr (uri, '#');
  if (hash == NULL)
    return FALSE;

  /* If base_uri is NULL or empty, WebKit load_html without explicit base defaults to about:blank */
  if (base_uri == NULL || *base_uri == '\0')
    {
      if (strncmp (uri, "about:blank#", 12) == 0)
        {
          if (out_fragment != NULL)
            *out_fragment = hash;
          return TRUE;
        }
      return FALSE;
    }

  base_len = strlen (base_uri);
  base_hash = strchr (base_uri, '#');
  if (base_hash != NULL)
    base_len = (gsize)(base_hash - base_uri);

  if ((gsize)(hash - uri) == base_len && strncmp (uri, base_uri, base_len) == 0)
    {
      if (out_fragment != NULL)
        *out_fragment = hash;
      return TRUE;
    }

  return FALSE;
}

static inline EditorMarkdownLinkKind
editor_markdown_link_classify (const char *uri,
                               const char *base_uri)
{
  const char *scheme;

  if (uri == NULL || *uri == '\0')
    return EDITOR_MARKDOWN_LINK_NONE;

  /* Check for same-document anchor first */
  if (editor_markdown_link_is_same_document_anchor (uri, base_uri, NULL))
    return EDITOR_MARKDOWN_LINK_ANCHOR;

  scheme = g_uri_peek_scheme (uri);

  if (scheme == NULL)
    return EDITOR_MARKDOWN_LINK_LOCAL_FILE;

  if (g_ascii_strcasecmp (scheme, "http") == 0 ||
      g_ascii_strcasecmp (scheme, "https") == 0 ||
      g_ascii_strcasecmp (scheme, "mailto") == 0)
    return EDITOR_MARKDOWN_LINK_EXTERNAL;

  if (g_ascii_strcasecmp (scheme, "file") == 0)
    return EDITOR_MARKDOWN_LINK_LOCAL_FILE;

  return EDITOR_MARKDOWN_LINK_BLOCKED;
}

static inline GFile *
editor_markdown_link_resolve_file (const char *uri,
                                   GFile      *document_file,
                                   GFile      *workspace_folder,
                                   char      **out_fragment)
{
  const char *scheme;
  const char *hash;
  const char *query;
  const char *end;
  g_autofree char *clean_uri = NULL;
  g_autofree char *unescaped = NULL;
  g_autoptr(GFile) parent_dir = NULL;
  GFile *base_dir = NULL;

  if (out_fragment != NULL)
    *out_fragment = NULL;

  if (uri == NULL || *uri == '\0')
    return NULL;

  hash = strchr (uri, '#');
  if (hash != NULL && out_fragment != NULL)
    *out_fragment = g_strdup (hash);

  end = hash;
  query = strchr (uri, '?');
  if (query != NULL && (end == NULL || query < end))
    end = query;

  if (end != NULL)
    clean_uri = g_strndup (uri, end - uri);
  else
    clean_uri = g_strdup (uri);

  scheme = g_uri_peek_scheme (clean_uri);
  if (scheme != NULL)
    {
      if (g_ascii_strcasecmp (scheme, "file") == 0)
        return g_file_new_for_uri (clean_uri);

      return NULL;
    }

  unescaped = g_uri_unescape_string (clean_uri, NULL);
  if (unescaped == NULL)
    return NULL;

  if (document_file != NULL)
    {
      parent_dir = g_file_get_parent (document_file);
      base_dir = parent_dir;
    }

  if (base_dir == NULL && workspace_folder != NULL)
    base_dir = workspace_folder;

  if (base_dir != NULL)
    return g_file_resolve_relative_path (base_dir, unescaped);

  return g_file_new_for_path (unescaped);
}

G_END_DECLS
