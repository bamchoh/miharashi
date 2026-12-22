test_options = executable('test-options',
  'test-options.c',
  dependencies: core_dep,
)
test('options', test_options, protocol: 'tap', env: ['G_TEST_SRCDIR=' + meson.current_source_dir()])
test('settings', executable('test-settings', 'test-settings.c', dependencies: core_dep), protocol: 'tap')
test('watchdog', executable('test-watchdog', 'test-watchdog.c', dependencies: core_dep), protocol: 'tap')
test('audio', executable('test-audio', 'test-audio.c', dependencies: core_dep), protocol: 'tap')
test('token', executable('test-token', 'test-token.c', dependencies: core_dep), protocol: 'tap')
test('origin', executable('test-origin', 'test-origin.c', dependencies: core_dep), protocol: 'tap')

# 実際の WebKit をヘッドレスで動かし、本物のタッチ・マウスイベントで試す
if have_launcher
  foreach name : ['keypad', 'restrict', 'recover', 'admin']
    test(name, executable('test-' + name, 'test-' + name + '.c', dependencies: [page_dep, wpe_platform_dep]),
      protocol: 'tap', timeout: 90,
      env: ['WPE_PLATFORM=headless', 'G_TEST_SRCDIR=' + meson.current_source_dir()])
  endforeach
endif

test('readonly', find_program('sh'),
  args: [files('test-readonly.sh'), files('../packaging/readonly/miharashi-readonly')])
