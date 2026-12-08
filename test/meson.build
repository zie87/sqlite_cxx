# Catch2 v3 from the WrapDB subproject (subprojects/catch2.wrap).
catch_dep = dependency('catch2')

# Add test sources (TEST_CASEs) to this list.
test_sources = files(
  'catch_main.cxx',
  'connection_test.cxx',
  'error_test.cxx',
  'statement_range_test.cxx',
  'statement_test.cxx',
  'transaction_test.cxx',
  'detail/handle_test.cxx',
)

sqlite_cxx_test = executable('sqlite_cxx_test', test_sources,
  dependencies : [sqlite_cxx_dep, catch_dep])

test('sqlite_cxx_test', sqlite_cxx_test, protocol : 'exitcode')
