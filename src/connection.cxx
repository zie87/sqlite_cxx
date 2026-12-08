// Copyright (c) 2026 Tobias Zindl
//
// Distributed under the Boost Software License, Version 1.0.
// (See accompanying file LICENSE.txt or copy at https://www.boost.org/LICENSE_1_0.txt)
//
// SPDX-License-Identifier: BSL-1.0

#include <sqlite_cxx/connection.hxx>

#include <climits>
#include <utility>

namespace sqlite
{
  namespace
  {
    using connection_handle = detail::handle<detail::connection_traits>;

    /// Opens into out, which also owns the connection when opening fails:
    /// sqlite3_open_v2 returns one (except when out of memory) so that the
    /// caller can read its error message before closing it.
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

    /// Like sqlite3_exec, but takes a length so sql need not be NUL-terminated.
    int execute_native(sqlite3* db, std::string_view sql) noexcept
    {
      if (!db) return SQLITE_MISUSE;
      if (sql.size() > static_cast<std::size_t>(INT_MAX)) return SQLITE_TOOBIG;

      const char* next = sql.data();
      const char* const end = sql.data() + sql.size();
      while (next != end)
      {
        sqlite3_stmt* raw = nullptr;
        int result = sqlite3_prepare_v2(db, next, static_cast<int>(end - next), &raw, &next);
        if (SQLITE_OK != result) return result;
        if (!raw) continue; // whitespace or comment

        while (SQLITE_ROW == (result = sqlite3_step(raw)))
        {
        }
        sqlite3_finalize(raw);
        if (SQLITE_DONE != result) return result;
      }
      return SQLITE_OK;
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

  void connection::execute(std::string_view sql)
  {
    int result = execute_native(m_handle.get(), sql);
    if (SQLITE_OK != result) throw error(result, is_open() ? sqlite3_errmsg(m_handle.get()) : "connection is not open");
  }

  void connection::execute(std::string_view sql, std::error_code& ec) noexcept
  {
    int result = execute_native(m_handle.get(), sql);
    if (SQLITE_OK != result)
      ec = make_error_code(result);
    else
      ec.clear();
  }

  const char* connection::error_message() const noexcept
  {
    return is_open() ? sqlite3_errmsg(m_handle.get()) : "";
  }
} // namespace sqlite
