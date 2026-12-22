test_options = executable('test-options',
  'test-options.c',
  dependencies: core_dep,
)
test('options', test_options, protocol: 'tap', env: ['G_TEST_SRCDIR=' + meson.current_source_dir()])
test('settings', executable('test-settings', 'test-settings.c', dependencies: core_dep), protocol: 'tap')

# 実際の WebKit をヘッドレスで動かし、本物のタッチ・マウスイベントでキーパッドを試す
if have_launcher
  test('keypad', executable('test-keypad', 'test-keypad.c', dependencies: [keypad_dep, wpe_platform_dep]),
    protocol: 'tap', timeout: 90, is_parallel: false,
    env: ['WPE_PLATFORM=headless', 'G_TEST_SRCDIR=' + meson.current_source_dir()])
endif
