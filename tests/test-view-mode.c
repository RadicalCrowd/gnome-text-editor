/* test-view-mode.c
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

#include <glib.h>

#include "editor-view-mode.h"

typedef struct {
  gboolean preview_available;
  gboolean is_markdown;
  gboolean has_file;
  gboolean pref_enabled;
  gboolean user_chose_mode;
  gboolean expected;
  const char *desc;
} TruthTableRow;

static const TruthTableRow truth_table_cases[] = {
  { FALSE, FALSE, FALSE, FALSE, FALSE, FALSE, "00000: All FALSE" },
  { FALSE, FALSE, FALSE, FALSE, TRUE,  FALSE, "00001: User chose mode only" },
  { FALSE, FALSE, FALSE, TRUE,  FALSE, FALSE, "00010: Pref enabled only" },
  { FALSE, FALSE, FALSE, TRUE,  TRUE,  FALSE, "00011: Pref enabled and user chose mode" },
  { FALSE, FALSE, TRUE,  FALSE, FALSE, FALSE, "00100: Has file only" },
  { FALSE, FALSE, TRUE,  FALSE, TRUE,  FALSE, "00101: Has file and user chose mode" },
  { FALSE, FALSE, TRUE,  TRUE,  FALSE, FALSE, "00110: Has file and pref enabled" },
  { FALSE, FALSE, TRUE,  TRUE,  TRUE,  FALSE, "00111: Has file, pref enabled, user chose mode" },
  { FALSE, TRUE,  FALSE, FALSE, FALSE, FALSE, "01000: Is markdown only" },
  { FALSE, TRUE,  FALSE, FALSE, TRUE,  FALSE, "01001: Is markdown and user chose mode" },
  { FALSE, TRUE,  FALSE, TRUE,  FALSE, FALSE, "01010: Markdown draft, pref enabled, no preview" },
  { FALSE, TRUE,  FALSE, TRUE,  TRUE,  FALSE, "01011: Markdown draft, pref enabled, user chose mode" },
  { FALSE, TRUE,  TRUE,  FALSE, FALSE, FALSE, "01100: Markdown file, pref disabled, no preview" },
  { FALSE, TRUE,  TRUE,  FALSE, TRUE,  FALSE, "01101: Markdown file, pref disabled, user chose mode" },
  { FALSE, TRUE,  TRUE,  TRUE,  FALSE, FALSE, "01110: Markdown file, pref enabled, no preview" },
  { FALSE, TRUE,  TRUE,  TRUE,  TRUE,  FALSE, "01111: Markdown file, pref enabled, user chose mode, no preview" },
  { TRUE,  FALSE, FALSE, FALSE, FALSE, FALSE, "10000: Preview available only" },
  { TRUE,  FALSE, FALSE, FALSE, TRUE,  FALSE, "10001: Preview available and user chose mode" },
  { TRUE,  FALSE, FALSE, TRUE,  FALSE, FALSE, "10010: Preview available and pref enabled" },
  { TRUE,  FALSE, FALSE, TRUE,  TRUE,  FALSE, "10011: Preview available, pref enabled, user chose mode" },
  { TRUE,  FALSE, TRUE,  FALSE, FALSE, FALSE, "10100: Non-markdown file, pref disabled" },
  { TRUE,  FALSE, TRUE,  FALSE, TRUE,  FALSE, "10101: Non-markdown file, pref disabled, user chose mode" },
  { TRUE,  FALSE, TRUE,  TRUE,  FALSE, FALSE, "10110: Non-markdown file, pref enabled" },
  { TRUE,  FALSE, TRUE,  TRUE,  TRUE,  FALSE, "10111: Non-markdown file, pref enabled, user chose mode" },
  { TRUE,  TRUE,  FALSE, FALSE, FALSE, FALSE, "11000: Markdown draft, pref disabled" },
  { TRUE,  TRUE,  FALSE, FALSE, TRUE,  FALSE, "11001: Markdown draft, pref disabled, user chose mode" },
  { TRUE,  TRUE,  FALSE, TRUE,  FALSE, FALSE, "11010: Markdown draft, pref enabled" },
  { TRUE,  TRUE,  FALSE, TRUE,  TRUE,  FALSE, "11011: Markdown draft, pref enabled, user chose mode" },
  { TRUE,  TRUE,  TRUE,  FALSE, FALSE, FALSE, "11100: Markdown file, pref disabled" },
  { TRUE,  TRUE,  TRUE,  FALSE, TRUE,  FALSE, "11101: Markdown file, pref disabled, user chose mode" },
  { TRUE,  TRUE,  TRUE,  TRUE,  FALSE, TRUE,  "11110: QUALIFYING STATE: Markdown file, pref enabled, no user override" },
  { TRUE,  TRUE,  TRUE,  TRUE,  TRUE,  FALSE, "11111: All conditions true, user chose mode overrides" },
};

static void
test_view_mode_truth_table_exhaustive (void)
{
  guint true_count = 0;
  guint false_count = 0;

  for (guint mask = 0; mask < 32; mask++)
    {
      gboolean preview_available = (mask & (1 << 4)) != 0;
      gboolean is_markdown       = (mask & (1 << 3)) != 0;
      gboolean has_file          = (mask & (1 << 2)) != 0;
      gboolean pref_enabled      = (mask & (1 << 1)) != 0;
      gboolean user_chose_mode   = (mask & (1 << 0)) != 0;

      gboolean expected = preview_available &&
                          is_markdown &&
                          has_file &&
                          pref_enabled &&
                          !user_chose_mode;

      gboolean actual = editor_view_mode_should_open_preview (preview_available,
                                                              is_markdown,
                                                              has_file,
                                                              pref_enabled,
                                                              user_chose_mode);

      if (expected)
        {
          g_assert_true (actual);
          true_count++;
        }
      else
        {
          g_assert_false (actual);
          false_count++;
        }
    }

  /* Exactly 1 state out of 32 must evaluate to TRUE */
  g_assert_cmpuint (true_count, ==, 1);
  g_assert_cmpuint (false_count, ==, 31);
}

static void
test_view_mode_truth_table_table_driven (void)
{
  g_assert_cmpuint (G_N_ELEMENTS (truth_table_cases), ==, 32);

  for (guint i = 0; i < G_N_ELEMENTS (truth_table_cases); i++)
    {
      const TruthTableRow *row = &truth_table_cases[i];
      gboolean actual = editor_view_mode_should_open_preview (row->preview_available,
                                                              row->is_markdown,
                                                              row->has_file,
                                                              row->pref_enabled,
                                                              row->user_chose_mode);
      if (row->expected)
        g_assert_true (actual);
      else
        g_assert_false (actual);
    }
}

static void
test_view_mode_qualifying_state (void)
{
  gboolean result = editor_view_mode_should_open_preview (TRUE,   /* preview_available */
                                                          TRUE,   /* is_markdown */
                                                          TRUE,   /* has_file */
                                                          TRUE,   /* pref_enabled */
                                                          FALSE); /* user_chose_mode */

  g_assert_true (result);
}

static void
test_view_mode_isolated_negations (void)
{
  /* 1. Preview support unavailable (e.g. -Dmarkdown_preview=disabled) */
  g_assert_false (editor_view_mode_should_open_preview (FALSE, TRUE, TRUE, TRUE, FALSE));

  /* 2. Language is not markdown (e.g. C source or plain text) */
  g_assert_false (editor_view_mode_should_open_preview (TRUE, FALSE, TRUE, TRUE, FALSE));

  /* 3. Document has no backing file (e.g. new unsaved draft or new tab) */
  g_assert_false (editor_view_mode_should_open_preview (TRUE, TRUE, FALSE, TRUE, FALSE));

  /* 4. Preference is disabled in GSettings */
  g_assert_false (editor_view_mode_should_open_preview (TRUE, TRUE, TRUE, FALSE, FALSE));

  /* 5. User explicitly chose mode during load */
  g_assert_false (editor_view_mode_should_open_preview (TRUE, TRUE, TRUE, TRUE, TRUE));
}

static void
test_view_mode_edge_cases_all_false (void)
{
  g_assert_false (editor_view_mode_should_open_preview (FALSE, FALSE, FALSE, FALSE, FALSE));
}

static void
test_view_mode_edge_cases_all_true (void)
{
  /* user_chose_mode is TRUE, inhibiting default preview */
  g_assert_false (editor_view_mode_should_open_preview (TRUE, TRUE, TRUE, TRUE, TRUE));
}

static void
test_view_mode_edge_cases_normalization (void)
{
  /* Test that arbitrary non-zero truthy integers are properly normalized */
  g_assert_true (editor_view_mode_should_open_preview (42, 1, 100, -1, 0));
  g_assert_false (editor_view_mode_should_open_preview (1, 1, 1, 1, 99));
  g_assert_false (editor_view_mode_should_open_preview (0, 1, 1, 1, 0));
  g_assert_false (editor_view_mode_should_open_preview (1, 0, 1, 1, 0));
  g_assert_false (editor_view_mode_should_open_preview (1, 1, 0, 1, 0));
  g_assert_false (editor_view_mode_should_open_preview (1, 1, 1, 0, 0));
}

static void
test_view_mode_user_override_invariance (void)
{
  /* Whenever user_chose_mode is TRUE, outcome must be FALSE across all 16 states */
  for (guint mask = 0; mask < 16; mask++)
    {
      gboolean preview_available = (mask & (1 << 3)) != 0;
      gboolean is_markdown       = (mask & (1 << 2)) != 0;
      gboolean has_file          = (mask & (1 << 1)) != 0;
      gboolean pref_enabled      = (mask & (1 << 0)) != 0;

      g_assert_false (editor_view_mode_should_open_preview (preview_available,
                                                            is_markdown,
                                                            has_file,
                                                            pref_enabled,
                                                            TRUE));
    }
}

static void
test_view_mode_language_helper (void)
{
  g_assert_true (editor_view_mode_is_markdown_language ("markdown"));
  g_assert_false (editor_view_mode_is_markdown_language ("markdown-extra"));
  g_assert_false (editor_view_mode_is_markdown_language ("markdown_extra"));
  g_assert_false (editor_view_mode_is_markdown_language ("c"));
  g_assert_false (editor_view_mode_is_markdown_language ("python3"));
  g_assert_false (editor_view_mode_is_markdown_language (""));
  g_assert_false (editor_view_mode_is_markdown_language (NULL));
}

int
main (int argc, char *argv[])
{
  g_test_init (&argc, &argv, NULL);

  g_test_add_func ("/view-mode/truth-table/exhaustive", test_view_mode_truth_table_exhaustive);
  g_test_add_func ("/view-mode/truth-table/table-driven", test_view_mode_truth_table_table_driven);
  g_test_add_func ("/view-mode/qualifying-state", test_view_mode_qualifying_state);
  g_test_add_func ("/view-mode/isolated-negations", test_view_mode_isolated_negations);
  g_test_add_func ("/view-mode/edge-cases/all-false", test_view_mode_edge_cases_all_false);
  g_test_add_func ("/view-mode/edge-cases/all-true", test_view_mode_edge_cases_all_true);
  g_test_add_func ("/view-mode/edge-cases/normalization", test_view_mode_edge_cases_normalization);
  g_test_add_func ("/view-mode/user-override-invariance", test_view_mode_user_override_invariance);
  g_test_add_func ("/view-mode/language-helper", test_view_mode_language_helper);

  return g_test_run ();
}
