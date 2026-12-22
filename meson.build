project('miharashi', 'c',
  version: '0.1.0',
  meson_version: '>= 0.63',
  default_options: [
    'c_std=gnu11',
    'warning_level=2',
    'buildtype=debugoptimized',
  ],
)

cc = meson.get_compiler('c')
add_project_arguments(cc.get_supported_arguments([
  '-Wno-unused-parameter',
  '-Wno-missing-field-initializers',
]), language: 'c')

glib_dep = dependency('glib-2.0', version: '>= 2.68')
gio_dep = dependency('gio-unix-2.0', version: '>= 2.68')

conf = configuration_data()
conf.set_quoted('MIHARASHI_VERSION', meson.project_version())
configure_file(output: 'config.h', configuration: conf)
config_inc = include_directories('.')

# TOML パーサ（無改変で取り込んだもの。警告は出さない）
libtoml = static_library('tomlc17', 'third_party/tomlc17/tomlc17.c',
  override_options: ['warning_level=0'])
toml_dep = declare_dependency(link_with: libtoml,
  include_directories: include_directories('third_party/tomlc17', is_system: true))

# WPE に依存しない部分（引数解析、設定ファイル）。単体テストからも使う。
libcore = static_library('miharashi-core',
  'src/audio.c',
  'src/options.c',
  'src/origin.c',
  'src/settings.c',
  'src/token.c',
  'src/watchdog.c',
  include_directories: config_inc,
  dependencies: [glib_dep, gio_dep, toml_dep],
)
core_dep = declare_dependency(
  link_with: libcore,
  include_directories: [config_inc, include_directories('src')],
  dependencies: [glib_dep, gio_dep],
)

# WPEPlatform API が標準になった WPE WebKit 2.54 系に固定する。
wpe_version = ['>= 2.54.0', '< 2.55']
wpe_webkit_dep = dependency('wpe-webkit-2.0', version: wpe_version, required: get_option('launcher'))
wpe_platform_dep = dependency('wpe-platform-2.0', version: wpe_version, required: get_option('launcher'))

have_launcher = wpe_webkit_dep.found() and wpe_platform_dep.found()
if have_launcher
  soup_dep = dependency('libsoup-3.0', version: '>= 3.2')
  keypad_js = custom_target('keypad-js',
    input: 'src/keypad.js',
    output: 'keypad-js.h',
    command: [find_program('python3'), files('tools/embed.py'), '@INPUT@', '@OUTPUT@', 'keypad_js'],
  )
  # ページに組み込む部分。結合テストからも使う。
  libpage = static_library('miharashi-page', 
    'src/admin.c', 'src/keypad.c', 'src/platform.c', 'src/recover.c', 'src/restrict.c', keypad_js,
    dependencies: [core_dep, soup_dep, wpe_webkit_dep, wpe_platform_dep])
  page_dep = declare_dependency(link_with: libpage, dependencies: [core_dep, soup_dep, wpe_webkit_dep])

  executable('miharashi',
    'src/main.c',
    'src/shell.c',
    dependencies: [page_dep, wpe_platform_dep],
    install: true,
  )
else
  message('WPE WebKit 2.54 系（wpe-webkit-2.0 / wpe-platform-2.0）が見つからないため、miharashi 本体はビルドしません')
endif

if get_option('tests')
  subdir('tests')
endif
