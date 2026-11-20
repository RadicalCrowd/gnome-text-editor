/* test-folder-ops.c
 *
 * Unit tests for editor-folder-ops.h
 */

#include "config.h"

#include <glib.h>
#include <gio/gio.h>

#include "editor-folder-ops.h"

static void
test_validate_name (void)
{
  static const char embedded_nul[] = { 'b', 'a', 'd', '\0', 'n', 'a', 'm', 'e' };
  static const char invalid_utf8[] = { (char) 0xff, (char) 0xfe };

  /* Valid names */
  g_assert_cmpint (editor_folder_validate_name ("notes.md", 8), ==, EDITOR_FOLDER_NAME_VALID);
  g_assert_cmpint (editor_folder_validate_name (".gitignore", 10), ==, EDITOR_FOLDER_NAME_VALID);
  g_assert_cmpint (editor_folder_validate_name (".env.local", 10), ==, EDITOR_FOLDER_NAME_VALID);
  g_assert_cmpint (editor_folder_validate_name ("my notes.md", 11), ==, EDITOR_FOLDER_NAME_VALID);
  g_assert_cmpint (editor_folder_validate_name ("archive.tar.gz", 14), ==, EDITOR_FOLDER_NAME_VALID);
  g_assert_cmpint (editor_folder_validate_name ("caf\xc3\xa9.md", 7), ==, EDITOR_FOLDER_NAME_VALID);
  g_assert_cmpint (editor_folder_validate_name ("\xe6\x97\xa5\xe6\x9c\xac\xe8\xaa\x9e.txt", 13), ==, EDITOR_FOLDER_NAME_VALID);

  /* Empty / NULL */
  g_assert_cmpint (editor_folder_validate_name (NULL, 0), ==, EDITOR_FOLDER_NAME_EMPTY);
  g_assert_cmpint (editor_folder_validate_name ("", 0), ==, EDITOR_FOLDER_NAME_EMPTY);

  /* Relative directory components */
  g_assert_cmpint (editor_folder_validate_name (".", 1), ==, EDITOR_FOLDER_NAME_DOT);
  g_assert_cmpint (editor_folder_validate_name ("..", 2), ==, EDITOR_FOLDER_NAME_DOT);

  /* Path separator */
  g_assert_cmpint (editor_folder_validate_name ("a/b", 3), ==, EDITOR_FOLDER_NAME_HAS_SEPARATOR);
  g_assert_cmpint (editor_folder_validate_name ("/foo", 4), ==, EDITOR_FOLDER_NAME_HAS_SEPARATOR);
  g_assert_cmpint (editor_folder_validate_name ("foo/", 4), ==, EDITOR_FOLDER_NAME_HAS_SEPARATOR);

  /* Invalid chars (NUL, control chars, DEL, invalid UTF-8) */
  g_assert_cmpint (editor_folder_validate_name (embedded_nul, sizeof (embedded_nul)), ==, EDITOR_FOLDER_NAME_INVALID_CHARS);
  g_assert_cmpint (editor_folder_validate_name ("a\nb", 3), ==, EDITOR_FOLDER_NAME_INVALID_CHARS);
  g_assert_cmpint (editor_folder_validate_name ("a\tb", 3), ==, EDITOR_FOLDER_NAME_INVALID_CHARS);
  g_assert_cmpint (editor_folder_validate_name ("\x01", 1), ==, EDITOR_FOLDER_NAME_INVALID_CHARS);
  g_assert_cmpint (editor_folder_validate_name ("\x7f", 1), ==, EDITOR_FOLDER_NAME_INVALID_CHARS);
  g_assert_cmpint (editor_folder_validate_name (invalid_utf8, sizeof (invalid_utf8)), ==, EDITOR_FOLDER_NAME_INVALID_CHARS);
  g_assert_cmpint (editor_folder_validate_name ("x", (gsize) G_MAXSSIZE + 1), ==, EDITOR_FOLDER_NAME_INVALID_CHARS);

  /* Leading / trailing whitespace */
  g_assert_cmpint (editor_folder_validate_name (" foo", 4), ==, EDITOR_FOLDER_NAME_EDGE_WHITESPACE);
  g_assert_cmpint (editor_folder_validate_name ("foo ", 4), ==, EDITOR_FOLDER_NAME_EDGE_WHITESPACE);
  g_assert_cmpint (editor_folder_validate_name ("   ", 3), ==, EDITOR_FOLDER_NAME_EDGE_WHITESPACE);
  g_assert_cmpint (editor_folder_validate_name ("\xc2\xa0" "foo", 5), ==, EDITOR_FOLDER_NAME_EDGE_WHITESPACE);
}

static void
test_resolve_target_dir (void)
{
  g_autoptr(GFile) root = g_file_new_for_path ("/ws");
  g_autoptr(GFile) subdir = g_file_new_for_path ("/ws/src");
  g_autoptr(GFile) file = g_file_new_for_path ("/ws/src/main.c");
  g_autoptr(GFile) resolved = NULL;

  /* Directory row resolves to itself */
  resolved = editor_folder_resolve_target_dir (subdir, TRUE, root);
  g_assert_nonnull (resolved);
  g_assert_true (g_file_equal (resolved, subdir));
  g_clear_object (&resolved);

  /* File row resolves to parent directory */
  resolved = editor_folder_resolve_target_dir (file, FALSE, root);
  g_assert_nonnull (resolved);
  g_assert_true (g_file_equal (resolved, subdir));
  g_clear_object (&resolved);

  /* Empty space resolves to workspace root */
  resolved = editor_folder_resolve_target_dir (NULL, FALSE, root);
  g_assert_nonnull (resolved);
  g_assert_true (g_file_equal (resolved, root));
  g_clear_object (&resolved);

  /* Both NULL returns NULL */
  g_assert_null (editor_folder_resolve_target_dir (NULL, FALSE, NULL));
}

static void
test_file_is_affected (void)
{
  g_autoptr(GFile) dir_foo = g_file_new_for_path ("/ws/foo");
  g_autoptr(GFile) dir_foobar = g_file_new_for_path ("/ws/foobar");
  g_autoptr(GFile) nested = g_file_new_for_path ("/ws/foo/sub/doc.md");
  g_autoptr(GFile) sibling_file = g_file_new_for_path ("/ws/foobar/doc.md");
  g_autoptr(GFile) file_a = g_file_new_for_path ("/ws/foo/a.md");

  /* Exact matches */
  g_assert_true (editor_folder_file_is_affected (file_a, file_a, FALSE));
  g_assert_true (editor_folder_file_is_affected (dir_foo, dir_foo, TRUE));

  /* Descendant inside directory */
  g_assert_true (editor_folder_file_is_affected (nested, dir_foo, TRUE));
  g_assert_true (editor_folder_file_is_affected (file_a, dir_foo, TRUE));

  /* Sibling prefix trap: /ws/foobar must NOT match /ws/foo */
  g_assert_false (editor_folder_file_is_affected (dir_foobar, dir_foo, TRUE));
  g_assert_false (editor_folder_file_is_affected (sibling_file, dir_foo, TRUE));

  /* Non-directory target does not match children */
  g_assert_false (editor_folder_file_is_affected (nested, dir_foo, FALSE));

  /* NULL safety */
  g_assert_false (editor_folder_file_is_affected (NULL, dir_foo, TRUE));
  g_assert_false (editor_folder_file_is_affected (file_a, NULL, FALSE));
}

static void
test_rebase_file (void)
{
  g_autoptr(GFile) old_dir = g_file_new_for_path ("/ws/old");
  g_autoptr(GFile) new_dir = g_file_new_for_path ("/ws/new");
  g_autoptr(GFile) nested = g_file_new_for_path ("/ws/old/sub/a.md");
  g_autoptr(GFile) sibling = g_file_new_for_path ("/ws/old2/a.md");
  g_autoptr(GFile) old_file = g_file_new_for_path ("/ws/a.txt");
  g_autoptr(GFile) new_file = g_file_new_for_path ("/ws/a.md");
  g_autoptr(GFile) rebased = NULL;
  g_autofree char *path = NULL;

  /* Exact file rename */
  rebased = editor_folder_rebase_file (old_file, old_file, new_file, FALSE);
  g_assert_nonnull (rebased);
  g_assert_true (g_file_equal (rebased, new_file));
  g_clear_object (&rebased);

  /* Exact folder rename */
  rebased = editor_folder_rebase_file (old_dir, old_dir, new_dir, TRUE);
  g_assert_nonnull (rebased);
  g_assert_true (g_file_equal (rebased, new_dir));
  g_clear_object (&rebased);

  /* Nested file inside renamed folder */
  rebased = editor_folder_rebase_file (nested, old_dir, new_dir, TRUE);
  g_assert_nonnull (rebased);
  path = g_file_get_path (rebased);
  g_assert_cmpstr (path, ==, "/ws/new/sub/a.md");
  g_clear_object (&rebased);
  g_clear_pointer (&path, g_free);

  /* Sibling directory unaffected */
  g_assert_null (editor_folder_rebase_file (sibling, old_dir, new_dir, TRUE));

  /* Non-directory rename ignores child */
  g_assert_null (editor_folder_rebase_file (nested, old_dir, new_dir, FALSE));

  /* NULL safety */
  g_assert_null (editor_folder_rebase_file (NULL, old_dir, new_dir, TRUE));
  g_assert_null (editor_folder_rebase_file (nested, NULL, new_dir, TRUE));
  g_assert_null (editor_folder_rebase_file (nested, old_dir, NULL, TRUE));
}

static void
test_rename_selection_end (void)
{
  g_assert_cmpint (editor_folder_rename_selection_end ("foo.md", FALSE), ==, 3);
  g_assert_cmpint (editor_folder_rename_selection_end ("archive.tar.gz", FALSE), ==, 11);
  g_assert_cmpint (editor_folder_rename_selection_end (".gitignore", FALSE), ==, 10);
  g_assert_cmpint (editor_folder_rename_selection_end (".env.local", FALSE), ==, 4);
  g_assert_cmpint (editor_folder_rename_selection_end ("Makefile", FALSE), ==, 8);
  g_assert_cmpint (editor_folder_rename_selection_end ("trailing.", FALSE), ==, 9);
  g_assert_cmpint (editor_folder_rename_selection_end ("caf\xc3\xa9.md", FALSE), ==, 4);
  g_assert_cmpint (editor_folder_rename_selection_end (".caf\xc3\xa9", FALSE), ==, 5);
  g_assert_cmpint (editor_folder_rename_selection_end (".caf\xc3\xa9.txt", FALSE), ==, 5);
  g_assert_cmpint (editor_folder_rename_selection_end ("dir.v1", TRUE), ==, 6);
  g_assert_cmpint (editor_folder_rename_selection_end ("", FALSE), ==, -1);
  g_assert_cmpint (editor_folder_rename_selection_end (NULL, FALSE), ==, -1);
}

int
main (int   argc,
      char *argv[])
{
  g_test_init (&argc, &argv, NULL);

  g_test_add_func ("/folder/ops/validate-name", test_validate_name);
  g_test_add_func ("/folder/ops/resolve-target-dir", test_resolve_target_dir);
  g_test_add_func ("/folder/ops/file-is-affected", test_file_is_affected);
  g_test_add_func ("/folder/ops/rebase-file", test_rebase_file);
  g_test_add_func ("/folder/ops/rename-selection-end", test_rename_selection_end);

  return g_test_run ();
}
