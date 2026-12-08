# Catch2 v3 from the WrapDB subproject (subprojects/catch2.wrap).
catch_dep = dependency('catch2')

# Add test sources (TEST_CASEs) to this list.
test_sources = files(
  'catch_main.cxx',
)

sqlite_cxx_test = executable('sqlite_cxx_test', test_sources,
  dependencies : [sqlite_cxx_dep, catch_dep])

# Catch2 v3 exits 2 when no tests ran; drop --allow-running-no-tests once the first TEST_CASE exists.
test('sqlite_cxx_test', sqlite_cxx_test, args : ['--allow-running-no-tests'], protocol : 'exitcode')
