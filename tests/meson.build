unit_test_c_args = ['-UG_DISABLE_ASSERT']

test_view_mode = executable('test-view-mode', [
    'test-view-mode.c',
  ],
  include_directories: [
    include_directories('..'),
    include_directories('../src'),
  ],
  c_args: unit_test_c_args,
  dependencies: [
    libglib_dep,
  ],
)

test('test-view-mode', test_view_mode)

test_markdown_link = executable('test-markdown-link', [
    'test-markdown-link.c',
  ],
  include_directories: [
    include_directories('..'),
    include_directories('../src'),
  ],
  c_args: unit_test_c_args,
  dependencies: [
    libglib_dep,
  ],
)

test('test-markdown-link', test_markdown_link)

test_folder_ops = executable('test-folder-ops', [
    'test-folder-ops.c',
  ],
  include_directories: [
    include_directories('..'),
    include_directories('../src'),
  ],
  c_args: unit_test_c_args,
  dependencies: [
    libglib_dep,
  ],
)

test('test-folder-ops', test_folder_ops)

if have_markdown
  test_markdown_render = executable('test-markdown-render', [
      'test-markdown-render.c',
      '../src/editor-markdown-render.c',
    ],
    include_directories: [
      include_directories('..'),
      include_directories('../src'),
    ],
    c_args: unit_test_c_args,
    dependencies: [
      libglib_dep,
      cmark_dep,
    ],
  )

  test('markdown-render', test_markdown_render)

  if get_option('markdown_demo')
    executable('markdown-view-demo', [
        'markdown-view-demo.c',
        '../src/editor-markdown-render.c',
        '../src/editor-markdown-view.c',
        editor_resources,
      ],
      include_directories: [
        include_directories('..'),
        include_directories('../src'),
      ],
      dependencies: [
        libglib_dep,
        libgtk_dep,
        libadwaita_dep,
        cmark_dep,
        webkit_dep,
      ],
      install: false,
    )
  endif
endif
