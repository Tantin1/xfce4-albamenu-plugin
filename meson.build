project('xfce4-albamenu-plugin', 'c', version: '0.2.0',
        meson_version: '>=0.60', default_options: ['c_std=c11', 'warning_level=2'])

gtk = dependency('gtk+-3.0', version: '>=3.24')
panel = dependency('libxfce4panel-2.0', version: '>=4.20')
exo = dependency('exo-2')
garcon = dependency('garcon-1', version: '>=4.18')
util = dependency('libxfce4util-1.0', version: '>=4.18')
xfconf = dependency('libxfconf-0', version: '>=4.18')
gio = dependency('gio-unix-2.0', version: '>=2.64')
layer = dependency('gtk-layer-shell-0', version: '>=0.6', required: false)
i18n = import('i18n')
domain = meson.project_name()
config = configuration_data()
config.set_quoted('GETTEXT_PACKAGE', domain)
config.set_quoted('LOCALEDIR', get_option('prefix') / get_option('localedir'))
config.set10('HAVE_LAYER_SHELL', layer.found())
config.set_quoted('VERSION', meson.project_version())
config.set_quoted('PACKAGE_URL', 'https://github.com/Tantin1/xfce4-albamenu-plugin')
configure_file(output: 'config.h', configuration: config)
add_project_arguments('-Wformat=2', '-Wno-unused-parameter', language: 'c')

cc = meson.get_compiler('c')
inc = include_directories('src')
core = static_library('alba-core', 'src/ranking.c', 'src/catalog.c', 'src/options.c',
                      dependencies: [gio, garcon], pic: true, gnu_symbol_visibility: 'hidden')
shared_module('albamenu', 'src/plugin.c', 'src/menu.c', 'src/widgets.c', 'src/views.c', 'src/home.c',
              'src/pages.c', 'src/keys.c', 'src/components.c', 'src/files.c', 'src/actions.c', 'src/drag.c', 'src/icons.c', 'src/models.c',
              'src/settings.c', 'src/dialog.c', 'src/dialog-button.c', 'src/dialog-layout.c',
              link_with: core, dependencies: [gtk, panel, exo, garcon, xfconf, gio, util, layer],
              gnu_symbol_visibility: 'hidden',
              # A module may link with undefined symbols and fail only when the
              # panel loads it. Resolve them now.
              link_args: cc.get_supported_link_arguments('-Wl,-z,defs'),
              install: true, install_dir: get_option('libdir') / 'xfce4/panel/plugins')
install_data('data/albamenu.desktop',
             install_dir: get_option('datadir') / 'xfce4/panel/plugins')
subdir('po')
test_core = executable('test-alba', 'tests/test-alba.c', link_with: core,
                       include_directories: inc, dependencies: [gio, garcon])
test('core', test_core)
test_models = executable('test-models', 'tests/test-models.c', 'src/models.c',
                         link_with: core, include_directories: inc,
                         dependencies: [gtk, panel, garcon, xfconf, gio])
test('models', test_models)
test_icons = executable('test-icons', 'tests/test-icons.c', 'src/icons.c', 'src/models.c',
                        link_with: core, include_directories: inc,
                        dependencies: [gtk, panel, garcon, xfconf, gio])
test('icons', test_icons, env: ['GTK_THEME=Adwaita'])
