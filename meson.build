project('sqlite_cxx', 'cpp',
  version : '0.0.1',
  license : 'BSL-1.0',
  license_files : 'LICENSE.txt',
  meson_version : '>=1.1',
  default_options : ['cpp_std=c++17', 'warning_level=3', 'force_fallback_for=catch2',
                     'catch2:tests=false', 'catch2:install=false'])

sqlite_dep = dependency('sqlite3')

sqlite_cxx_inc = include_directories('inc')

sqlite_cxx_lib = library('sqlite_cxx',
  'src/connection.cxx',
  'src/error.cxx',
  'src/statement.cxx',
  'src/transaction.cxx',
  include_directories : sqlite_cxx_inc,
  dependencies : sqlite_dep)

sqlite_cxx_dep = declare_dependency(
  include_directories : sqlite_cxx_inc,
  link_with : sqlite_cxx_lib,
  dependencies : sqlite_dep)

subdir('examples')
subdir('test')
