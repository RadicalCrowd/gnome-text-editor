/* test-markdown-render.c
 *
 * Unit tests for editor-markdown-render.c
 */

#include "config.h"

#include <glib.h>
#include <string.h>

#include "editor-markdown-render.h"

static void
test_render_basic (void)
{
  g_autofree char *html = editor_markdown_render_html (
    "# Heading 1\n\nSome **bold** and *italic* text with a [link](https://example.com).",
    -1);

  g_assert_nonnull (html);
  g_assert_true (strstr (html, "<h1>Heading 1</h1>") != NULL);
  g_assert_true (strstr (html, "<strong>bold</strong>") != NULL);
  g_assert_true (strstr (html, "<em>italic</em>") != NULL);
  g_assert_true (strstr (html, "<a href=\"https://example.com\">link</a>") != NULL);
}

static void
test_render_gfm_extensions (void)
{
  const char *gfm =
    "| Col1 | Col2 |\n"
    "|---|---|\n"
    "| A | B |\n\n"
    "~~strike~~\n\n"
    "https://gnome.org\n\n"
    "- [ ] Todo\n"
    "- [x] Done\n";

  g_autofree char *html = editor_markdown_render_html (gfm, -1);

  g_assert_nonnull (html);
  g_assert_true (strstr (html, "<table>") != NULL);
  g_assert_true (strstr (html, "<th>Col1</th>") != NULL);
  g_assert_true (strstr (html, "<td>A</td>") != NULL);
  g_assert_true (strstr (html, "<del>strike</del>") != NULL);
  g_assert_true (strstr (html, "<a href=\"https://gnome.org\">https://gnome.org</a>") != NULL);
  g_assert_true (strstr (html, "type=\"checkbox\"") != NULL);
}

static void
test_render_code_block (void)
{
  const char *code =
    "```python\n"
    "print(\"hello world\")\n"
    "```\n";

  g_autofree char *html = editor_markdown_render_html (code, -1);

  g_assert_nonnull (html);
  g_assert_true (strstr (html, "<code class=\"language-python\">") != NULL);
  g_assert_true (strstr (html, "print(&quot;hello world&quot;)") != NULL);
}

static void
test_render_sanitization (void)
{
  const char *xss =
    "<script>alert(1)</script>\n"
    "<img src=x onerror=alert(1)>\n"
    "[bad](javascript:alert(1))\n";

  g_autofree char *html = editor_markdown_render_html (xss, -1);

  g_assert_nonnull (html);
  g_assert_null (strstr (html, "<script>"));
  g_assert_null (strstr (html, "onerror="));
  g_assert_null (strstr (html, "href=\"javascript:"));
}

static void
test_render_edge_cases (void)
{
  const char invalid_utf8[] = { '#', ' ', (char)0xFF, (char)0xFE, '\n', '\0' };
  g_autofree char *null_res = NULL;
  g_autofree char *empty_res = NULL;
  g_autofree char *partial = NULL;
  g_autofree char *utf8_res = NULL;

  null_res = editor_markdown_render_html (NULL, -1);
  g_assert_cmpstr (null_res, ==, "");

  empty_res = editor_markdown_render_html ("", 0);
  g_assert_cmpstr (empty_res, ==, "");

  partial = editor_markdown_render_html ("# Title\nMore text", 7);
  g_assert_true (strstr (partial, "<h1>Title</h1>") != NULL);

  utf8_res = editor_markdown_render_html (invalid_utf8, -1);
  g_assert_nonnull (utf8_res);
}

int
main (int argc, char *argv[])
{
  g_test_init (&argc, &argv, NULL);

  g_test_add_func ("/markdown/render/basic", test_render_basic);
  g_test_add_func ("/markdown/render/gfm", test_render_gfm_extensions);
  g_test_add_func ("/markdown/render/code", test_render_code_block);
  g_test_add_func ("/markdown/render/sanitization", test_render_sanitization);
  g_test_add_func ("/markdown/render/edge_cases", test_render_edge_cases);

  return g_test_run ();
}
