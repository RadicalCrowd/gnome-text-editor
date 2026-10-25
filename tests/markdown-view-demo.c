/* markdown-view-demo.c
 *
 * Standalone demo application for testing EditorMarkdownView.
 */

#include "config.h"

#include <adwaita.h>
#include "editor-markdown-view.h"

static void
on_link_activated (EditorMarkdownView *view,
                   const char         *uri,
                   gpointer            user_data)
{
  g_print ("Demo link-activated: %s\n", uri);
}

static void
activate (GtkApplication *app,
          gpointer        user_data)
{
  GtkWidget *window;
  GtkWidget *view;
  const char *sample_markdown =
    "# Markdown Extended Preview\n\n"
    "This is a demonstration of the **GNOME Text Editor Extended** markdown preview widget.\n\n"
    "## Features\n\n"
    "- [x] Libadwaita adaptive theming\n"
    "- [x] GFM tables\n"
    "- [x] Task lists\n"
    "- [ ] Real-time synchronization (Batch D)\n\n"
    "| Feature | Status | Notes |\n"
    "| :--- | :---: | ---: |\n"
    "| Fast rendering | Ready | cmark-gfm |\n"
    "| WebKit Isolation | Ready | JS disabled |\n"
    "| Security | Enforced | CSP active |\n\n"
    "```c\n"
    "/* Sample C snippet */\n"
    "int main (int argc, char *argv[]) {\n"
    "  g_print (\"Hello from Markdown!\\n\");\n"
    "  return 0;\n"
    "}\n"
    "```\n\n"
    "> A blockquote with an [external link](https://gitlab.gnome.org/GNOME/gnome-text-editor).\n\n"
    "Test strikethrough: ~~strikethrough text~~\n";

  window = adw_application_window_new (app);
  gtk_window_set_title (GTK_WINDOW (window), "Markdown Preview Demo");
  gtk_window_set_default_size (GTK_WINDOW (window), 800, 600);

  view = editor_markdown_view_new ();
  editor_markdown_view_set_markdown (EDITOR_MARKDOWN_VIEW (view), sample_markdown);
  g_signal_connect (view, "link-activated", G_CALLBACK (on_link_activated), NULL);

  adw_application_window_set_content (ADW_APPLICATION_WINDOW (window), view);
  gtk_window_present (GTK_WINDOW (window));
}

int
main (int argc, char *argv[])
{
  g_autoptr(AdwApplication) app = NULL;

  app = adw_application_new ("org.gnome.TextEditor.MarkdownDemo", G_APPLICATION_DEFAULT_FLAGS);
  g_signal_connect (app, "activate", G_CALLBACK (activate), NULL);

  return g_application_run (G_APPLICATION (app), argc, argv);
}
