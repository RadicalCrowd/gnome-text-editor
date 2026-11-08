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
  char     *markdown;
  char     *base_uri;
};

enum {
  PROP_0,
  PROP_MARKDOWN,
  PROP_BASE_URI,
  N_PROPS
};

enum {
  SIGNAL_LINK_ACTIVATED,
  SIGNAL_EDIT_REQUESTED,
  N_SIGNALS
};

static GParamSpec *properties[N_PROPS];
static guint signals[N_SIGNALS];

G_DEFINE_FINAL_TYPE (EditorMarkdownView, editor_markdown_view, GTK_TYPE_WIDGET)

static void
editor_markdown_view_dispose (GObject *object)
{
  EditorMarkdownView *self = (EditorMarkdownView *)object;

  g_clear_pointer (&self->markdown, g_free);
  g_clear_pointer (&self->base_uri, g_free);

  G_OBJECT_CLASS (editor_markdown_view_parent_class)->dispose (object);
}

static void
editor_markdown_view_get_property (GObject    *object,
                                   guint       prop_id,
                                   GValue     *value,
                                   GParamSpec *pspec)
{
  EditorMarkdownView *self = EDITOR_MARKDOWN_VIEW (object);

  switch (prop_id)
    {
    case PROP_MARKDOWN:
      g_value_set_string (value, self->markdown);
      break;

    case PROP_BASE_URI:
      g_value_set_string (value, self->base_uri);
      break;

    default:
      G_OBJECT_WARN_INVALID_PROPERTY_ID (object, prop_id, pspec);
    }
}

static void
editor_markdown_view_set_property (GObject      *object,
                                   guint         prop_id,
                                   const GValue *value,
                                   GParamSpec   *pspec)
{
  EditorMarkdownView *self = EDITOR_MARKDOWN_VIEW (object);

  switch (prop_id)
    {
    case PROP_MARKDOWN:
      g_free (self->markdown);
      self->markdown = g_value_dup_string (value);
      break;

    case PROP_BASE_URI:
      g_free (self->base_uri);
      self->base_uri = g_value_dup_string (value);
      break;

    default:
      G_OBJECT_WARN_INVALID_PROPERTY_ID (object, prop_id, pspec);
    }
}

static void
editor_markdown_view_class_init (EditorMarkdownViewClass *klass)
{
  GObjectClass *object_class = G_OBJECT_CLASS (klass);

  object_class->dispose = editor_markdown_view_dispose;
  object_class->get_property = editor_markdown_view_get_property;
  object_class->set_property = editor_markdown_view_set_property;

  properties[PROP_MARKDOWN] =
    g_param_spec_string ("markdown", "Markdown", "The markdown source text",
                         NULL, G_PARAM_READWRITE | G_PARAM_STATIC_STRINGS);

  properties[PROP_BASE_URI] =
    g_param_spec_string ("base-uri", "Base URI", "Base URI",
                         NULL, G_PARAM_READWRITE | G_PARAM_STATIC_STRINGS);

  g_object_class_install_properties (object_class, N_PROPS, properties);

  signals[SIGNAL_LINK_ACTIVATED] =
    g_signal_new ("link-activated",
                  G_TYPE_FROM_CLASS (klass),
                  G_SIGNAL_RUN_LAST,
                  0,
                  NULL, NULL,
                  NULL,
                  G_TYPE_NONE,
                  1,
                  G_TYPE_STRING);

  signals[SIGNAL_EDIT_REQUESTED] =
    g_signal_new ("edit-requested",
                  G_TYPE_FROM_CLASS (klass),
                  G_SIGNAL_RUN_LAST,
                  0,
                  NULL, NULL,
                  NULL,
                  G_TYPE_NONE,
                  0);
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
  g_return_if_fail (EDITOR_IS_MARKDOWN_VIEW (self));

  g_free (self->markdown);
  self->markdown = g_strdup (markdown);
}

const char *
editor_markdown_view_get_markdown (EditorMarkdownView *self)
{
  g_return_val_if_fail (EDITOR_IS_MARKDOWN_VIEW (self), NULL);

  return self->markdown;
}

void
editor_markdown_view_set_base_uri (EditorMarkdownView *self,
                                   const char         *base_uri)
{
  g_return_if_fail (EDITOR_IS_MARKDOWN_VIEW (self));

  g_free (self->base_uri);
  self->base_uri = g_strdup (base_uri);
}

const char *
editor_markdown_view_get_base_uri (EditorMarkdownView *self)
{
  g_return_val_if_fail (EDITOR_IS_MARKDOWN_VIEW (self), NULL);

  return self->base_uri;
}
