/* test-markdown-link.c
 *
 * Unit tests for editor-markdown-link.h
 */

#include "config.h"

#include <glib.h>
#include <gio/gio.h>

#include "editor-markdown-link.h"

static void
test_link_classify (void)
{
  /* External URLs */
  g_assert_cmpint (editor_markdown_link_classify ("https://gnome.org", NULL), ==, EDITOR_MARKDOWN_LINK_EXTERNAL);
  g_assert_cmpint (editor_markdown_link_classify ("http://example.com/path?a=1#b", NULL), ==, EDITOR_MARKDOWN_LINK_EXTERNAL);
  g_assert_cmpint (editor_markdown_link_classify ("HTTPS://EXAMPLE.COM", NULL), ==, EDITOR_MARKDOWN_LINK_EXTERNAL);
  g_assert_cmpint (editor_markdown_link_classify ("mailto:user@example.com", NULL), ==, EDITOR_MARKDOWN_LINK_EXTERNAL);

  /* Same-document anchors */
  g_assert_cmpint (editor_markdown_link_classify ("#heading", NULL), ==, EDITOR_MARKDOWN_LINK_ANCHOR);
  g_assert_cmpint (editor_markdown_link_classify ("about:blank#heading", NULL), ==, EDITOR_MARKDOWN_LINK_ANCHOR);
  g_assert_cmpint (editor_markdown_link_classify ("about:blank#heading", "about:blank"), ==, EDITOR_MARKDOWN_LINK_ANCHOR);
  g_assert_cmpint (editor_markdown_link_classify ("file:///home/user/doc.md#heading", "file:///home/user/doc.md"), ==, EDITOR_MARKDOWN_LINK_ANCHOR);

  /* Local / relative files */
  g_assert_cmpint (editor_markdown_link_classify ("./other.md", NULL), ==, EDITOR_MARKDOWN_LINK_LOCAL_FILE);
  g_assert_cmpint (editor_markdown_link_classify ("../Docs/Batch-C-Plan.md", NULL), ==, EDITOR_MARKDOWN_LINK_LOCAL_FILE);
  g_assert_cmpint (editor_markdown_link_classify ("sub/file.markdown#section", NULL), ==, EDITOR_MARKDOWN_LINK_LOCAL_FILE);
  g_assert_cmpint (editor_markdown_link_classify ("file:///home/user/other.md", "file:///home/user/doc.md"), ==, EDITOR_MARKDOWN_LINK_LOCAL_FILE);

  /* Blocked schemes */
  g_assert_cmpint (editor_markdown_link_classify ("javascript:alert(1)", NULL), ==, EDITOR_MARKDOWN_LINK_BLOCKED);
  g_assert_cmpint (editor_markdown_link_classify ("data:text/html,hi", NULL), ==, EDITOR_MARKDOWN_LINK_BLOCKED);
  g_assert_cmpint (editor_markdown_link_classify ("vbscript:msgbox", NULL), ==, EDITOR_MARKDOWN_LINK_BLOCKED);
  g_assert_cmpint (editor_markdown_link_classify ("ftp://files.example.com", NULL), ==, EDITOR_MARKDOWN_LINK_BLOCKED);
  g_assert_cmpint (editor_markdown_link_classify ("about:blank", NULL), ==, EDITOR_MARKDOWN_LINK_BLOCKED);

  /* Empty / NULL */
  g_assert_cmpint (editor_markdown_link_classify ("", NULL), ==, EDITOR_MARKDOWN_LINK_NONE);
  g_assert_cmpint (editor_markdown_link_classify (NULL, NULL), ==, EDITOR_MARKDOWN_LINK_NONE);
}

static void
test_link_anchor (void)
{
  const char *frag = NULL;

  g_assert_true (editor_markdown_link_is_same_document_anchor ("#heading", NULL, &frag));
  g_assert_cmpstr (frag, ==, "#heading");

  frag = NULL;
  g_assert_true (editor_markdown_link_is_same_document_anchor ("about:blank#heading", NULL, &frag));
  g_assert_cmpstr (frag, ==, "#heading");

  frag = NULL;
  g_assert_true (editor_markdown_link_is_same_document_anchor ("about:blank#heading", "about:blank", &frag));
  g_assert_cmpstr (frag, ==, "#heading");

  frag = NULL;
  g_assert_true (editor_markdown_link_is_same_document_anchor ("file:///home/user/doc.md#sec", "file:///home/user/doc.md", &frag));
  g_assert_cmpstr (frag, ==, "#sec");

  frag = NULL;
  g_assert_false (editor_markdown_link_is_same_document_anchor ("file:///home/user/doc.md#sec", "file:///home/user/other.md", &frag));
  g_assert_null (frag);

  g_assert_false (editor_markdown_link_is_same_document_anchor ("file:///home/user/doc.md", "file:///home/user/doc.md", &frag));
  g_assert_false (editor_markdown_link_is_same_document_anchor (NULL, NULL, NULL));
  g_assert_false (editor_markdown_link_is_same_document_anchor ("", NULL, NULL));
}

static void
test_link_resolve (void)
{
  g_autoptr(GFile) doc_file = g_file_new_for_path ("/home/user/vault/README.md");
  g_autoptr(GFile) doc_sub = g_file_new_for_path ("/home/user/vault/Docs/Plan.md");
  g_autoptr(GFile) ws_folder = g_file_new_for_path ("/home/user/vault");
  g_autoptr(GFile) res = NULL;
  g_autofree char *path = NULL;
  g_autofree char *frag = NULL;

  /* Relative sibling */
  res = editor_markdown_link_resolve_file ("./todo.md", doc_file, NULL, NULL);
  g_assert_nonnull (res);
  path = g_file_get_path (res);
  g_assert_cmpstr (path, ==, "/home/user/vault/todo.md");
  g_clear_object (&res);
  g_clear_pointer (&path, g_free);

  /* Parent traversal */
  res = editor_markdown_link_resolve_file ("../README.md", doc_sub, NULL, NULL);
  g_assert_nonnull (res);
  path = g_file_get_path (res);
  g_assert_cmpstr (path, ==, "/home/user/vault/README.md");
  g_clear_object (&res);
  g_clear_pointer (&path, g_free);

  /* Percent-encoded filename with fragment suffix and workspace folder fallback */
  res = editor_markdown_link_resolve_file ("Docs/Project%20Brief.md#overview", NULL, ws_folder, &frag);
  g_assert_nonnull (res);
  path = g_file_get_path (res);
  g_assert_cmpstr (path, ==, "/home/user/vault/Docs/Project Brief.md");
  g_assert_cmpstr (frag, ==, "#overview");
  g_clear_object (&res);
  g_clear_pointer (&path, g_free);
  g_clear_pointer (&frag, g_free);

  /* Direct file:// URI */
  res = editor_markdown_link_resolve_file ("file:///home/user/vault/todo.md#fragment", NULL, NULL, &frag);
  g_assert_nonnull (res);
  path = g_file_get_path (res);
  g_assert_cmpstr (path, ==, "/home/user/vault/todo.md");
  g_assert_cmpstr (frag, ==, "#fragment");
  g_clear_object (&res);
  g_clear_pointer (&path, g_free);
  g_clear_pointer (&frag, g_free);

  /* Null-byte injection rejection */
  res = editor_markdown_link_resolve_file ("bad%00file.md", doc_file, NULL, NULL);
  g_assert_null (res);

  /* NULL and empty input */
  g_assert_null (editor_markdown_link_resolve_file (NULL, doc_file, NULL, NULL));
  g_assert_null (editor_markdown_link_resolve_file ("", doc_file, NULL, NULL));

  /* Blocked non-file scheme */
  g_assert_null (editor_markdown_link_resolve_file ("javascript:alert(1)", doc_file, NULL, NULL));
}

int
main (int argc, char *argv[])
{
  g_test_init (&argc, &argv, NULL);

  g_test_add_func ("/markdown/link/classify", test_link_classify);
  g_test_add_func ("/markdown/link/anchor", test_link_anchor);
  g_test_add_func ("/markdown/link/resolve", test_link_resolve);

  return g_test_run ();
}
