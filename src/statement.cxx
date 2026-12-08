// Copyright (c) 2026 Tobias Zindl
//
// Distributed under the Boost Software License, Version 1.0.
// (See accompanying file LICENSE.txt or copy at https://www.boost.org/LICENSE_1_0.txt)
//
// SPDX-License-Identifier: BSL-1.0

#include <sqlite_cxx/statement.hxx>

#include <climits>
#include <string>
#include <utility>

namespace sqlite
{
  namespace
  {
    using statement_handle = detail::handle<detail::statement_traits>;

    // Result of prepare_native: a result code plus, for errors detected here
    // rather than by SQLite, a message (sqlite3_errmsg does not describe them).
    struct prepare_result
    {
      int code = SQLITE_OK;
      const char* message = nullptr;
    };

    prepare_result prepare_native(connection& db, std::string_view sql, statement_handle& out) noexcept
    {
      if (!db.is_open()) return {SQLITE_MISUSE, "connection is not open"};
      if (sql.size() > static_cast<std::size_t>(INT_MAX)) return {SQLITE_TOOBIG, "sql is too long"};

      const char* tail = nullptr;
      sqlite3_stmt* raw = nullptr;
      int result = sqlite3_prepare_v2(db.native_handle(), sql.data(), static_cast<int>(sql.size()), &raw, &tail);
      statement_handle prepared(raw);
      if (SQLITE_OK != result) return {result, nullptr};
      if (!prepared) return {SQLITE_MISUSE, "sql contains no statement"};

      // Whitespace and comments after the statement prepare to nothing;
      // anything else is a second statement, which would be silently ignored.
      std::string_view rest(tail, sql.size() - static_cast<std::size_t>(tail - sql.data()));
      if (!rest.empty())
      {
        sqlite3_stmt* next_raw = nullptr;
        result = sqlite3_prepare_v2(db.native_handle(), rest.data(), static_cast<int>(rest.size()), &next_raw, nullptr);
        statement_handle next(next_raw);
        if (SQLITE_OK != result || next) return {SQLITE_MISUSE, "sql contains more than one statement"};
      }

      out = std::move(prepared);
      return {};
    }
  } // namespace

  statement::statement(connection& db, std::string_view sql)
  {
    prepare(db, sql);
  }

  void statement::prepare(connection& db, std::string_view sql)
  {
    finalize();
    prepare_result result = prepare_native(db, sql, m_handle);
    if (SQLITE_OK != result.code) throw error(result.code, result.message ? result.message : db.error_message());
  }

  void statement::prepare(connection& db, std::string_view sql, std::error_code& ec) noexcept
  {
    finalize();
    prepare_result result = prepare_native(db, sql, m_handle);
    if (SQLITE_OK != result.code)
      ec = make_error_code(result.code);
    else
      ec.clear();
  }

  bool statement::step()
  {
    if (!is_open()) throw error(SQLITE_MISUSE, "statement is not prepared");
    int result = sqlite3_step(m_handle.get());
    if (SQLITE_ROW == result) return true;
    if (SQLITE_DONE == result) return false;
    check(result);
    return false;
  }

  bool statement::step(std::error_code& ec) noexcept
  {
    ec.clear();
    if (!is_open())
    {
      ec = make_error_code(SQLITE_MISUSE);
      return false;
    }
    int result = sqlite3_step(m_handle.get());
    if (SQLITE_ROW == result) return true;
    if (SQLITE_DONE != result) ec = make_error_code(result);
    return false;
  }

  // sqlite3_reset only repeats the error of the last step, which was already
  // reported; the reset itself always succeeds.
  void statement::reset() noexcept
  {
    sqlite3_reset(m_handle.get());
  }

  void statement::clear_bindings() noexcept
  {
    if (is_open()) sqlite3_clear_bindings(m_handle.get());
  }

  int statement::parameter_count() const noexcept
  {
    return sqlite3_bind_parameter_count(m_handle.get());
  }

  int statement::parameter_index(const char* name) const noexcept
  {
    return is_open() && name ? sqlite3_bind_parameter_index(m_handle.get(), name) : 0;
  }

  int statement::named_index(const char* name) const
  {
    int index = parameter_index(name);
    if (0 == index && is_open()) throw error(SQLITE_RANGE, ("no parameter named " + std::string(name ? name : "(null)")).c_str());
    return index;
  }

  int statement::column_count() const noexcept
  {
    return sqlite3_column_count(m_handle.get());
  }

  const char* statement::column_name(int index) const noexcept
  {
    return sqlite3_column_name(m_handle.get(), index);
  }

  datatype statement::column_type(int index) const noexcept
  {
    return static_cast<datatype>(sqlite3_column_type(m_handle.get(), index));
  }

  int statement::bind_text(int index, std::string_view value) noexcept
  {
    // A null pointer would bind NULL; an empty view must still bind ''.
    const char* data = value.data() ? value.data() : "";
    return sqlite3_bind_text64(m_handle.get(), index, data, value.size(), SQLITE_TRANSIENT, SQLITE_UTF8);
  }

  int statement::bind_blob(int index, blob_view value) noexcept
  {
    // A null pointer would bind NULL; an empty blob must stay a blob.
    if (!value.data) return sqlite3_bind_zeroblob64(m_handle.get(), index, 0);
    return sqlite3_bind_blob64(m_handle.get(), index, value.data, value.size, SQLITE_TRANSIENT);
  }

  void statement::check(int result) const
  {
    if (SQLITE_OK == result) return;
    if (!is_open()) throw error(result, "statement is not prepared");
    throw error(result, sqlite3_errmsg(sqlite3_db_handle(m_handle.get())));
  }

  void statement::check(int result, std::error_code& ec) const noexcept
  {
    if (SQLITE_OK == result)
      ec.clear();
    else
      ec = make_error_code(result);
  }
} // namespace sqlite
