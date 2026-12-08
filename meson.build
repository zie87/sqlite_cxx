project('sqlite_cxx', 'cpp',
  version : '0.0.1',
  meson_version : '>=1.1',
  default_options : ['cpp_std=c++17', 'warning_level=3', 'force_fallback_for=catch2',
                     'catch2:tests=false', 'catch2:install=false'])

sqlite_dep = dependency('sqlite3')

sqlite_cxx_inc = include_directories('inc')

# Header-only for now; becomes a library() once src/sqlite_cxx has sources.
sqlite_cxx_dep = declare_dependency(
  include_directories : sqlite_cxx_inc,
  dependencies : sqlite_dep)

subdir('examples')
subdir('test')
