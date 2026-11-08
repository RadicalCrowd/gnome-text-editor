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
editor_markdown_slugify_heading (const char *text)
{
  g_autoptr(GString) buf = NULL;
  g_autofree char *trimmed = NULL;
  g_autoptr(GString) slug = NULL;
  const char *p;
  gboolean in_tag = FALSE;

  if (text == NULL || *text == '\0')
    return g_strdup ("");

  /* First pass: strip HTML tags and decode common entities */
  buf = g_string_sized_new (strlen (text));

  for (p = text; *p != '\0';)
    {
      if (in_tag)
        {
          if (*p == '>')
            in_tag = FALSE;
          p++;
          continue;
        }

      if (*p == '<')
        {
          in_tag = TRUE;
          p++;
          continue;
        }

      if (*p == '&')
        {
          if (g_str_has_prefix (p, "&amp;"))
            {
              g_string_append_c (buf, '&');
              p += 5;
              continue;
            }
          else if (g_str_has_prefix (p, "&lt;"))
            {
              g_string_append_c (buf, '<');
              p += 4;
              continue;
            }
          else if (g_str_has_prefix (p, "&gt;"))
            {
              g_string_append_c (buf, '>');
              p += 4;
              continue;
            }
          else if (g_str_has_prefix (p, "&quot;"))
            {
              g_string_append_c (buf, '"');
              p += 6;
              continue;
            }
          else if (g_str_has_prefix (p, "&#39;") || g_str_has_prefix (p, "&apos;"))
            {
              g_string_append_c (buf, '\'');
              p += (p[2] == '3') ? 5 : 6;
              continue;
            }
        }

      g_string_append_c (buf, *p);
      p++;
    }

  trimmed = g_strstrip (g_strdup (buf->str));
  if (*trimmed == '\0')
    return g_strdup ("");

  /* Second pass: convert valid characters, map spaces to hyphens, strip punctuation */
  slug = g_string_sized_new (strlen (trimmed));
  for (p = trimmed; *p != '\0'; p = g_utf8_next_char (p))
    {
      gunichar ch = g_utf8_get_char (p);

      if (g_unichar_isspace (ch))
        g_string_append_c (slug, '-');
      else if (g_unichar_isalnum (ch) || ch == '-' || ch == '_')
        g_string_append_unichar (slug, g_unichar_tolower (ch));
    }

  return g_strdup (slug->str);
}

static char *
get_unique_slug (GHashTable *slug_counts,
                 GHashTable *used_slugs,
                 const char *base_slug)
{
  gpointer val;
  int count;
  char *cand;

  val = g_hash_table_lookup (slug_counts, base_slug);

  if (val == NULL && !g_hash_table_contains (used_slugs, base_slug))
    {
      g_hash_table_insert (slug_counts, g_strdup (base_slug), GINT_TO_POINTER (1));
      g_hash_table_add (used_slugs, g_strdup (base_slug));
      return g_strdup (base_slug);
    }

  count = (val != NULL) ? GPOINTER_TO_INT (val) : 1;
  while (TRUE)
    {
      cand = g_strdup_printf ("%s-%d", base_slug, count);
      count++;
      if (!g_hash_table_contains (used_slugs, cand))
        break;
      g_free (cand);
    }

  g_hash_table_insert (slug_counts, g_strdup (base_slug), GINT_TO_POINTER (count));
  g_hash_table_add (used_slugs, g_strdup (cand));
  return cand;
}

static char *
inject_heading_anchors (const char *html)
{
  g_autoptr(GString) out = NULL;
  g_autoptr(GHashTable) slug_counts = NULL;
  g_autoptr(GHashTable) used_slugs = NULL;
  const char *p;

  if (html == NULL || *html == '\0')
    return g_strdup ("");

  out = g_string_sized_new (strlen (html) + 256);
  slug_counts = g_hash_table_new_full (g_str_hash, g_str_equal, g_free, NULL);
  used_slugs = g_hash_table_new_full (g_str_hash, g_str_equal, g_free, NULL);

  p = html;
  while (*p != '\0')
    {
      const char *h = strstr (p, "<h");
      char level;

      if (h == NULL)
        {
          g_string_append (out, p);
          break;
        }

      /* Append preceding content */
      g_string_append_len (out, p, h - p);

      /* Inspect heading tag level */
      level = h[2];
      if (level >= '1' && level <= '6' && (h[3] == '>' || g_ascii_isspace (h[3])))
        {
          const char *open_end = strchr (h + 3, '>');
          if (open_end != NULL)
            {
              char close_tag[8];
              const char *close_pos;

              g_snprintf (close_tag, sizeof (close_tag), "</h%c>", level);
              close_pos = strstr (open_end + 1, close_tag);

              if (close_pos != NULL)
                {
                  g_autofree char *inner = g_strndup (open_end + 1, close_pos - (open_end + 1));
                  g_autofree char *base_slug = editor_markdown_slugify_heading (inner);
                  g_autofree char *final_slug = NULL;

                  if (*base_slug == '\0')
                    {
                      g_free (base_slug);
                      base_slug = g_strdup ("heading");
                    }

                  final_slug = get_unique_slug (slug_counts, used_slugs, base_slug);

                  g_string_append_printf (out, "<h%c id=\"%s\">", level, final_slug);
                  g_string_append_len (out, open_end + 1, close_pos - (open_end + 1));
                  g_string_append (out, close_tag);

                  p = close_pos + strlen (close_tag);
                  continue;
                }
            }
        }

      g_string_append_len (out, h, 2);
      p = h + 2;
    }

  return g_strdup (out->str);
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

  result = inject_heading_anchors (rendered ? rendered : "");
  free (rendered);

  return result;
}
