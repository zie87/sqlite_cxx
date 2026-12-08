// Copyright (c) 2026 Tobias Zindl
//
// Distributed under the Boost Software License, Version 1.0.
// (See accompanying file LICENSE.txt or copy at https://www.boost.org/LICENSE_1_0.txt)
//
// SPDX-License-Identifier: BSL-1.0

#ifndef SQLITE_CXX_STATEMENT_HXX
#define SQLITE_CXX_STATEMENT_HXX

#include <sqlite_cxx/connection.hxx>
#include <sqlite_cxx/detail/handle.hxx>
#include <sqlite_cxx/error.hxx>

#include <sqlite3.h>

#include <cassert>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <type_traits>

namespace sqlite
{
  // Non-owning view of binary data, for binding and reading BLOBs.
  struct blob_view
  {
    const void* data = nullptr;
    std::size_t size = 0;
  };

  // The fundamental datatypes of a value (sqlite3_column_type).
  enum class datatype
  {
    integer = SQLITE_INTEGER,
    real = SQLITE_FLOAT,
    text = SQLITE_TEXT,
    blob = SQLITE_BLOB,
    null = SQLITE_NULL,
  };

  namespace detail
  {
    struct statement_traits : handle_traits<sqlite3_stmt*>
    {
      // sqlite3_finalize always frees the statement; its result only repeats
      // the error of the most recent step.
      static void close(type value) noexcept { sqlite3_finalize(value); }
    };

    template <typename T>
    struct is_optional : std::false_type
    {
    };

    template <typename T>
    struct is_optional<std::optional<T>> : std::true_type
    {
    };

    template <typename>
    inline constexpr bool dependent_false = false;

    // 64-bit unsigned values may not fit SQLite's signed 64-bit integers.
    template <typename T>
    inline constexpr bool fits_int64 = std::is_signed_v<T> || sizeof(T) < sizeof(sqlite3_int64);
  } // namespace detail

  class row_iterator;

  // A prepared statement, in the style of sqlite::connection: operations that
  // can fail have a throwing and an std::error_code overload. Errors carry the
  // connection's sqlite3_errmsg in sqlite::error::what() or
  // connection::error_message().
  //
  // The statement does not keep its connection alive, but destroying the
  // connection first is safe: its destructor uses sqlite3_close_v2.
  class statement
  {
  public:
    using native_handle_type = sqlite3_stmt*;

    statement() noexcept = default;

    // Prepares sql on db; throws sqlite::error on failure.
    statement(connection& db, std::string_view sql);

    // Takes ownership of a prepared statement.
    explicit statement(native_handle_type native) noexcept : m_handle(native) {}

    statement(statement&&) noexcept = default;
    statement& operator=(statement&&) noexcept = default;

    // Finalizes the statement.
    ~statement() = default;

    // Prepares exactly one SQL statement, finalizing the current one first.
    // Fails with errc::misuse if db is closed or sql contains no statement or
    // more than one (use connection::execute for scripts). On failure the
    // statement is left unprepared.
    void prepare(connection& db, std::string_view sql);
    void prepare(connection& db, std::string_view sql, std::error_code& ec) noexcept;

    void finalize() noexcept { m_handle.reset(); }

    // Returns true when a row is available and false when the statement has
    // run to completion. The error_code overload also returns false on error.
    bool step();
    bool step(std::error_code& ec) noexcept;

    // Range-for over the result rows:
    //
    //   for (const sqlite::row& row : stmt) use(row.column<int>(0));
    //
    // begin() resets the statement (bindings are kept) and steps to the first
    // row, so every loop runs the query from the start; ++ steps to the next.
    // After the last row the statement is reset, so new values can be bound
    // right away; after leaving the loop early (break), call reset() before
    // binding. Both throw sqlite::error; use step(ec) in a loop to avoid
    // exceptions. Stepping the statement during the loop invalidates the
    // iterators.
    row_iterator begin();
    row_iterator end() noexcept;

    // Rewinds the statement so it can run again; bindings are kept.
    void reset() noexcept;

    // Sets all parameters to NULL.
    void clear_bindings() noexcept;

    // Binds value to the parameter at index (1-based). Supported: integral
    // types and bool, floating point, std::string_view and everything that
    // converts to it, const char* (nullptr binds NULL), blob_view, nullptr,
    // std::optional of these (empty binds NULL). Text and blobs are copied.
    // Fails with errc::range for an invalid index and errc::misuse if the
    // statement is not prepared or is running (step before reset).
    template <typename T>
    void bind(int index, const T& value)
    {
      check(bind_native(index, value));
    }

    template <typename T>
    void bind(int index, const T& value, std::error_code& ec) noexcept
    {
      check(bind_native(index, value), ec);
    }

    // Binds value to the named parameter, given with its prefix as written
    // in the SQL (":name", "@name" or "$name"); a name used several times in
    // the SQL is one parameter. Fails with errc::range if there is no such
    // parameter, otherwise like bind by index.
    template <typename T>
    void bind(const char* name, const T& value)
    {
      check(bind_native(named_index(name), value));
    }

    template <typename T>
    void bind(const char* name, const T& value, std::error_code& ec) noexcept
    {
      int index = parameter_index(name);
      if (0 == index && is_open())
        ec = make_error_code(SQLITE_RANGE);
      else
        check(bind_native(index, value), ec);
    }

    int parameter_count() const noexcept;

    // Index of a named parameter such as ":name", or 0 if there is none.
    int parameter_index(const char* name) const noexcept;

    // Reads a column of the current row (0-based). Precondition: the last
    // step returned true and index < column_count().
    //
    // Supported: integral types and bool, floating point, std::string,
    // std::string_view, const char*, blob_view, std::optional of these
    // (empty for NULL). Without optional, NULL reads as 0, "" or an empty
    // blob. Views and pointers are valid until the next step, reset or
    // finalize, or until the same column is read as another type.
    template <typename T>
    T column(int index) const noexcept;

    int column_count() const noexcept;
    const char* column_name(int index) const noexcept;
    datatype column_type(int index) const noexcept;

    bool is_open() const noexcept { return static_cast<bool>(m_handle); }
    native_handle_type native_handle() const noexcept { return m_handle.get(); }

    // Gives up ownership; the caller must finalize the returned handle.
    native_handle_type release() noexcept { return m_handle.release(); }

  private:
    template <typename T>
    int bind_native(int index, const T& value) noexcept;

    int bind_text(int index, std::string_view value) noexcept;
    int bind_blob(int index, blob_view value) noexcept;

    // parameter_index, but throws errc::range for an unknown name. Returns 0
    // for an unprepared statement, which bind_native reports as misuse.
    int named_index(const char* name) const;

    void check(int result) const;
    void check(int result, std::error_code& ec) const noexcept;

    detail::handle<detail::statement_traits> m_handle;
  };

  template <typename T>
  int statement::bind_native(int index, const T& value) noexcept
  {
    sqlite3_stmt* native = m_handle.get();
    if (!native) return SQLITE_MISUSE;

    if constexpr (std::is_same_v<T, std::nullptr_t>)
    {
      return sqlite3_bind_null(native, index);
    }
    else if constexpr (detail::is_optional<T>::value)
    {
      return value ? bind_native(index, *value) : sqlite3_bind_null(native, index);
    }
    else if constexpr (std::is_integral_v<T>)
    {
      static_assert(detail::fits_int64<T>, "unsigned 64-bit values may not fit SQLite's signed integers");
      return sqlite3_bind_int64(native, index, static_cast<sqlite3_int64>(value));
    }
    else if constexpr (std::is_floating_point_v<T>)
    {
      return sqlite3_bind_double(native, index, static_cast<double>(value));
    }
    else if constexpr (std::is_same_v<T, blob_view>)
    {
      return bind_blob(index, value);
    }
    else if constexpr (std::is_convertible_v<const T&, const char*>)
    {
      const char* text = value;
      return text ? bind_text(index, text) : sqlite3_bind_null(native, index);
    }
    else if constexpr (std::is_convertible_v<const T&, std::string_view>)
    {
      return bind_text(index, value);
    }
    else
    {
      static_assert(detail::dependent_false<T>, "unsupported parameter type");
    }
  }

  template <typename T>
  T statement::column(int index) const noexcept
  {
    sqlite3_stmt* native = m_handle.get();
    assert(native && index >= 0 && index < column_count());

    if constexpr (detail::is_optional<T>::value)
    {
      if (SQLITE_NULL == sqlite3_column_type(native, index)) return std::nullopt;
      return column<typename T::value_type>(index);
    }
    else if constexpr (std::is_same_v<T, bool>)
    {
      return 0 != sqlite3_column_int64(native, index);
    }
    else if constexpr (std::is_integral_v<T>)
    {
      static_assert(detail::fits_int64<T>, "unsigned 64-bit values may not fit SQLite's signed integers");
      return static_cast<T>(sqlite3_column_int64(native, index));
    }
    else if constexpr (std::is_floating_point_v<T>)
    {
      return static_cast<T>(sqlite3_column_double(native, index));
    }
    else if constexpr (std::is_same_v<T, const char*>)
    {
      return reinterpret_cast<const char*>(sqlite3_column_text(native, index));
    }
    else if constexpr (std::is_same_v<T, std::string_view> || std::is_same_v<T, std::string>)
    {
      // Text before bytes: sqlite3_column_bytes then measures the UTF-8 form.
      const char* text = reinterpret_cast<const char*>(sqlite3_column_text(native, index));
      std::size_t size = static_cast<std::size_t>(sqlite3_column_bytes(native, index));
      return text ? T(text, size) : T();
    }
    else if constexpr (std::is_same_v<T, blob_view>)
    {
      const void* data = sqlite3_column_blob(native, index);
      return {data, static_cast<std::size_t>(sqlite3_column_bytes(native, index))};
    }
    else
    {
      static_assert(detail::dependent_false<T>, "unsupported column type");
    }
  }

  // The current row of a statement, as seen through a row_iterator. A view:
  // valid while the statement is on this row. Offers the reading part of
  // statement; see statement::column for the supported types.
  class row
  {
  public:
    template <typename T>
    T column(int index) const noexcept
    {
      return m_statement->column<T>(index);
    }

    int column_count() const noexcept { return m_statement->column_count(); }
    const char* column_name(int index) const noexcept { return m_statement->column_name(index); }
    datatype column_type(int index) const noexcept { return m_statement->column_type(index); }

  private:
    friend class row_iterator;
    explicit row(const statement* stmt) noexcept : m_statement(stmt) {}

    const statement* m_statement;
  };

  // Input iterator over the rows of a statement; see statement::begin. All
  // iterators of a statement share its position: incrementing one advances
  // all copies. Postfix ++ returns void, as allowed for C++20 input iterators.
  class row_iterator
  {
  public:
    using iterator_category = std::input_iterator_tag;
    using value_type = row;
    using difference_type = std::ptrdiff_t;
    using pointer = const row*;
    using reference = const row&;

    // The end iterator.
    row_iterator() noexcept = default;

    reference operator*() const noexcept { return m_row; }
    pointer operator->() const noexcept { return &m_row; }

    // Steps the statement; throws sqlite::error. Becomes the end iterator
    // when the statement is done.
    row_iterator& operator++()
    {
      if (!m_statement->step()) *this = finished(*m_statement);
      return *this;
    }

    void operator++(int) { ++*this; }

    friend bool operator==(const row_iterator& left, const row_iterator& right) noexcept { return left.m_statement == right.m_statement; }

    friend bool operator!=(const row_iterator& left, const row_iterator& right) noexcept { return !(left == right); }

  private:
    friend class statement;
    explicit row_iterator(statement* stmt) noexcept : m_statement(stmt), m_row(stmt) {}

    // The end iterator, after resetting a statement that ran to completion,
    // so that it accepts new bindings right away.
    static row_iterator finished(statement& stmt) noexcept
    {
      stmt.reset();
      return row_iterator();
    }

    statement* m_statement = nullptr;
    row m_row{nullptr};
  };

  inline row_iterator statement::begin()
  {
    if (is_open()) reset();
    return step() ? row_iterator(this) : row_iterator::finished(*this);
  }

  inline row_iterator statement::end() noexcept
  {
    return row_iterator();
  }
} // namespace sqlite

#endif /*SQLITE_CXX_STATEMENT_HXX*/
