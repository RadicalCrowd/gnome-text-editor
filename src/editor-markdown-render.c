/* editor-markdown-render.c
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

#include <string.h>
#include <stdlib.h>
#include <cmark-gfm.h>
#include <cmark-gfm-core-extensions.h>
#include <cmark-gfm-extension_api.h>

#include "editor-markdown-render.h"

G_DEFINE_AUTOPTR_CLEANUP_FUNC (cmark_parser, cmark_parser_free)
G_DEFINE_AUTOPTR_CLEANUP_FUNC (cmark_node, cmark_node_free)

static gpointer
register_extensions_once (gpointer data)
{
  cmark_gfm_core_extensions_ensure_registered ();
  return NULL;
}

static void
ensure_cmark_extensions (void)
{
  static GOnce once = G_ONCE_INIT;

  g_once (&once, register_extensions_once, NULL);
}

char *
editor_markdown_render_html (const char *markdown,
                             gssize      len)
{
  g_autoptr(cmark_parser) parser = NULL;
  g_autoptr(cmark_node) doc = NULL;
  cmark_llist *syntax_extensions;
  char *rendered;
  char *result;
  static const char * const ext_names[] = {
    "table",
    "strikethrough",
    "autolink",
    "tasklist",
    "tagfilter",
    NULL
  };

  if (markdown == NULL)
    return g_strdup ("");

  if (len < 0)
    len = (gssize)strlen (markdown);

  if (len == 0)
    return g_strdup ("");

  ensure_cmark_extensions ();

  parser = cmark_parser_new (CMARK_OPT_DEFAULT | CMARK_OPT_SAFE | CMARK_OPT_FOOTNOTES | CMARK_OPT_VALIDATE_UTF8);

  for (guint i = 0; ext_names[i] != NULL; i++)
    {
      cmark_syntax_extension *ext = cmark_find_syntax_extension (ext_names[i]);

      if (ext != NULL)
        cmark_parser_attach_syntax_extension (parser, ext);
    }

  cmark_parser_feed (parser, markdown, (size_t)len);
  doc = cmark_parser_finish (parser);

  syntax_extensions = cmark_parser_get_syntax_extensions (parser);
  rendered = cmark_render_html (doc, CMARK_OPT_DEFAULT | CMARK_OPT_SAFE, syntax_extensions);

  result = g_strdup (rendered ? rendered : "");
  free (rendered);

  return result;
}
