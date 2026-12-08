#include <sqlite3.h>
#include <sqlite_cxx/detail/handle.hxx>
#include <stdio.h>

struct connection_handle_traits : sqlite::detail::handle_traits<sqlite3*>
{
  // close_v2 cannot fail: with unfinalized statements the connection becomes a
  // zombie and is closed once the last statement is finalized.
  static void close(type value) noexcept { sqlite3_close_v2(value); }
};

using connection_handle = sqlite::detail::handle<connection_handle_traits>;

int main()
{
  sqlite3* raw = nullptr;
  int result = sqlite3_open_v2(":memory:", &raw, SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE, nullptr);

  // sqlite3_open_v2 returns a handle even on failure (except out of memory);
  // take ownership before checking the result so it is always closed.
  connection_handle connection(raw);

  if (SQLITE_OK != result)
  {
    printf("%s\n", connection ? sqlite3_errmsg(connection.get()) : sqlite3_errstr(result));
    return result;
  }
}
