test_options = executable('test-options',
  'test-options.c',
  dependencies: core_dep,
)
test('options', test_options, protocol: 'tap', env: ['G_TEST_SRCDIR=' + meson.current_source_dir()])
