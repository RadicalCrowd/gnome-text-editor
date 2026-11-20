/* editor-folder-panel.c
 *
 * Copyright 2026 Christian Hergert <chergert@redhat.com>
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

#define G_LOG_DOMAIN "editor-folder-panel"

#include "config.h"

#include <string.h>

#include <glib/gi18n.h>
#include <adwaita.h>

#include "editor-application.h"
#include "editor-folder-ops.h"
#include "editor-folder-panel.h"
#include "editor-session-private.h"
#include "editor-window-private.h"

struct _EditorFolderPanel
{
  GtkWidget parent_instance;

  /* Template references */
  GtkBox            *header_box;
  GtkImage          *header_icon;
  GtkLabel          *folder_name_label;
  GtkButton         *open_folder_button;
  GtkSearchEntry    *search_entry;
  GtkStack          *stack;
  AdwStatusPage     *empty_page;
  GtkScrolledWindow *scrolled_window;
  GtkListView       *list_view;

  /* Data */
  GFile              *folder;
  GtkTreeListModel   *tree_model;
  GtkCustomSorter    *sorter;
  GtkCustomFilter    *filter;
  char               *filter_text;

  /* Context menu & async operations */
  GCancellable       *cancellable;
  GSimpleActionGroup *actions;
  GtkPopoverMenu     *context_menu;
  GFile              *context_file;
  GFile              *context_target_dir;
  gboolean            context_is_dir;
};

typedef enum
{
  FOLDER_PROMPT_NEW_FILE = 0,
  FOLDER_PROMPT_NEW_FOLDER,
  FOLDER_PROMPT_RENAME,
} FolderPromptKind;

typedef struct
{
  EditorFolderPanel *panel;
  AdwAlertDialog    *dialog;
  GtkWidget         *entry;
  GtkWidget         *error_label;
  GCancellable      *check_cancellable;
  FolderPromptKind   kind;
  GFile             *source_file;
  GFile             *target_dir;
  char              *orig_name;
  char              *confirm_id;
  int                stem_end;
  gboolean           is_dir;
  gboolean           did_select_stem;
  gboolean           closed;
} FolderPromptContext;

typedef struct
{
  EditorFolderPanel *panel;
  GFile             *source;
  GFile             *dest;
  GFile             *target_dir;
  gboolean           is_dir;
} FolderAsyncOp;

enum {
  PROP_0,
  PROP_FOLDER,
  N_PROPS
};

enum {
  OPEN_FILE,
  N_SIGNALS
};

static GParamSpec *properties[N_PROPS];
static guint signals[N_SIGNALS];

G_DEFINE_FINAL_TYPE (EditorFolderPanel, editor_folder_panel, GTK_TYPE_WIDGET)

static void
folder_async_op_free (FolderAsyncOp *op)
{
  if (op == NULL)
    return;

  g_clear_object (&op->panel);
  g_clear_object (&op->source);
  g_clear_object (&op->dest);
  g_clear_object (&op->target_dir);
  g_free (op);
}

G_DEFINE_AUTOPTR_CLEANUP_FUNC (FolderAsyncOp, folder_async_op_free)

static void
folder_prompt_context_free (FolderPromptContext *ctx)
{
  if (ctx == NULL)
    return;

  if (ctx->check_cancellable != NULL)
    {
      g_cancellable_cancel (ctx->check_cancellable);
      g_clear_object (&ctx->check_cancellable);
    }

  g_clear_object (&ctx->panel);
  g_clear_object (&ctx->source_file);
  g_clear_object (&ctx->target_dir);
  g_clear_pointer (&ctx->orig_name, g_free);
  g_clear_pointer (&ctx->confirm_id, g_free);
  g_free (ctx);
}

static GFile *
get_file_for_tree_row (EditorFolderPanel *self,
                       GtkTreeListRow    *row)
{
  g_autoptr(GFileInfo) info = NULL;
  GFile *file;
  g_autoptr(GtkTreeListRow) parent_row = NULL;

  if (row == NULL)
    return NULL;

  info = gtk_tree_list_row_get_item (row);
  if (info == NULL)
    return NULL;

  file = G_FILE (g_file_info_get_attribute_object (info, "standard::file"));
  if (file != NULL)
    return g_object_ref (file);

  parent_row = gtk_tree_list_row_get_parent (row);
  if (parent_row != NULL)
    {
      g_autoptr(GFile) parent_file = get_file_for_tree_row (self, parent_row);
      if (parent_file != NULL)
        return g_file_get_child (parent_file, g_file_info_get_name (info));
    }
  else if (self->folder != NULL)
    {
      return g_file_get_child (self->folder, g_file_info_get_name (info));
    }

  return NULL;
}

static void
show_operation_error (EditorFolderPanel *self,
                      const char        *heading,
                      const GError      *error)
{
  AdwDialog *dialog;
  GtkRoot *root;

  g_assert (EDITOR_IS_FOLDER_PANEL (self));
  g_assert (heading != NULL);

  if (error == NULL || g_error_matches (error, G_IO_ERROR, G_IO_ERROR_CANCELLED))
    return;

  if (gtk_widget_in_destruction (GTK_WIDGET (self)))
    return;

  root = gtk_widget_get_root (GTK_WIDGET (self));
  if (root == NULL)
    return;

  dialog = adw_alert_dialog_new (heading, NULL);
  adw_alert_dialog_set_body (ADW_ALERT_DIALOG (dialog), error->message);
  adw_alert_dialog_add_response (ADW_ALERT_DIALOG (dialog), "close", _("_Close"));
  adw_alert_dialog_set_default_response (ADW_ALERT_DIALOG (dialog), "close");
  adw_alert_dialog_set_close_response (ADW_ALERT_DIALOG (dialog), "close");
  adw_dialog_present (dialog, GTK_WIDGET (root));
}

static void
expand_folder_row (EditorFolderPanel *self,
                   GFile             *dir)
{
  guint n_items;

  g_assert (EDITOR_IS_FOLDER_PANEL (self));

  if (self->tree_model == NULL || dir == NULL)
    return;

  if (self->folder != NULL && g_file_equal (dir, self->folder))
    return;

  n_items = g_list_model_get_n_items (G_LIST_MODEL (self->tree_model));

  for (guint i = 0; i < n_items; i++)
    {
      g_autoptr(GtkTreeListRow) row = gtk_tree_list_model_get_row (self->tree_model, i);
      g_autoptr(GFile) row_file = get_file_for_tree_row (self, row);

      if (row_file != NULL && g_file_equal (row_file, dir))
        {
          if (!gtk_tree_list_row_get_expanded (row))
            gtk_tree_list_row_set_expanded (row, TRUE);
          break;
        }
    }
}

static void
editor_folder_panel_open_file (EditorFolderPanel *self,
                               GFile             *file)
{
  GtkRoot *root;

  g_assert (EDITOR_IS_FOLDER_PANEL (self));
  g_assert (G_IS_FILE (file));

  root = gtk_widget_get_root (GTK_WIDGET (self));

  g_signal_emit (self, signals[OPEN_FILE], 0, file);

  if (EDITOR_IS_WINDOW (root) && EDITOR_APPLICATION_DEFAULT != NULL)
    {
      EditorSession *session = editor_application_get_session (EDITOR_APPLICATION_DEFAULT);

      if (session != NULL)
        {
          EditorPage *page = editor_session_open (session, EDITOR_WINDOW (root), file, NULL);

          _editor_window_on_folder_file_opened (EDITOR_WINDOW (root), page);
        }
    }
}

static const char *
name_status_message (EditorFolderNameStatus status)
{
  switch (status)
    {
    case EDITOR_FOLDER_NAME_VALID:
    case EDITOR_FOLDER_NAME_EMPTY:
      return NULL;

    case EDITOR_FOLDER_NAME_DOT:
      return _("Name cannot be “.” or “..”");

    case EDITOR_FOLDER_NAME_HAS_SEPARATOR:
      return _("Name cannot contain “/”");

    case EDITOR_FOLDER_NAME_INVALID_CHARS:
      return _("Name contains invalid characters");

    case EDITOR_FOLDER_NAME_EDGE_WHITESPACE:
      return _("Name cannot start or end with whitespace");

    default:
      return _("Invalid name");
    }
}

static void
set_prompt_error (FolderPromptContext *ctx,
                  const char          *err_msg)
{
  g_assert (ctx != NULL);

  if (err_msg != NULL)
    {
      gtk_label_set_text (GTK_LABEL (ctx->error_label), err_msg);
      gtk_widget_set_visible (ctx->error_label, TRUE);
      gtk_widget_add_css_class (ctx->entry, "error");
    }
  else
    {
      gtk_label_set_text (GTK_LABEL (ctx->error_label), "");
      gtk_widget_set_visible (ctx->error_label, FALSE);
      gtk_widget_remove_css_class (ctx->entry, "error");
    }
}

static void
on_prompt_exists_check_cb (GObject      *object,
                           GAsyncResult *result,
                           gpointer      user_data)
{
  GFile *file = G_FILE (object);
  g_autoptr(AdwAlertDialog) dialog = user_data;
  g_autoptr(GFileInfo) info = NULL;
  g_autoptr(GError) error = NULL;
  FolderPromptContext *ctx;

  g_assert (G_IS_FILE (file));
  g_assert (G_IS_ASYNC_RESULT (result));
  g_assert (ADW_IS_ALERT_DIALOG (dialog));

  info = g_file_query_info_finish (file, result, &error);

  if (error != NULL && g_error_matches (error, G_IO_ERROR, G_IO_ERROR_CANCELLED))
    return;

  ctx = g_object_get_data (G_OBJECT (dialog), "folder-prompt-context");
  if (ctx == NULL || ctx->closed || ctx->panel == NULL ||
      gtk_widget_in_destruction (GTK_WIDGET (ctx->panel)))
    return;

  if (ctx->check_cancellable != NULL &&
      g_cancellable_is_cancelled (ctx->check_cancellable))
    return;

  if (info != NULL)
    {
      set_prompt_error (ctx, _("An item with this name already exists"));
      adw_alert_dialog_set_response_enabled (ctx->dialog, ctx->confirm_id, FALSE);
    }
  else
    {
      set_prompt_error (ctx, NULL);
      adw_alert_dialog_set_response_enabled (ctx->dialog, ctx->confirm_id, TRUE);
    }
}

static void
update_prompt_validation (FolderPromptContext *ctx)
{
  const char *text;
  EditorFolderNameStatus status;
  g_autoptr(GFile) candidate = NULL;

  g_assert (ctx != NULL);

  if (ctx->check_cancellable != NULL)
    {
      g_cancellable_cancel (ctx->check_cancellable);
      g_clear_object (&ctx->check_cancellable);
    }

  text = gtk_editable_get_text (GTK_EDITABLE (ctx->entry));
  if (text == NULL)
    text = "";

  status = editor_folder_validate_name (text, strlen (text));

  if (status == EDITOR_FOLDER_NAME_EMPTY)
    {
      set_prompt_error (ctx, NULL);
      adw_alert_dialog_set_response_enabled (ctx->dialog, ctx->confirm_id, FALSE);
      return;
    }

  if (status != EDITOR_FOLDER_NAME_VALID)
    {
      set_prompt_error (ctx, name_status_message (status));
      adw_alert_dialog_set_response_enabled (ctx->dialog, ctx->confirm_id, FALSE);
      return;
    }

  if (ctx->kind == FOLDER_PROMPT_RENAME &&
      g_strcmp0 (text, ctx->orig_name) == 0)
    {
      set_prompt_error (ctx, NULL);
      adw_alert_dialog_set_response_enabled (ctx->dialog, ctx->confirm_id, FALSE);
      return;
    }

  set_prompt_error (ctx, NULL);
  adw_alert_dialog_set_response_enabled (ctx->dialog, ctx->confirm_id, FALSE);

  ctx->check_cancellable = g_cancellable_new ();
  candidate = g_file_get_child (ctx->target_dir, text);

  g_file_query_info_async (candidate,
                           G_FILE_ATTRIBUTE_STANDARD_TYPE,
                           G_FILE_QUERY_INFO_NOFOLLOW_SYMLINKS,
                           G_PRIORITY_DEFAULT,
                           ctx->check_cancellable,
                           on_prompt_exists_check_cb,
                           g_object_ref (ctx->dialog));
}

static void
on_prompt_entry_changed_cb (GtkEditable         *editable,
                            FolderPromptContext *ctx)
{
  g_assert (GTK_IS_EDITABLE (editable));
  g_assert (ctx != NULL);

  update_prompt_validation (ctx);
}

static void
on_prompt_entry_notify_focus_cb (GtkWidget           *widget,
                                 GParamSpec          *pspec,
                                 FolderPromptContext *ctx)
{
  g_assert (GTK_IS_WIDGET (widget));
  g_assert (ctx != NULL);

  if (!ctx->did_select_stem &&
      ctx->kind == FOLDER_PROMPT_RENAME &&
      ctx->stem_end >= 0 &&
      gtk_widget_has_focus (widget))
    {
      ctx->did_select_stem = TRUE;
      gtk_editable_select_region (GTK_EDITABLE (widget), 0, ctx->stem_end);
    }
}

static void
on_create_file_close_cb (GObject      *object,
                         GAsyncResult *result,
                         gpointer      user_data)
{
  GOutputStream *stream = G_OUTPUT_STREAM (object);
  g_autoptr(FolderAsyncOp) op = user_data;
  g_autoptr(GError) error = NULL;

  g_assert (G_IS_OUTPUT_STREAM (stream));
  g_assert (G_IS_ASYNC_RESULT (result));
  g_assert (op != NULL);

  if (!g_output_stream_close_finish (stream, result, &error))
    {
      show_operation_error (op->panel, _("Failed to Create File"), error);
      return;
    }

  if (op->panel->cancellable == NULL ||
      g_cancellable_is_cancelled (op->panel->cancellable) ||
      gtk_widget_in_destruction (GTK_WIDGET (op->panel)))
    return;

  expand_folder_row (op->panel, op->target_dir);
  editor_folder_panel_open_file (op->panel, op->dest);
}

static void
on_create_file_cb (GObject      *object,
                   GAsyncResult *result,
                   gpointer      user_data)
{
  GFile *file = G_FILE (object);
  g_autoptr(FolderAsyncOp) op = user_data;
  g_autoptr(GFileOutputStream) stream = NULL;
  g_autoptr(GError) error = NULL;

  g_assert (G_IS_FILE (file));
  g_assert (G_IS_ASYNC_RESULT (result));
  g_assert (op != NULL);

  stream = g_file_create_finish (file, result, &error);
  if (stream == NULL)
    {
      show_operation_error (op->panel, _("Failed to Create File"), error);
      return;
    }

  g_output_stream_close_async (G_OUTPUT_STREAM (stream),
                               G_PRIORITY_DEFAULT,
                               NULL,
                               on_create_file_close_cb,
                               g_steal_pointer (&op));
}

static void
on_make_directory_cb (GObject      *object,
                      GAsyncResult *result,
                      gpointer      user_data)
{
  GFile *file = G_FILE (object);
  g_autoptr(FolderAsyncOp) op = user_data;
  g_autoptr(GError) error = NULL;

  g_assert (G_IS_FILE (file));
  g_assert (G_IS_ASYNC_RESULT (result));
  g_assert (op != NULL);

  if (!g_file_make_directory_finish (file, result, &error))
    {
      show_operation_error (op->panel, _("Failed to Create Folder"), error);
      return;
    }

  if (gtk_widget_in_destruction (GTK_WIDGET (op->panel)))
    return;

  expand_folder_row (op->panel, op->target_dir);
}

static void
on_rename_cb (GObject      *object,
              GAsyncResult *result,
              gpointer      user_data)
{
  GFile *file = G_FILE (object);
  g_autoptr(FolderAsyncOp) op = user_data;
  g_autoptr(GError) error = NULL;
  EditorSession *session;

  g_assert (G_IS_FILE (file));
  g_assert (G_IS_ASYNC_RESULT (result));
  g_assert (op != NULL);

  if (!g_file_move_finish (file, result, &error))
    {
      show_operation_error (op->panel, _("Failed to Rename"), error);
      return;
    }

  if (gtk_widget_in_destruction (GTK_WIDGET (op->panel)))
    return;

  if (EDITOR_APPLICATION_DEFAULT != NULL &&
      (session = editor_application_get_session (EDITOR_APPLICATION_DEFAULT)))
    _editor_session_handle_file_renamed (session, op->source, op->dest, op->is_dir);
}

static void
on_trash_cb (GObject      *object,
             GAsyncResult *result,
             gpointer      user_data)
{
  GFile *file = G_FILE (object);
  g_autoptr(FolderAsyncOp) op = user_data;
  g_autoptr(GError) error = NULL;
  EditorSession *session;

  g_assert (G_IS_FILE (file));
  g_assert (G_IS_ASYNC_RESULT (result));
  g_assert (op != NULL);

  if (!g_file_trash_finish (file, result, &error))
    {
      show_operation_error (op->panel, _("Failed to Move to Trash"), error);
      return;
    }

  if (gtk_widget_in_destruction (GTK_WIDGET (op->panel)))
    return;

  if (EDITOR_APPLICATION_DEFAULT != NULL &&
      (session = editor_application_get_session (EDITOR_APPLICATION_DEFAULT)))
    _editor_session_handle_file_deleted (session, op->source, op->is_dir);
}

static void
on_name_dialog_choose_cb (GObject      *object,
                          GAsyncResult *result,
                          gpointer      user_data)
{
  AdwAlertDialog *dialog = ADW_ALERT_DIALOG (object);
  FolderPromptContext *ctx = user_data;
  const char *response;
  const char *text;
  EditorFolderNameStatus status;
  g_autoptr(GFile) dest = NULL;
  g_autoptr(FolderAsyncOp) op = NULL;

  g_assert (ADW_IS_ALERT_DIALOG (dialog));
  g_assert (G_IS_ASYNC_RESULT (result));
  g_assert (ctx != NULL);

  ctx->closed = TRUE;
  if (ctx->check_cancellable != NULL)
    {
      g_cancellable_cancel (ctx->check_cancellable);
      g_clear_object (&ctx->check_cancellable);
    }

  response = adw_alert_dialog_choose_finish (dialog, result);
  if (g_strcmp0 (response, ctx->confirm_id) != 0)
    return;

  if (ctx->panel->cancellable == NULL ||
      g_cancellable_is_cancelled (ctx->panel->cancellable))
    return;

  text = gtk_editable_get_text (GTK_EDITABLE (ctx->entry));
  if (text == NULL)
    text = "";

  status = editor_folder_validate_name (text, strlen (text));
  if (status != EDITOR_FOLDER_NAME_VALID)
    return;

  if (ctx->kind == FOLDER_PROMPT_RENAME &&
      g_strcmp0 (text, ctx->orig_name) == 0)
    return;

  dest = g_file_get_child (ctx->target_dir, text);

  op = g_new0 (FolderAsyncOp, 1);
  op->panel = g_object_ref (ctx->panel);
  op->dest = g_object_ref (dest);
  op->target_dir = g_object_ref (ctx->target_dir);
  op->is_dir = ctx->is_dir;

  switch (ctx->kind)
    {
    case FOLDER_PROMPT_NEW_FILE:
      g_file_create_async (dest,
                           G_FILE_CREATE_NONE,
                           G_PRIORITY_DEFAULT,
                           ctx->panel->cancellable,
                           on_create_file_cb,
                           g_steal_pointer (&op));
      break;

    case FOLDER_PROMPT_NEW_FOLDER:
      g_file_make_directory_async (dest,
                                   G_PRIORITY_DEFAULT,
                                   ctx->panel->cancellable,
                                   on_make_directory_cb,
                                   g_steal_pointer (&op));
      break;

    case FOLDER_PROMPT_RENAME:
      op->source = g_object_ref (ctx->source_file);
      g_file_move_async (ctx->source_file,
                         dest,
                         G_FILE_COPY_NONE,
                         G_PRIORITY_DEFAULT,
                         ctx->panel->cancellable,
                         NULL, NULL,
                         on_rename_cb,
                         g_steal_pointer (&op));
      break;

    default:
      g_assert_not_reached ();
    }
}

static void
present_name_prompt (EditorFolderPanel *self,
                     FolderPromptKind   kind,
                     GFile             *target_dir,
                     GFile             *source_file,
                     gboolean           is_dir)
{
  GtkRoot *root;
  AdwDialog *dialog;
  GtkWidget *box;
  GtkWidget *entry;
  GtkWidget *error_label;
  FolderPromptContext *ctx;
  g_autofree char *heading = NULL;
  g_autofree char *orig_name = NULL;
  const char *confirm_id;
  const char *confirm_label;

  g_assert (EDITOR_IS_FOLDER_PANEL (self));
  g_assert (G_IS_FILE (target_dir));
  g_assert (kind != FOLDER_PROMPT_RENAME || G_IS_FILE (source_file));

  root = gtk_widget_get_root (GTK_WIDGET (self));
  if (root == NULL)
    return;

  ctx = g_new0 (FolderPromptContext, 1);
  ctx->panel = g_object_ref (self);
  ctx->kind = kind;
  ctx->target_dir = g_object_ref (target_dir);
  ctx->is_dir = is_dir;
  ctx->stem_end = -1;

  if (source_file != NULL)
    {
      ctx->source_file = g_object_ref (source_file);
      orig_name = g_file_get_basename (source_file);
      ctx->orig_name = g_strdup (orig_name);
    }

  switch (kind)
    {
    case FOLDER_PROMPT_NEW_FILE:
      heading = g_strdup (_("New File"));
      confirm_id = "create";
      confirm_label = _("_Create");
      break;

    case FOLDER_PROMPT_NEW_FOLDER:
      heading = g_strdup (_("New Folder"));
      confirm_id = "create";
      confirm_label = _("_Create");
      break;

    case FOLDER_PROMPT_RENAME:
      /* translators: %s is replaced with the file or folder name */
      heading = g_strdup_printf (_("Rename “%s”"), orig_name ? orig_name : "");
      confirm_id = "rename";
      confirm_label = _("_Rename");
      ctx->stem_end = editor_folder_rename_selection_end (orig_name, is_dir);
      break;

    default:
      folder_prompt_context_free (ctx);
      g_assert_not_reached ();
      return;
    }

  ctx->confirm_id = g_strdup (confirm_id);

  dialog = adw_alert_dialog_new (heading, NULL);
  adw_alert_dialog_add_responses (ADW_ALERT_DIALOG (dialog),
                                  "cancel", _("_Cancel"),
                                  confirm_id, confirm_label,
                                  NULL);
  adw_alert_dialog_set_response_appearance (ADW_ALERT_DIALOG (dialog),
                                            confirm_id,
                                            ADW_RESPONSE_SUGGESTED);
  adw_alert_dialog_set_default_response (ADW_ALERT_DIALOG (dialog), confirm_id);
  adw_alert_dialog_set_close_response (ADW_ALERT_DIALOG (dialog), "cancel");
  adw_alert_dialog_set_response_enabled (ADW_ALERT_DIALOG (dialog), confirm_id, FALSE);

  box = gtk_box_new (GTK_ORIENTATION_VERTICAL, 6);
  entry = gtk_entry_new ();
  gtk_widget_set_hexpand (entry, TRUE);
  gtk_entry_set_activates_default (GTK_ENTRY (entry), TRUE);

  if (kind == FOLDER_PROMPT_NEW_FILE)
    gtk_entry_set_placeholder_text (GTK_ENTRY (entry), _("filename.txt"));
  else if (kind == FOLDER_PROMPT_NEW_FOLDER)
    gtk_entry_set_placeholder_text (GTK_ENTRY (entry), _("folder-name"));
  else if (orig_name != NULL)
    gtk_editable_set_text (GTK_EDITABLE (entry), orig_name);

  error_label = gtk_label_new ("");
  gtk_label_set_xalign (GTK_LABEL (error_label), 0.0f);
  gtk_label_set_wrap (GTK_LABEL (error_label), TRUE);
  gtk_widget_add_css_class (error_label, "error");
  gtk_widget_add_css_class (error_label, "caption");
  gtk_widget_set_visible (error_label, FALSE);

  gtk_box_append (GTK_BOX (box), entry);
  gtk_box_append (GTK_BOX (box), error_label);
  adw_alert_dialog_set_extra_child (ADW_ALERT_DIALOG (dialog), box);
  adw_dialog_set_focus (dialog, entry);

  ctx->dialog = ADW_ALERT_DIALOG (dialog);
  ctx->entry = entry;
  ctx->error_label = error_label;

  g_object_set_data_full (G_OBJECT (dialog),
                          "folder-prompt-context",
                          ctx,
                          (GDestroyNotify) folder_prompt_context_free);

  g_signal_connect (entry, "changed", G_CALLBACK (on_prompt_entry_changed_cb), ctx);
  g_signal_connect (entry, "notify::has-focus", G_CALLBACK (on_prompt_entry_notify_focus_cb), ctx);

  update_prompt_validation (ctx);

  adw_alert_dialog_choose (ADW_ALERT_DIALOG (dialog),
                           GTK_WIDGET (root),
                           self->cancellable,
                           on_name_dialog_choose_cb,
                           ctx);
}

static void
on_delete_dialog_choose_cb (GObject      *object,
                            GAsyncResult *result,
                            gpointer      user_data)
{
  AdwAlertDialog *dialog = ADW_ALERT_DIALOG (object);
  g_autoptr(FolderAsyncOp) op = user_data;
  const char *response;

  g_assert (ADW_IS_ALERT_DIALOG (dialog));
  g_assert (G_IS_ASYNC_RESULT (result));
  g_assert (op != NULL);

  response = adw_alert_dialog_choose_finish (dialog, result);
  if (g_strcmp0 (response, "trash") != 0)
    return;

  if (op->panel->cancellable == NULL ||
      g_cancellable_is_cancelled (op->panel->cancellable))
    return;

  g_file_trash_async (op->source,
                      G_PRIORITY_DEFAULT,
                      op->panel->cancellable,
                      on_trash_cb,
                      g_steal_pointer (&op));
}

static void
on_action_new_file_cb (GSimpleAction *action,
                       GVariant      *parameter,
                       gpointer       user_data)
{
  EditorFolderPanel *self = EDITOR_FOLDER_PANEL (user_data);

  if (self->context_target_dir == NULL)
    return;

  present_name_prompt (self, FOLDER_PROMPT_NEW_FILE, self->context_target_dir, NULL, FALSE);
}

static void
on_action_new_folder_cb (GSimpleAction *action,
                         GVariant      *parameter,
                         gpointer       user_data)
{
  EditorFolderPanel *self = EDITOR_FOLDER_PANEL (user_data);

  if (self->context_target_dir == NULL)
    return;

  present_name_prompt (self, FOLDER_PROMPT_NEW_FOLDER, self->context_target_dir, NULL, TRUE);
}

static void
on_action_rename_cb (GSimpleAction *action,
                     GVariant      *parameter,
                     gpointer       user_data)
{
  EditorFolderPanel *self = EDITOR_FOLDER_PANEL (user_data);
  g_autoptr(GFile) parent = NULL;

  if (self->context_file == NULL || self->folder == NULL)
    return;

  if (g_file_equal (self->context_file, self->folder))
    return;

  parent = g_file_get_parent (self->context_file);
  if (parent == NULL)
    return;

  present_name_prompt (self,
                       FOLDER_PROMPT_RENAME,
                       parent,
                       self->context_file,
                       self->context_is_dir);
}

static void
on_action_delete_cb (GSimpleAction *action,
                     GVariant      *parameter,
                     gpointer       user_data)
{
  EditorFolderPanel *self = EDITOR_FOLDER_PANEL (user_data);
  GtkRoot *root;
  AdwDialog *dialog;
  EditorSession *session;
  g_autofree char *basename = NULL;
  g_autofree char *heading = NULL;
  g_autoptr(GString) body = NULL;
  g_autoptr(FolderAsyncOp) op = NULL;
  guint n_open = 0;
  guint n_modified = 0;

  if (self->context_file == NULL || self->folder == NULL)
    return;

  if (g_file_equal (self->context_file, self->folder))
    return;

  root = gtk_widget_get_root (GTK_WIDGET (self));
  if (root == NULL)
    return;

  if (EDITOR_APPLICATION_DEFAULT != NULL &&
      (session = editor_application_get_session (EDITOR_APPLICATION_DEFAULT)))
    _editor_session_count_affected_pages (session,
                                          self->context_file,
                                          self->context_is_dir,
                                          &n_open,
                                          &n_modified);

  basename = g_file_get_basename (self->context_file);
  /* translators: %s is replaced with the file or folder name */
  heading = g_strdup_printf (_("Move “%s” to Trash?"), basename ? basename : "");

  body = g_string_new (NULL);
  if (self->context_is_dir)
    g_string_append (body, _("This folder and its contents will be moved to the Trash."));
  else
    g_string_append (body, _("This file will be moved to the Trash."));

  if (n_modified > 0)
    {
      g_string_append (body, "\n\n");
      g_string_append_printf (body,
                              ngettext ("%u open tab has unsaved changes and will remain open as an unsaved draft.",
                                        "%u open tabs have unsaved changes and will remain open as unsaved drafts.",
                                        n_modified),
                              n_modified);
    }
  else if (n_open > 0)
    {
      g_string_append (body, "\n\n");
      g_string_append_printf (body,
                              ngettext ("%u unmodified open tab will be closed.",
                                        "%u unmodified open tabs will be closed.",
                                        n_open),
                              n_open);
    }

  dialog = adw_alert_dialog_new (heading, body->str);
  adw_alert_dialog_add_responses (ADW_ALERT_DIALOG (dialog),
                                  "cancel", _("_Cancel"),
                                  "trash", _("_Move to Trash"),
                                  NULL);
  adw_alert_dialog_set_response_appearance (ADW_ALERT_DIALOG (dialog),
                                            "trash",
                                            ADW_RESPONSE_DESTRUCTIVE);
  adw_alert_dialog_set_default_response (ADW_ALERT_DIALOG (dialog), "cancel");
  adw_alert_dialog_set_close_response (ADW_ALERT_DIALOG (dialog), "cancel");

  op = g_new0 (FolderAsyncOp, 1);
  op->panel = g_object_ref (self);
  op->source = g_object_ref (self->context_file);
  op->is_dir = self->context_is_dir;

  adw_alert_dialog_choose (ADW_ALERT_DIALOG (dialog),
                           GTK_WIDGET (root),
                           self->cancellable,
                           on_delete_dialog_choose_cb,
                           g_steal_pointer (&op));
}

static void
set_action_enabled (EditorFolderPanel *self,
                    const char        *name,
                    gboolean           enabled)
{
  GAction *action;

  if (self->actions == NULL)
    return;

  action = g_action_map_lookup_action (G_ACTION_MAP (self->actions), name);
  if (G_IS_SIMPLE_ACTION (action))
    g_simple_action_set_enabled (G_SIMPLE_ACTION (action), enabled);
}

static void
show_context_menu_at (EditorFolderPanel *self,
                      GtkWidget         *source_widget,
                      double             x,
                      double             y,
                      GFile             *file,
                      gboolean           is_dir)
{
  graphene_point_t src_pt;
  graphene_point_t dst_pt;
  GdkRectangle rect;
  gboolean can_create;
  gboolean can_mutate;

  g_assert (EDITOR_IS_FOLDER_PANEL (self));
  g_assert (GTK_IS_WIDGET (source_widget));

  if (self->folder == NULL || self->context_menu == NULL)
    return;

  g_set_object (&self->context_file, file);
  self->context_is_dir = is_dir;

  g_clear_object (&self->context_target_dir);
  self->context_target_dir = editor_folder_resolve_target_dir (file, is_dir, self->folder);

  can_create = (self->context_target_dir != NULL);
  can_mutate = (self->context_file != NULL && !g_file_equal (self->context_file, self->folder));

  set_action_enabled (self, "new-file", can_create);
  set_action_enabled (self, "new-folder", can_create);
  set_action_enabled (self, "rename", can_mutate);
  set_action_enabled (self, "delete", can_mutate);

  src_pt = GRAPHENE_POINT_INIT ((float) x, (float) y);
  dst_pt = GRAPHENE_POINT_INIT (0.0f, 0.0f);

  if (!gtk_widget_compute_point (source_widget, GTK_WIDGET (self), &src_pt, &dst_pt))
    return;

  rect.x = (int) dst_pt.x;
  rect.y = (int) dst_pt.y;
  rect.width = 1;
  rect.height = 1;

  gtk_popover_set_pointing_to (GTK_POPOVER (self->context_menu), &rect);
  gtk_popover_popup (GTK_POPOVER (self->context_menu));
}

static void
show_context_menu_for_expander (EditorFolderPanel *self,
                                GtkTreeExpander   *expander,
                                double             x,
                                double             y)
{
  GtkTreeListRow *row;
  g_autoptr(GFileInfo) info = NULL;
  g_autoptr(GFile) file = NULL;
  gboolean is_dir;

  g_assert (EDITOR_IS_FOLDER_PANEL (self));
  g_assert (GTK_IS_TREE_EXPANDER (expander));

  row = gtk_tree_expander_get_list_row (expander);
  if (row == NULL || self->folder == NULL)
    return;

  info = gtk_tree_list_row_get_item (row);
  if (info == NULL)
    return;

  file = get_file_for_tree_row (self, row);
  if (file == NULL)
    return;

  is_dir = (g_file_info_get_file_type (info) == G_FILE_TYPE_DIRECTORY);
  show_context_menu_at (self, GTK_WIDGET (expander), x, y, file, is_dir);
}

static void
on_row_right_click_pressed_cb (GtkGestureClick *gesture,
                               int              n_press,
                               double           x,
                               double           y,
                               gpointer         user_data)
{
  EditorFolderPanel *self = EDITOR_FOLDER_PANEL (user_data);
  GtkWidget *expander;

  if (n_press != 1 || self->folder == NULL)
    return;

  expander = gtk_event_controller_get_widget (GTK_EVENT_CONTROLLER (gesture));
  if (!GTK_IS_TREE_EXPANDER (expander))
    return;

  if (gtk_tree_expander_get_list_row (GTK_TREE_EXPANDER (expander)) == NULL)
    return;

  gtk_gesture_set_state (GTK_GESTURE (gesture), GTK_EVENT_SEQUENCE_CLAIMED);
  show_context_menu_for_expander (self, GTK_TREE_EXPANDER (expander), x, y);
}

static GtkWidget *
find_expander_from_widget (GtkWidget *widget,
                           GtkWidget *stop_at)
{
  GtkWidget *cur = widget;

  while (cur != NULL && cur != stop_at)
    {
      GtkWidget *first_child;

      if (GTK_IS_TREE_EXPANDER (cur))
        return cur;

      first_child = gtk_widget_get_first_child (cur);
      if (GTK_IS_TREE_EXPANDER (first_child))
        return first_child;

      cur = gtk_widget_get_parent (cur);
    }

  return NULL;
}

static void
on_list_view_right_click_pressed_cb (GtkGestureClick *gesture,
                                     int              n_press,
                                     double           x,
                                     double           y,
                                     gpointer         user_data)
{
  EditorFolderPanel *self = EDITOR_FOLDER_PANEL (user_data);
  GtkWidget *picked;
  GtkWidget *expander;

  if (n_press != 1 || self->folder == NULL)
    return;

  picked = gtk_widget_pick (GTK_WIDGET (self->list_view), x, y, GTK_PICK_DEFAULT);
  expander = find_expander_from_widget (picked, GTK_WIDGET (self->list_view));

  gtk_gesture_set_state (GTK_GESTURE (gesture), GTK_EVENT_SEQUENCE_CLAIMED);

  if (GTK_IS_TREE_EXPANDER (expander))
    {
      graphene_point_t list_pt = GRAPHENE_POINT_INIT ((float) x, (float) y);
      graphene_point_t exp_pt = GRAPHENE_POINT_INIT (0.0f, 0.0f);

      if (gtk_widget_compute_point (GTK_WIDGET (self->list_view), expander, &list_pt, &exp_pt))
        {
          show_context_menu_for_expander (self, GTK_TREE_EXPANDER (expander), exp_pt.x, exp_pt.y);
          return;
        }
    }

  show_context_menu_at (self, GTK_WIDGET (self->list_view), x, y, NULL, FALSE);
}

static gboolean
on_list_view_key_pressed_cb (GtkEventControllerKey *controller,
                             guint                  keyval,
                             guint                  keycode,
                             GdkModifierType        state,
                             gpointer               user_data)
{
  EditorFolderPanel *self = EDITOR_FOLDER_PANEL (user_data);
  GdkModifierType mods;
  GtkRoot *root;
  GtkWidget *focus;
  GtkWidget *expander = NULL;

  if (self->folder == NULL)
    return FALSE;

  mods = state & gtk_accelerator_get_default_mod_mask ();

  if (!((keyval == GDK_KEY_Menu && mods == 0) ||
        (keyval == GDK_KEY_F10 && mods == GDK_SHIFT_MASK)))
    return FALSE;

  root = gtk_widget_get_root (GTK_WIDGET (self));
  focus = root != NULL ? gtk_root_get_focus (root) : NULL;

  if (focus != NULL &&
      gtk_widget_is_ancestor (focus, GTK_WIDGET (self->list_view)))
    expander = find_expander_from_widget (focus, GTK_WIDGET (self->list_view));

  if (GTK_IS_TREE_EXPANDER (expander))
    show_context_menu_for_expander (self,
                                    GTK_TREE_EXPANDER (expander),
                                    16.0,
                                    (double) gtk_widget_get_height (expander) / 2.0);
  else
    show_context_menu_at (self, GTK_WIDGET (self->list_view), 16.0, 16.0, NULL, FALSE);

  return TRUE;
}

static int
compare_file_info (gconstpointer a,
                   gconstpointer b,
                   gpointer      user_data)
{
  GFileInfo *info_a = (GFileInfo *)a;
  GFileInfo *info_b = (GFileInfo *)b;
  gboolean is_dir_a, is_dir_b;
  const char *name_a, *name_b;

  if (info_a == info_b)
    return 0;
  if (info_a == NULL)
    return 1;
  if (info_b == NULL)
    return -1;

  is_dir_a = (g_file_info_get_file_type (info_a) == G_FILE_TYPE_DIRECTORY);
  is_dir_b = (g_file_info_get_file_type (info_b) == G_FILE_TYPE_DIRECTORY);

  if (is_dir_a != is_dir_b)
    return is_dir_a ? -1 : 1;

  name_a = g_file_info_get_display_name (info_a);
  if (name_a == NULL)
    name_a = g_file_info_get_name (info_a);

  name_b = g_file_info_get_display_name (info_b);
  if (name_b == NULL)
    name_b = g_file_info_get_name (info_b);

  if (name_a == NULL && name_b == NULL)
    return 0;
  if (name_a == NULL)
    return 1;
  if (name_b == NULL)
    return -1;

  return g_utf8_collate (name_a, name_b);
}

static gboolean
match_file_info (gpointer item,
                 gpointer user_data)
{
  GFileInfo *info = G_FILE_INFO (item);
  EditorFolderPanel *self = user_data;
  const char *name;

  if (info == NULL)
    return FALSE;

  name = g_file_info_get_name (info);
  if (name == NULL)
    return FALSE;

  /* Always ignore .git directory to avoid recursion and clutter */
  if (g_strcmp0 (name, ".git") == 0)
    return FALSE;

  if (self->filter_text != NULL && self->filter_text[0] != '\0')
    {
      const char *display_name = g_file_info_get_display_name (info);
      g_autofree char *casefold = NULL;

      if (g_file_info_get_file_type (info) == G_FILE_TYPE_DIRECTORY)
        return TRUE;

      if (display_name == NULL)
        display_name = name;

      casefold = g_utf8_casefold (display_name, -1);
      return strstr (casefold, self->filter_text) != NULL;
    }

  return TRUE;
}

static GListModel *
create_folder_model (EditorFolderPanel *self,
                     GFile             *dir)
{
  GtkDirectoryList *dir_list;
  GtkFilterListModel *filter_model;
  GtkSortListModel *sort_model;

  g_assert (EDITOR_IS_FOLDER_PANEL (self));
  g_assert (G_IS_FILE (dir));

  dir_list = gtk_directory_list_new ("standard::name,standard::display-name,standard::symbolic-icon,standard::type,standard::is-hidden,standard::is-backup,standard::file", dir);
  gtk_directory_list_set_monitored (dir_list, TRUE);

  filter_model = gtk_filter_list_model_new (G_LIST_MODEL (dir_list),
                                            g_object_ref (GTK_FILTER (self->filter)));

  sort_model = gtk_sort_list_model_new (G_LIST_MODEL (filter_model),
                                        g_object_ref (GTK_SORTER (self->sorter)));

  return G_LIST_MODEL (sort_model);
}

static GListModel *
create_tree_model_func (gpointer item,
                        gpointer user_data)
{
  EditorFolderPanel *self = user_data;
  GFileInfo *info = G_FILE_INFO (item);
  GFile *file;

  if (info == NULL)
    return NULL;

  if (g_file_info_get_file_type (info) != G_FILE_TYPE_DIRECTORY)
    return NULL;

  file = G_FILE (g_file_info_get_attribute_object (info, "standard::file"));
  if (file == NULL)
    return NULL;

  return create_folder_model (self, file);
}

static void
on_list_view_activate_cb (EditorFolderPanel *self,
                          guint              position,
                          GtkListView       *list_view)
{
  GtkSelectionModel *selection_model;
  g_autoptr(GtkTreeListRow) row = NULL;
  g_autoptr(GFileInfo) info = NULL;

  g_assert (EDITOR_IS_FOLDER_PANEL (self));
  g_assert (GTK_IS_LIST_VIEW (list_view));

  selection_model = gtk_list_view_get_model (list_view);
  if (selection_model == NULL)
    return;

  row = g_list_model_get_item (G_LIST_MODEL (selection_model), position);
  if (row == NULL)
    return;

  info = gtk_tree_list_row_get_item (row);
  if (info == NULL)
    return;

  if (g_file_info_get_file_type (info) == G_FILE_TYPE_DIRECTORY)
    {
      gboolean expanded = gtk_tree_list_row_get_expanded (row);
      gtk_tree_list_row_set_expanded (row, !expanded);
    }
  else
    {
      g_autoptr(GFile) file = get_file_for_tree_row (self, row);
      if (file != NULL)
        editor_folder_panel_open_file (self, file);
    }
}

static void
on_factory_setup_cb (GtkSignalListItemFactory *factory,
                     GtkListItem              *list_item,
                     gpointer                  user_data)
{
  EditorFolderPanel *self = EDITOR_FOLDER_PANEL (user_data);
  GtkWidget *expander = gtk_tree_expander_new ();
  GtkWidget *box = gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 6);
  GtkWidget *icon = gtk_image_new ();
  GtkWidget *label = gtk_label_new (NULL);
  GtkGesture *gesture;

  gtk_widget_set_margin_top (box, 2);
  gtk_widget_set_margin_bottom (box, 2);

  gtk_image_set_pixel_size (GTK_IMAGE (icon), 16);

  gtk_label_set_xalign (GTK_LABEL (label), 0.0);
  gtk_label_set_ellipsize (GTK_LABEL (label), PANGO_ELLIPSIZE_END);
  gtk_widget_set_hexpand (label, TRUE);

  gtk_box_append (GTK_BOX (box), icon);
  gtk_box_append (GTK_BOX (box), label);

  gtk_tree_expander_set_child (GTK_TREE_EXPANDER (expander), box);

  gesture = gtk_gesture_click_new ();
  gtk_gesture_single_set_button (GTK_GESTURE_SINGLE (gesture), GDK_BUTTON_SECONDARY);
  g_signal_connect_object (gesture,
                           "pressed",
                           G_CALLBACK (on_row_right_click_pressed_cb),
                           self,
                           0);
  gtk_widget_add_controller (expander, GTK_EVENT_CONTROLLER (gesture));

  gtk_list_item_set_child (list_item, expander);
}

static void
on_factory_bind_cb (GtkSignalListItemFactory *factory,
                    GtkListItem              *list_item,
                    gpointer                  user_data)
{
  GtkWidget *expander;
  GtkWidget *box;
  GtkWidget *icon;
  GtkWidget *label;
  GtkTreeListRow *row;
  g_autoptr(GFileInfo) info = NULL;

  expander = gtk_list_item_get_child (list_item);
  box = gtk_tree_expander_get_child (GTK_TREE_EXPANDER (expander));
  icon = gtk_widget_get_first_child (box);
  label = gtk_widget_get_next_sibling (icon);

  row = gtk_list_item_get_item (list_item);
  if (row == NULL)
    return;

  gtk_tree_expander_set_list_row (GTK_TREE_EXPANDER (expander), row);

  info = gtk_tree_list_row_get_item (row);
  if (info != NULL)
    {
      const char *display_name = g_file_info_get_display_name (info);
      GIcon *gicon;

      if (display_name == NULL)
        display_name = g_file_info_get_name (info);

      gtk_label_set_text (GTK_LABEL (label), display_name ? display_name : "");

      gicon = g_file_info_get_symbolic_icon (info);
      if (gicon != NULL)
        gtk_image_set_from_gicon (GTK_IMAGE (icon), gicon);
      else if (g_file_info_get_file_type (info) == G_FILE_TYPE_DIRECTORY)
        gtk_image_set_from_icon_name (GTK_IMAGE (icon), "folder-symbolic");
      else
        gtk_image_set_from_icon_name (GTK_IMAGE (icon), "text-x-generic-symbolic");

      if (g_file_info_get_is_hidden (info))
        gtk_widget_add_css_class (label, "dim-label");
      else
        gtk_widget_remove_css_class (label, "dim-label");
    }
}

static void
on_factory_unbind_cb (GtkSignalListItemFactory *factory,
                      GtkListItem              *list_item,
                      gpointer                  user_data)
{
  GtkWidget *expander = gtk_list_item_get_child (list_item);
  if (expander != NULL)
    gtk_tree_expander_set_list_row (GTK_TREE_EXPANDER (expander), NULL);
}

static void
on_factory_teardown_cb (GtkSignalListItemFactory *factory,
                        GtkListItem              *list_item,
                        gpointer                  user_data)
{
  gtk_list_item_set_child (list_item, NULL);
}

static void
on_search_entry_changed_cb (EditorFolderPanel *self,
                            GtkSearchEntry    *search_entry)
{
  const char *text;

  g_assert (EDITOR_IS_FOLDER_PANEL (self));
  g_assert (GTK_IS_SEARCH_ENTRY (search_entry));

  text = gtk_editable_get_text (GTK_EDITABLE (search_entry));

  g_free (self->filter_text);
  if (text != NULL && text[0] != '\0')
    self->filter_text = g_utf8_casefold (text, -1);
  else
    self->filter_text = NULL;

  if (self->filter != NULL)
    gtk_filter_changed (GTK_FILTER (self->filter), GTK_FILTER_CHANGE_DIFFERENT);
}

static void
on_search_entry_stop_search_cb (EditorFolderPanel *self,
                                GtkSearchEntry    *search_entry)
{
  g_assert (EDITOR_IS_FOLDER_PANEL (self));
  g_assert (GTK_IS_SEARCH_ENTRY (search_entry));

  gtk_editable_set_text (GTK_EDITABLE (search_entry), "");
}

static void
editor_folder_panel_dispose (GObject *object)
{
  EditorFolderPanel *self = (EditorFolderPanel *)object;
  GtkWidget *child;

  if (self->cancellable != NULL)
    {
      g_cancellable_cancel (self->cancellable);
      g_clear_object (&self->cancellable);
    }

  if (self->context_menu != NULL)
    {
      gtk_popover_popdown (GTK_POPOVER (self->context_menu));
      gtk_widget_unparent (GTK_WIDGET (self->context_menu));
      self->context_menu = NULL;
    }

  if (self->list_view != NULL)
    gtk_list_view_set_model (self->list_view, NULL);

  g_clear_object (&self->context_file);
  g_clear_object (&self->context_target_dir);
  g_clear_object (&self->actions);
  g_clear_object (&self->folder);
  g_clear_object (&self->tree_model);
  g_clear_object (&self->sorter);
  g_clear_object (&self->filter);
  g_clear_pointer (&self->filter_text, g_free);

  gtk_widget_dispose_template (GTK_WIDGET (self), EDITOR_TYPE_FOLDER_PANEL);

  while ((child = gtk_widget_get_first_child (GTK_WIDGET (self))))
    gtk_widget_unparent (child);

  G_OBJECT_CLASS (editor_folder_panel_parent_class)->dispose (object);
}

static void
editor_folder_panel_get_property (GObject    *object,
                                  guint       prop_id,
                                  GValue     *value,
                                  GParamSpec *pspec)
{
  EditorFolderPanel *self = EDITOR_FOLDER_PANEL (object);

  switch (prop_id)
    {
    case PROP_FOLDER:
      g_value_set_object (value, editor_folder_panel_get_folder (self));
      break;

    default:
      G_OBJECT_WARN_INVALID_PROPERTY_ID (object, prop_id, pspec);
    }
}

static void
editor_folder_panel_set_property (GObject      *object,
                                  guint         prop_id,
                                  const GValue *value,
                                  GParamSpec   *pspec)
{
  EditorFolderPanel *self = EDITOR_FOLDER_PANEL (object);

  switch (prop_id)
    {
    case PROP_FOLDER:
      editor_folder_panel_set_folder (self, g_value_get_object (value));
      break;

    default:
      G_OBJECT_WARN_INVALID_PROPERTY_ID (object, prop_id, pspec);
    }
}

static void
editor_folder_panel_class_init (EditorFolderPanelClass *klass)
{
  GObjectClass *object_class = G_OBJECT_CLASS (klass);
  GtkWidgetClass *widget_class = GTK_WIDGET_CLASS (klass);

  object_class->dispose = editor_folder_panel_dispose;
  object_class->get_property = editor_folder_panel_get_property;
  object_class->set_property = editor_folder_panel_set_property;

  properties[PROP_FOLDER] =
    g_param_spec_object ("folder",
                         NULL,
                         NULL,
                         G_TYPE_FILE,
                         (G_PARAM_READWRITE |
                          G_PARAM_EXPLICIT_NOTIFY |
                          G_PARAM_STATIC_STRINGS));

  g_object_class_install_properties (object_class, N_PROPS, properties);

  signals[OPEN_FILE] =
    g_signal_new ("open-file",
                  G_TYPE_FROM_CLASS (klass),
                  G_SIGNAL_RUN_LAST,
                  0,
                  NULL, NULL,
                  NULL,
                  G_TYPE_NONE,
                  1,
                  G_TYPE_FILE);

  gtk_widget_class_set_layout_manager_type (widget_class, GTK_TYPE_BIN_LAYOUT);
  gtk_widget_class_set_template_from_resource (widget_class, "/org/gnome/TextEditor/ui/editor-folder-panel.ui");

  gtk_widget_class_bind_template_child (widget_class, EditorFolderPanel, header_box);
  gtk_widget_class_bind_template_child (widget_class, EditorFolderPanel, header_icon);
  gtk_widget_class_bind_template_child (widget_class, EditorFolderPanel, folder_name_label);
  gtk_widget_class_bind_template_child (widget_class, EditorFolderPanel, open_folder_button);
  gtk_widget_class_bind_template_child (widget_class, EditorFolderPanel, search_entry);
  gtk_widget_class_bind_template_child (widget_class, EditorFolderPanel, stack);
  gtk_widget_class_bind_template_child (widget_class, EditorFolderPanel, empty_page);
  gtk_widget_class_bind_template_child (widget_class, EditorFolderPanel, scrolled_window);
  gtk_widget_class_bind_template_child (widget_class, EditorFolderPanel, list_view);

  gtk_widget_class_bind_template_callback (widget_class, on_search_entry_changed_cb);
  gtk_widget_class_bind_template_callback (widget_class, on_search_entry_stop_search_cb);
  gtk_widget_class_bind_template_callback (widget_class, on_list_view_activate_cb);
}

static const GActionEntry folder_action_entries[] = {
  { "new-file", on_action_new_file_cb },
  { "new-folder", on_action_new_folder_cb },
  { "rename", on_action_rename_cb },
  { "delete", on_action_delete_cb },
};

static void
editor_folder_panel_init (EditorFolderPanel *self)
{
  GtkListItemFactory *factory;
  g_autoptr(GMenu) menu = NULL;
  g_autoptr(GMenu) create_section = NULL;
  g_autoptr(GMenu) edit_section = NULL;
  GtkGesture *empty_gesture;
  GtkEventController *key_controller;

  gtk_widget_init_template (GTK_WIDGET (self));

  self->cancellable = g_cancellable_new ();
  self->sorter = gtk_custom_sorter_new (compare_file_info, self, NULL);
  self->filter = gtk_custom_filter_new (match_file_info, self, NULL);

  self->actions = g_simple_action_group_new ();
  g_action_map_add_action_entries (G_ACTION_MAP (self->actions),
                                   folder_action_entries,
                                   G_N_ELEMENTS (folder_action_entries),
                                   self);
  gtk_widget_insert_action_group (GTK_WIDGET (self),
                                  "folder",
                                  G_ACTION_GROUP (self->actions));

  create_section = g_menu_new ();
  g_menu_append (create_section, _("_New File…"), "folder.new-file");
  g_menu_append (create_section, _("New _Folder…"), "folder.new-folder");

  edit_section = g_menu_new ();
  g_menu_append (edit_section, _("_Rename…"), "folder.rename");
  g_menu_append (edit_section, _("_Delete…"), "folder.delete");

  menu = g_menu_new ();
  g_menu_append_section (menu, NULL, G_MENU_MODEL (create_section));
  g_menu_append_section (menu, NULL, G_MENU_MODEL (edit_section));

  self->context_menu = GTK_POPOVER_MENU (gtk_popover_menu_new_from_model (G_MENU_MODEL (menu)));
  gtk_popover_set_has_arrow (GTK_POPOVER (self->context_menu), FALSE);
  gtk_widget_set_halign (GTK_WIDGET (self->context_menu), GTK_ALIGN_START);
  gtk_widget_set_parent (GTK_WIDGET (self->context_menu), GTK_WIDGET (self));

  factory = gtk_signal_list_item_factory_new ();
  g_signal_connect (factory, "setup", G_CALLBACK (on_factory_setup_cb), self);
  g_signal_connect (factory, "bind", G_CALLBACK (on_factory_bind_cb), self);
  g_signal_connect (factory, "unbind", G_CALLBACK (on_factory_unbind_cb), self);
  g_signal_connect (factory, "teardown", G_CALLBACK (on_factory_teardown_cb), self);
  gtk_list_view_set_factory (self->list_view, factory);
  g_object_unref (factory);

  empty_gesture = gtk_gesture_click_new ();
  gtk_gesture_single_set_button (GTK_GESTURE_SINGLE (empty_gesture), GDK_BUTTON_SECONDARY);
  g_signal_connect_object (empty_gesture,
                           "pressed",
                           G_CALLBACK (on_list_view_right_click_pressed_cb),
                           self,
                           0);
  gtk_widget_add_controller (GTK_WIDGET (self->list_view), GTK_EVENT_CONTROLLER (empty_gesture));

  key_controller = gtk_event_controller_key_new ();
  g_signal_connect_object (key_controller,
                           "key-pressed",
                           G_CALLBACK (on_list_view_key_pressed_cb),
                           self,
                           0);
  gtk_widget_add_controller (GTK_WIDGET (self->list_view), key_controller);

  gtk_stack_set_visible_child_name (self->stack, "empty");
}

GtkWidget *
editor_folder_panel_new (void)
{
  return g_object_new (EDITOR_TYPE_FOLDER_PANEL, NULL);
}

GFile *
editor_folder_panel_get_folder (EditorFolderPanel *self)
{
  g_return_val_if_fail (EDITOR_IS_FOLDER_PANEL (self), NULL);

  return self->folder;
}

void
editor_folder_panel_set_folder (EditorFolderPanel *self,
                                GFile             *folder)
{
  g_return_if_fail (EDITOR_IS_FOLDER_PANEL (self));
  g_return_if_fail (folder == NULL || G_IS_FILE (folder));

  if (self->folder == folder)
    return;

  if (self->folder != NULL && folder != NULL && g_file_equal (self->folder, folder))
    return;

  if (self->context_menu != NULL)
    gtk_popover_popdown (GTK_POPOVER (self->context_menu));

  g_clear_object (&self->context_file);
  g_clear_object (&self->context_target_dir);

  g_set_object (&self->folder, folder);

  gtk_editable_set_text (GTK_EDITABLE (self->search_entry), "");

  if (folder == NULL)
    {
      gtk_label_set_text (self->folder_name_label, _("No Folder Open"));
      gtk_widget_set_tooltip_text (GTK_WIDGET (self->folder_name_label), NULL);
      if (self->list_view != NULL)
        gtk_list_view_set_model (self->list_view, NULL);
      g_clear_object (&self->tree_model);
      gtk_stack_set_visible_child_name (self->stack, "empty");
    }
  else
    {
      g_autofree char *basename = g_file_get_basename (folder);
      g_autofree char *path = g_file_get_parse_name (folder);
      GListModel *root_model;
      GtkNoSelection *selection;

      gtk_label_set_text (self->folder_name_label, basename ? basename : path);
      gtk_widget_set_tooltip_text (GTK_WIDGET (self->folder_name_label), path);

      if (self->list_view != NULL)
        gtk_list_view_set_model (self->list_view, NULL);
      g_clear_object (&self->tree_model);

      root_model = create_folder_model (self, folder);
      self->tree_model = gtk_tree_list_model_new (root_model, FALSE, FALSE, create_tree_model_func, self, NULL);

      selection = gtk_no_selection_new (g_object_ref (G_LIST_MODEL (self->tree_model)));
      gtk_list_view_set_model (self->list_view, GTK_SELECTION_MODEL (selection));
      g_object_unref (selection);

      gtk_stack_set_visible_child_name (self->stack, "browser");
    }

  g_object_notify_by_pspec (G_OBJECT (self), properties[PROP_FOLDER]);
}

void
_editor_folder_panel_grab_focus (EditorFolderPanel *self)
{
  g_return_if_fail (EDITOR_IS_FOLDER_PANEL (self));

  if (self->folder != NULL)
    {
      if (!gtk_widget_grab_focus (GTK_WIDGET (self->list_view)))
        gtk_widget_grab_focus (GTK_WIDGET (self->search_entry));
    }
  else
    {
      gtk_widget_grab_focus (GTK_WIDGET (self->empty_page));
    }
}
