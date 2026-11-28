/* editor-markdown-view.c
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

#include <adwaita.h>
#include <string.h>
#include <webkit/webkit.h>

#include "editor-markdown-view.h"
#include "editor-markdown-render.h"
#include "editor-markdown-link.h"

struct _EditorMarkdownView
{
  GtkWidget  parent_instance;

  GtkWidget *web_view;
  char      *markdown;
  char      *base_uri;

  guint      last_hit_context;
  guint      dirty : 1;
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

static void ensure_web_view             (EditorMarkdownView *self);
static void editor_markdown_view_render (EditorMarkdownView *self);

static char *
str_replace_first (const char *str,
                   const char *needle,
                   const char *replacement)
{
  const char *pos;
  GString *res;

  if (str == NULL)
    return NULL;

  pos = strstr (str, needle);
  if (pos == NULL)
    return g_strdup (str);

  res = g_string_new_len (str, pos - str);
  g_string_append (res, replacement ? replacement : "");
  g_string_append (res, pos + strlen (needle));

  return g_string_free (res, FALSE);
}

static gboolean
on_decide_policy (WebKitWebView           *web_view,
                  WebKitPolicyDecision   *decision,
                  WebKitPolicyDecisionType decision_type,
                  gpointer                user_data)
{
  EditorMarkdownView *self = user_data;
  WebKitNavigationPolicyDecision *nav;
  WebKitNavigationAction *action;
  WebKitNavigationType nav_type;
  WebKitURIRequest *request;
  const char *uri;

  if (decision_type == WEBKIT_POLICY_DECISION_TYPE_NAVIGATION_ACTION ||
      decision_type == WEBKIT_POLICY_DECISION_TYPE_NEW_WINDOW_ACTION)
    {
      nav = WEBKIT_NAVIGATION_POLICY_DECISION (decision);
      action = webkit_navigation_policy_decision_get_navigation_action (nav);
      nav_type = webkit_navigation_action_get_navigation_type (action);
      request = webkit_navigation_action_get_request (action);
      uri = webkit_uri_request_get_uri (request);

      /* Allow non-link navigation (e.g. initial load_html or reload) */
      if (decision_type == WEBKIT_POLICY_DECISION_TYPE_NAVIGATION_ACTION &&
          nav_type != WEBKIT_NAVIGATION_TYPE_LINK_CLICKED)
        {
          webkit_policy_decision_use (decision);
          return TRUE;
        }

      /* Allow same-document #fragment anchor navigation to scroll in-place */
      if (decision_type == WEBKIT_POLICY_DECISION_TYPE_NAVIGATION_ACTION &&
          editor_markdown_link_is_same_document_anchor (uri, self->base_uri, NULL))
        {
          webkit_policy_decision_use (decision);
          return TRUE;
        }

      webkit_policy_decision_ignore (decision);

      if (uri != NULL && *uri != '\0')
        g_signal_emit (self, signals[SIGNAL_LINK_ACTIVATED], 0, uri);

      return TRUE;
    }

  return FALSE;
}

static void
on_mouse_target_changed_cb (WebKitWebView       *web_view,
                            WebKitHitTestResult *hit_test_result,
                            guint                modifiers,
                            gpointer             user_data)
{
  EditorMarkdownView *self = user_data;

  g_assert (EDITOR_IS_MARKDOWN_VIEW (self));

  if (hit_test_result != NULL)
    self->last_hit_context = webkit_hit_test_result_get_context (hit_test_result);
  else
    self->last_hit_context = 0;
}

static void
on_web_view_click_pressed_cb (GtkGestureClick *gesture,
                              int              n_press,
                              double           x,
                              double           y,
                              gpointer         user_data)
{
  EditorMarkdownView *self = user_data;

  g_assert (EDITOR_IS_MARKDOWN_VIEW (self));

  if (n_press == 2)
    {
      if ((self->last_hit_context & (WEBKIT_HIT_TEST_RESULT_CONTEXT_LINK |
                                     WEBKIT_HIT_TEST_RESULT_CONTEXT_SCROLLBAR)) == 0)
        {
          gtk_gesture_set_state (GTK_GESTURE (gesture), GTK_EVENT_SEQUENCE_CLAIMED);
          g_signal_emit (self, signals[SIGNAL_EDIT_REQUESTED], 0);
        }
    }
}

static void
ensure_web_view (EditorMarkdownView *self)
{
  WebKitSettings *settings;
  WebKitNetworkSession *session;
  GtkGesture *click_gesture;
  GdkRGBA transparent = { 0.0, 0.0, 0.0, 0.0 };

  if (self->web_view != NULL)
    return;

  settings = webkit_settings_new ();
  webkit_settings_set_enable_javascript (settings, FALSE);
  webkit_settings_set_javascript_can_access_clipboard (settings, FALSE);
  webkit_settings_set_allow_file_access_from_file_urls (settings, FALSE);
  webkit_settings_set_allow_universal_access_from_file_urls (settings, FALSE);
  webkit_settings_set_enable_media (settings, FALSE);
  webkit_settings_set_enable_webaudio (settings, FALSE);
  webkit_settings_set_enable_webgl (settings, FALSE);

  session = webkit_network_session_new_ephemeral ();
  self->web_view = g_object_new (WEBKIT_TYPE_WEB_VIEW,
                                 "settings", settings,
                                 "network-session", session,
                                 NULL);
  g_object_unref (session);
  g_object_unref (settings);

  webkit_web_view_set_background_color (WEBKIT_WEB_VIEW (self->web_view), &transparent);

  g_signal_connect (self->web_view, "decide-policy",
                    G_CALLBACK (on_decide_policy), self);

  g_signal_connect (self->web_view, "mouse-target-changed",
                    G_CALLBACK (on_mouse_target_changed_cb), self);

  click_gesture = gtk_gesture_click_new ();
  gtk_gesture_single_set_button (GTK_GESTURE_SINGLE (click_gesture), GDK_BUTTON_PRIMARY);
  gtk_event_controller_set_propagation_phase (GTK_EVENT_CONTROLLER (click_gesture),
                                              GTK_PHASE_CAPTURE);
  g_signal_connect_object (click_gesture, "pressed",
                           G_CALLBACK (on_web_view_click_pressed_cb),
                           self, 0);
  gtk_widget_add_controller (self->web_view, GTK_EVENT_CONTROLLER (click_gesture));

  gtk_widget_set_parent (self->web_view, GTK_WIDGET (self));
}

static void
editor_markdown_view_render (EditorMarkdownView *self)
{
  GtkStyleContext *style_context;
  gboolean dark;
  GdkRGBA fg_color, bg_color, accent_color, card_bg_color, border_color;
  g_autofree char *fg_str = NULL;
  g_autofree char *bg_str = NULL;
  g_autofree char *accent_str = NULL;
  g_autofree char *card_str = NULL;
  g_autofree char *border_str = NULL;
  g_autofree char *css_vars = NULL;
  g_autoptr(GBytes) css_bytes = NULL;
  g_autoptr(GBytes) html_bytes = NULL;
  const char *static_css = "";
  const char *template_html = NULL;
  g_autofree char *body = NULL;
  g_autofree char *step1 = NULL;
  g_autofree char *step2 = NULL;
  g_autofree char *full_html = NULL;

  if (self->web_view == NULL)
    return;

  style_context = gtk_widget_get_style_context (GTK_WIDGET (self));
  dark = adw_style_manager_get_dark (adw_style_manager_get_default ());

G_GNUC_BEGIN_IGNORE_DEPRECATIONS
  if (!gtk_style_context_lookup_color (style_context, "window_fg_color", &fg_color))
    gdk_rgba_parse (&fg_color, dark ? "#ffffff" : "#2e3436");
  if (!gtk_style_context_lookup_color (style_context, "window_bg_color", &bg_color))
    gdk_rgba_parse (&bg_color, dark ? "#242424" : "#ffffff");
  if (!gtk_style_context_lookup_color (style_context, "accent_bg_color", &accent_color))
    gdk_rgba_parse (&accent_color, "#3584e4");
  if (!gtk_style_context_lookup_color (style_context, "card_bg_color", &card_bg_color))
    gdk_rgba_parse (&card_bg_color, dark ? "#303030" : "#f6f8fa");
  if (!gtk_style_context_lookup_color (style_context, "borders", &border_color) &&
      !gtk_style_context_lookup_color (style_context, "border_color", &border_color))
    gdk_rgba_parse (&border_color, dark ? "rgba(255, 255, 255, 0.15)" : "rgba(0, 0, 0, 0.15)");
G_GNUC_END_IGNORE_DEPRECATIONS

  fg_str = gdk_rgba_to_string (&fg_color);
  bg_str = gdk_rgba_to_string (&bg_color);
  accent_str = gdk_rgba_to_string (&accent_color);
  card_str = gdk_rgba_to_string (&card_bg_color);
  border_str = gdk_rgba_to_string (&border_color);

  css_vars = g_strdup_printf (
    ":root {\n"
    "  --window-bg-color: %s;\n"
    "  --window-fg-color: %s;\n"
    "  --accent-bg-color: %s;\n"
    "  --card-bg-color: %s;\n"
    "  --border-color: %s;\n"
    "}\n",
    bg_str, fg_str, accent_str, card_str, border_str);

  css_bytes = g_resources_lookup_data ("/org/gnome/TextEditor/markdown-preview.css",
                                       G_RESOURCE_LOOKUP_FLAGS_NONE, NULL);
  if (css_bytes != NULL)
    static_css = g_bytes_get_data (css_bytes, NULL);

  html_bytes = g_resources_lookup_data ("/org/gnome/TextEditor/markdown-preview.html",
                                        G_RESOURCE_LOOKUP_FLAGS_NONE, NULL);
  if (html_bytes != NULL)
    template_html = g_bytes_get_data (html_bytes, NULL);
  else
    template_html = "<!DOCTYPE html><html><head><style>%CSS_STATIC%\n%CSS_VARS%</style></head><body>%BODY%</body></html>";

  body = editor_markdown_render_html (self->markdown, -1);

  step1 = str_replace_first (template_html, "%CSS_VARS%", css_vars);
  step2 = str_replace_first (step1, "%CSS_STATIC%", static_css);
  full_html = str_replace_first (step2, "%BODY%", body);

  webkit_web_view_load_html (WEBKIT_WEB_VIEW (self->web_view), full_html, self->base_uri);
  self->dirty = FALSE;
}

static void
on_style_changed (EditorMarkdownView *self)
{
  g_assert (EDITOR_IS_MARKDOWN_VIEW (self));

  if (self->web_view != NULL && gtk_widget_get_mapped (GTK_WIDGET (self)))
    editor_markdown_view_render (self);
  else
    self->dirty = TRUE;
}

static gboolean
editor_markdown_view_grab_focus (GtkWidget *widget)
{
  EditorMarkdownView *self = (EditorMarkdownView *)widget;

  g_return_val_if_fail (EDITOR_IS_MARKDOWN_VIEW (self), FALSE);

  if (self->web_view != NULL)
    return gtk_widget_grab_focus (self->web_view);

  return FALSE;
}

static void
editor_markdown_view_map (GtkWidget *widget)
{
  EditorMarkdownView *self = (EditorMarkdownView *)widget;

  ensure_web_view (self);

  if (self->dirty)
    editor_markdown_view_render (self);

  GTK_WIDGET_CLASS (editor_markdown_view_parent_class)->map (widget);
}

static void
editor_markdown_view_dispose (GObject *object)
{
  EditorMarkdownView *self = (EditorMarkdownView *)object;

  g_clear_pointer (&self->web_view, gtk_widget_unparent);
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
      g_value_set_string (value, editor_markdown_view_get_markdown (self));
      break;

    case PROP_BASE_URI:
      g_value_set_string (value, editor_markdown_view_get_base_uri (self));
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
      editor_markdown_view_set_markdown (self, g_value_get_string (value));
      break;

    case PROP_BASE_URI:
      editor_markdown_view_set_base_uri (self, g_value_get_string (value));
      break;

    default:
      G_OBJECT_WARN_INVALID_PROPERTY_ID (object, prop_id, pspec);
    }
}

static void
editor_markdown_view_class_init (EditorMarkdownViewClass *klass)
{
  GObjectClass *object_class = G_OBJECT_CLASS (klass);
  GtkWidgetClass *widget_class = GTK_WIDGET_CLASS (klass);

  object_class->dispose = editor_markdown_view_dispose;
  object_class->get_property = editor_markdown_view_get_property;
  object_class->set_property = editor_markdown_view_set_property;

  widget_class->map = editor_markdown_view_map;
  widget_class->grab_focus = editor_markdown_view_grab_focus;

  gtk_widget_class_set_layout_manager_type (widget_class, GTK_TYPE_BIN_LAYOUT);

  properties[PROP_MARKDOWN] =
    g_param_spec_string ("markdown",
                         "Markdown",
                         "The markdown source text",
                         NULL,
                         (G_PARAM_READWRITE | G_PARAM_EXPLICIT_NOTIFY | G_PARAM_STATIC_STRINGS));

  properties[PROP_BASE_URI] =
    g_param_spec_string ("base-uri",
                         "Base URI",
                         "Base URI for resolving relative assets",
                         NULL,
                         (G_PARAM_READWRITE | G_PARAM_EXPLICIT_NOTIFY | G_PARAM_STATIC_STRINGS));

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
  AdwStyleManager *sm;

  self->dirty = TRUE;
  gtk_widget_set_focusable (GTK_WIDGET (self), TRUE);

  sm = adw_style_manager_get_default ();
  g_signal_connect_object (sm, "notify::dark",
                           G_CALLBACK (on_style_changed), self, G_CONNECT_SWAPPED);
  g_signal_connect_object (sm, "notify::high-contrast",
                           G_CALLBACK (on_style_changed), self, G_CONNECT_SWAPPED);

  if (g_object_class_find_property (G_OBJECT_GET_CLASS (sm), "accent-color"))
    {
      g_signal_connect_object (sm, "notify::accent-color",
                               G_CALLBACK (on_style_changed), self, G_CONNECT_SWAPPED);
    }
}

GtkWidget *
editor_markdown_view_new (void)
{
  return g_object_new (EDITOR_TYPE_MARKDOWN_VIEW, NULL);
}

gboolean
editor_markdown_view_is_available (void)
{
  return TRUE;
}

void
editor_markdown_view_set_markdown (EditorMarkdownView *self,
                                   const char         *markdown)
{
  g_return_if_fail (EDITOR_IS_MARKDOWN_VIEW (self));

  if (g_strcmp0 (self->markdown, markdown) != 0)
    {
      g_free (self->markdown);
      self->markdown = g_strdup (markdown);
      self->dirty = TRUE;

      if (self->web_view != NULL && gtk_widget_get_mapped (GTK_WIDGET (self)))
        editor_markdown_view_render (self);

      g_object_notify_by_pspec (G_OBJECT (self), properties[PROP_MARKDOWN]);
    }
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

  if (g_strcmp0 (self->base_uri, base_uri) != 0)
    {
      g_free (self->base_uri);
      self->base_uri = g_strdup (base_uri);
      self->dirty = TRUE;

      if (self->web_view != NULL &&
          gtk_widget_get_mapped (GTK_WIDGET (self)) &&
          self->markdown != NULL && *self->markdown != '\0')
        editor_markdown_view_render (self);

      g_object_notify_by_pspec (G_OBJECT (self), properties[PROP_BASE_URI]);
    }
}

const char *
editor_markdown_view_get_base_uri (EditorMarkdownView *self)
{
  g_return_val_if_fail (EDITOR_IS_MARKDOWN_VIEW (self), NULL);

  return self->base_uri;
}
