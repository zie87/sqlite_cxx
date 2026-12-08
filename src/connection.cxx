#include <sqlite_cxx/connection.hxx>

#include <utility>

namespace sqlite
{
  namespace
  {
    using connection_handle = detail::handle<detail::connection_traits>;

    // Opens into out, which also owns the connection when opening fails:
    // sqlite3_open_v2 returns one (except when out of memory) so that the
    // caller can read its error message before closing it.
    int open_native(const char* path, open_flags flags, connection_handle& out) noexcept
    {
      sqlite3* raw = nullptr;
      int result = sqlite3_open_v2(path, &raw, static_cast<int>(flags), nullptr);
      out.reset(raw);
      if (out)
      {
        sqlite3_extended_result_codes(raw, 1);
        if (SQLITE_OK != result) result = sqlite3_extended_errcode(raw);
      }
      return result;
    }
  } // namespace

  connection::connection(const char* path, open_flags flags)
  {
    open(path, flags);
  }

  void connection::open(const char* path, open_flags flags)
  {
    if (is_open()) throw error(SQLITE_MISUSE, "connection is already open");

    connection_handle opened;
    int result = open_native(path, flags, opened);
    if (SQLITE_OK != result) throw error(result, opened ? sqlite3_errmsg(opened.get()) : sqlite3_errstr(result));
    m_handle = std::move(opened);
  }

  void connection::open(const char* path, open_flags flags, std::error_code& ec) noexcept
  {
    if (is_open())
    {
      ec = make_error_code(SQLITE_MISUSE);
      return;
    }

    connection_handle opened;
    int result = open_native(path, flags, opened);
    if (SQLITE_OK != result)
    {
      ec = make_error_code(result);
      return;
    }
    m_handle = std::move(opened);
    ec.clear();
  }

  void connection::close()
  {
    std::error_code ec;
    close(ec);
    if (ec) throw error(ec.value(), sqlite3_errmsg(m_handle.get()));
  }

  void connection::close(std::error_code& ec) noexcept
  {
    ec.clear();
    if (!is_open()) return;

    int result = sqlite3_close(m_handle.get());
    if (SQLITE_OK != result)
    {
      ec = make_error_code(result);
      return;
    }
    m_handle.release();
  }

  const char* connection::error_message() const noexcept
  {
    return is_open() ? sqlite3_errmsg(m_handle.get()) : "";
  }
} // namespace sqlite
