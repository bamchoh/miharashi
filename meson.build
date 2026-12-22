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

conf = configuration_data()
conf.set_quoted('MIHARASHI_VERSION', meson.project_version())
configure_file(output: 'config.h', configuration: conf)
config_inc = include_directories('.')

# WPE に依存しない部分（引数解析）。単体テストからも使う。
libcore = static_library('miharashi-core',
  'src/options.c',
  include_directories: config_inc,
  dependencies: glib_dep,
)
core_dep = declare_dependency(
  link_with: libcore,
  include_directories: [config_inc, include_directories('src')],
  dependencies: glib_dep,
)

# WPEPlatform API が標準になった WPE WebKit 2.54 系に固定する。
wpe_version = ['>= 2.54.0', '< 2.55']
wpe_webkit_dep = dependency('wpe-webkit-2.0', version: wpe_version, required: get_option('launcher'))
wpe_platform_dep = dependency('wpe-platform-2.0', version: wpe_version, required: get_option('launcher'))

if wpe_webkit_dep.found() and wpe_platform_dep.found()
  executable('miharashi',
    'src/main.c',
    'src/shell.c',
    'src/platform.c',
    dependencies: [core_dep, wpe_webkit_dep, wpe_platform_dep],
    install: true,
  )
else
  message('WPE WebKit 2.54 系（wpe-webkit-2.0 / wpe-platform-2.0）が見つからないため、miharashi 本体はビルドしません')
endif

if get_option('tests')
  subdir('tests')
endif
