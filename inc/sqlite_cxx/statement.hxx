// Copyright (c) 2026 Tobias Zindl
//
// Distributed under the Boost Software License, Version 1.0.
// (See accompanying file LICENSE.txt or copy at https://www.boost.org/LICENSE_1_0.txt)
//
// SPDX-License-Identifier: BSL-1.0

/// @file
/// @brief Prepared statements (sqlite::statement) and iteration over their result rows.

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
  /// @brief Non-owning view of binary data, for binding and reading BLOBs.
  struct blob_view
  {
    const void* data = nullptr; ///< The first byte; may be `nullptr` if #size is 0.
    std::size_t size = 0;       ///< The number of bytes.
  };

  /// @brief The fundamental datatypes of a value, as reported by `sqlite3_column_type`.
  enum class datatype
  {
    integer = SQLITE_INTEGER, ///< 64-bit signed integer.
    real = SQLITE_FLOAT,      ///< 64-bit IEEE floating point number.
    text = SQLITE_TEXT,       ///< Text string.
    blob = SQLITE_BLOB,       ///< Binary data, stored as given.
    null = SQLITE_NULL,       ///< NULL.
  };

  namespace detail
  {
    /// @brief Traits for a handle owning a `sqlite3_stmt*` prepared statement.
    struct statement_traits : handle_traits<sqlite3_stmt*>
    {
      /// @brief Finalizes with `sqlite3_finalize`.
      ///
      /// It always frees the statement; its result only repeats the error of
      /// the most recent step, so it is ignored.
      /// @param value The statement to finalize.
      static void close(type value) noexcept { sqlite3_finalize(value); }
    };

    /// @brief Whether @p T is a `std::optional`; false here.
    /// @tparam T The type to test.
    template <typename T>
    struct is_optional : std::false_type
    {
    };

    /// @brief Whether @p T is a `std::optional`; true here.
    /// @tparam T The type to test.
    template <typename T>
    struct is_optional<std::optional<T>> : std::true_type
    {
    };

    /// @brief Always false, but dependent on a template parameter, for `static_assert` in a discarded `if constexpr` branch.
    template <typename>
    inline constexpr bool dependent_false = false;

    /// @brief Whether every value of the integral type @p T fits SQLite's signed 64-bit integers.
    ///
    /// False only for unsigned types of 64 bits or more.
    /// @tparam T An integral type.
    template <typename T>
    inline constexpr bool fits_int64 = std::is_signed_v<T> || sizeof(T) < sizeof(sqlite3_int64);
  } // namespace detail

  class row_iterator;

  /// @brief A prepared statement, owning a `sqlite3_stmt*`.
  ///
  /// In the style of sqlite::connection: operations that can fail have a
  /// throwing and a `std::error_code` overload. Errors carry the connection's
  /// `sqlite3_errmsg` in sqlite::error::what() or connection::error_message().
  /// Statements are movable, not copyable.
  ///
  /// The statement does not keep its connection alive, but destroying the
  /// connection first is safe: its destructor uses `sqlite3_close_v2`.
  ///
  /// @code
  /// sqlite::statement insert(db, "insert into users (name, age) values (:name, :age)");
  /// insert.bind(":name", "ada");
  /// insert.bind(":age", 36);
  /// insert.step();
  ///
  /// sqlite::statement query(db, "select name, age from users");
  /// for (const sqlite::row& row : query)
  ///   std::printf("%s %d\n", row.column<const char*>(0), row.column<int>(1));
  /// @endcode
  /// @see statement_example.cxx
  class statement
  {
  public:
    /// @brief The native SQLite type.
    using native_handle_type = sqlite3_stmt*;

    /// @brief Constructs an unprepared statement; call prepare() to prepare it.
    statement() noexcept = default;

    /// @brief Prepares a statement; see prepare().
    /// @param db The connection to prepare on.
    /// @param sql Exactly one SQL statement; need not be NUL-terminated.
    /// @throws sqlite::error if preparing fails.
    statement(connection& db, std::string_view sql);

    /// @brief Takes ownership of a prepared statement.
    /// @param native The statement to own, or `nullptr` for an unprepared statement.
    explicit statement(native_handle_type native) noexcept : m_handle(native) {}

    /// @brief Takes ownership from another statement, which becomes unprepared.
    statement(statement&&) noexcept = default;

    /// @brief Finalizes this statement and takes ownership from another one, which becomes unprepared.
    /// @return `*this`.
    statement& operator=(statement&&) noexcept = default;

    /// @brief Finalizes the statement.
    ~statement() = default;

    /// @brief Prepares exactly one SQL statement, finalizing the current one first.
    ///
    /// On failure the statement is left unprepared.
    /// @param db The connection to prepare on.
    /// @param sql Exactly one SQL statement; need not be NUL-terminated.
    ///   Use connection::execute for scripts.
    /// @throws sqlite::error with errc::misuse if @p db is closed or @p sql
    ///   contains no statement or more than one, or with SQLite's result code
    ///   and message if the SQL does not compile.
    void prepare(connection& db, std::string_view sql);

    /// @brief Prepares exactly one SQL statement, reporting errors through @p ec.
    /// @param db The connection to prepare on.
    /// @param sql Exactly one SQL statement; need not be NUL-terminated.
    /// @param[out] ec Cleared on success; errc::misuse if @p db is closed or
    ///   @p sql contains no statement or more than one, otherwise SQLite's
    ///   result code. The message is in @p db.error_message().
    /// @see prepare(connection&, std::string_view)
    void prepare(connection& db, std::string_view sql, std::error_code& ec) noexcept;

    /// @brief Finalizes the statement, which becomes unprepared.
    void finalize() noexcept { m_handle.reset(); }

    /// @brief Evaluates the statement up to the next result row with `sqlite3_step`.
    /// @return `true` when a row is available, `false` when the statement
    ///   has run to completion.
    /// @throws sqlite::error with errc::misuse if the statement is not
    ///   prepared, or with SQLite's result code and message if evaluation fails.
    bool step();

    /// @brief Evaluates the statement up to the next result row, reporting errors through @p ec.
    /// @param[out] ec Cleared unless an error occurs; errc::misuse if the
    ///   statement is not prepared, otherwise SQLite's result code.
    /// @return `true` when a row is available, `false` when the statement
    ///   has run to completion or on error.
    /// @see step()
    bool step(std::error_code& ec) noexcept;

    /// @name Range-for over the result rows
    /// @code
    /// for (const sqlite::row& row : stmt) use(row.column<int>(0));
    /// @endcode
    /// begin() resets the statement (bindings are kept) and steps to the
    /// first row, so every loop runs the query from the start; `++` steps to
    /// the next. After the last row the statement is reset, so new values can
    /// be bound right away; after leaving the loop early (`break`), call
    /// reset() before binding. Stepping the statement during the loop
    /// invalidates the iterators. Use step(std::error_code&) in a loop to
    /// avoid exceptions.
    /// @{

    /// @brief Resets the statement and steps to the first row.
    /// @return An iterator on the first row, or end() if there is none.
    /// @throws sqlite::error if the statement is not prepared or stepping fails.
    row_iterator begin();

    /// @brief The end iterator.
    row_iterator end() noexcept;

    /// @}

    /// @brief Rewinds the statement with `sqlite3_reset`, so it can run again; bindings are kept.
    ///
    /// Does nothing for an unprepared statement. `sqlite3_reset` only repeats
    /// the error of the last step, which was already reported, so the reset
    /// itself cannot fail.
    void reset() noexcept;

    /// @brief Sets all parameters to NULL.
    void clear_bindings() noexcept;

    /// @brief Binds a value to the parameter at @p index.
    ///
    /// Text and blobs are copied, so @p value need not outlive the call.
    /// @tparam T One of the supported types:
    ///   - integral types and `bool` (unsigned 64-bit types are rejected at
    ///     compile time, as they may not fit SQLite's signed integers),
    ///   - floating point types,
    ///   - `std::string_view` and everything that converts to it, such as
    ///     `std::string`,
    ///   - `const char*` (`nullptr` binds NULL),
    ///   - blob_view,
    ///   - `std::nullptr_t` (binds NULL),
    ///   - `std::optional` of these (empty binds NULL).
    /// @param index The 1-based parameter index.
    /// @param value The value to bind.
    /// @throws sqlite::error with errc::range for an invalid index, or with
    ///   errc::misuse if the statement is not prepared or is running (stepped
    ///   but not reset).
    template <typename T>
    void bind(int index, const T& value)
    {
      check(bind_native(index, value));
    }

    /// @brief Binds a value to the parameter at @p index, reporting errors through @p ec.
    /// @tparam T One of the types supported by bind(int, const T&).
    /// @param index The 1-based parameter index.
    /// @param value The value to bind.
    /// @param[out] ec Cleared on success; errc::range for an invalid index,
    ///   errc::misuse if the statement is not prepared or is running.
    /// @see bind(int, const T&)
    template <typename T>
    void bind(int index, const T& value, std::error_code& ec) noexcept
    {
      check(bind_native(index, value), ec);
    }

    /// @brief Binds a value to a named parameter.
    ///
    /// A name used several times in the SQL is one parameter.
    /// @tparam T One of the types supported by bind(int, const T&).
    /// @param name The parameter name with its prefix as written in the SQL
    ///   (`":name"`, `"@name"` or `"$name"`).
    /// @param value The value to bind.
    /// @throws sqlite::error with errc::range if there is no such parameter,
    ///   otherwise like bind(int, const T&).
    template <typename T>
    void bind(const char* name, const T& value)
    {
      check(bind_native(named_index(name), value));
    }

    /// @brief Binds a value to a named parameter, reporting errors through @p ec.
    /// @tparam T One of the types supported by bind(int, const T&).
    /// @param name The parameter name with its prefix, e.g. `":name"`.
    /// @param value The value to bind.
    /// @param[out] ec Cleared on success; errc::range if there is no such
    ///   parameter, otherwise like bind(int, const T&, std::error_code&).
    /// @see bind(const char*, const T&)
    template <typename T>
    void bind(const char* name, const T& value, std::error_code& ec) noexcept
    {
      int index = parameter_index(name);
      if (0 == index && is_open())
        ec = make_error_code(SQLITE_RANGE);
      else
        check(bind_native(index, value), ec);
    }

    /// @brief The number of parameters, i.e. the largest parameter index.
    /// @return The count, or 0 for an unprepared statement.
    int parameter_count() const noexcept;

    /// @brief The index of a named parameter.
    /// @param name The parameter name with its prefix, e.g. `":name"`.
    /// @return The 1-based index, or 0 if there is no such parameter, @p name
    ///   is `nullptr` or the statement is not prepared.
    int parameter_index(const char* name) const noexcept;

    /// @brief Reads a column of the current row.
    ///
    /// Without `std::optional`, NULL reads as 0, `""` or an empty blob.
    /// Views and pointers are valid until the next step, reset or finalize,
    /// or until the same column is read as another type.
    /// @tparam T One of the supported types:
    ///   - integral types and `bool` (unsigned 64-bit types are rejected at
    ///     compile time),
    ///   - floating point types,
    ///   - `std::string` (a copy), `std::string_view`, `const char*`,
    ///   - blob_view,
    ///   - `std::optional` of these (empty for NULL).
    /// @param index The 0-based column index.
    /// @return The value, converted by SQLite if the column has another datatype.
    /// @pre The last step returned `true` and `0 <= index < column_count()`.
    template <typename T>
    T column(int index) const noexcept;

    /// @brief The number of columns in the result rows.
    /// @return The count; 0 for statements without results (e.g. `UPDATE`) or an unprepared statement.
    int column_count() const noexcept;

    /// @brief The name of a result column, as given by its `AS` clause or chosen by SQLite.
    /// @param index The 0-based column index.
    /// @return The UTF-8 name, or `nullptr` for an invalid index. Valid until
    ///   the statement is finalized or prepared again.
    const char* column_name(int index) const noexcept;

    /// @brief The datatype of a column of the current row.
    /// @param index The 0-based column index.
    /// @return The datatype of the value before any conversion by column().
    /// @pre The last step returned `true` and `0 <= index < column_count()`.
    datatype column_type(int index) const noexcept;

    /// @brief Whether the statement is prepared.
    bool is_open() const noexcept { return static_cast<bool>(m_handle); }

    /// @brief The native statement, or `nullptr` if unprepared; ownership is kept.
    native_handle_type native_handle() const noexcept { return m_handle.get(); }

    /// @brief Gives up ownership; the statement becomes unprepared.
    /// @return The native statement, which the caller must finalize.
    native_handle_type release() noexcept { return m_handle.release(); }

  private:
    /// Binds with the `sqlite3_bind_*` function matching @p T.
    /// Returns the result code; `SQLITE_MISUSE` if the statement is not prepared.
    template <typename T>
    int bind_native(int index, const T& value) noexcept;

    /// Binds text as a copy; an empty view binds `''`, not NULL.
    int bind_text(int index, std::string_view value) noexcept;

    /// Binds a blob as a copy; an empty view binds an empty blob, not NULL.
    int bind_blob(int index, blob_view value) noexcept;

    /// parameter_index(), but throws errc::range for an unknown name. Returns
    /// 0 for an unprepared statement, which bind_native() reports as misuse.
    int named_index(const char* name) const;

    /// Throws sqlite::error with the connection's message unless @p result is `SQLITE_OK`.
    void check(int result) const;

    /// Sets @p ec from @p result; clears it for `SQLITE_OK`.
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

  /// @brief The current row of a statement, as seen through a row_iterator.
  ///
  /// A view: valid while the statement is on this row. Offers the reading
  /// part of statement.
  class row
  {
  public:
    /// @brief Reads a column of the row; see statement::column.
    /// @tparam T One of the types supported by statement::column.
    /// @param index The 0-based column index.
    /// @return The value.
    /// @pre `0 <= index < column_count()`.
    template <typename T>
    T column(int index) const noexcept
    {
      return m_statement->column<T>(index);
    }

    /// @brief The number of columns; see statement::column_count.
    int column_count() const noexcept { return m_statement->column_count(); }

    /// @brief The name of a column; see statement::column_name.
    /// @param index The 0-based column index.
    /// @return The UTF-8 name, or `nullptr` for an invalid index.
    const char* column_name(int index) const noexcept { return m_statement->column_name(index); }

    /// @brief The datatype of a column; see statement::column_type.
    /// @param index The 0-based column index.
    /// @return The datatype of the value.
    /// @pre `0 <= index < column_count()`.
    datatype column_type(int index) const noexcept { return m_statement->column_type(index); }

  private:
    friend class row_iterator;
    explicit row(const statement* stmt) noexcept : m_statement(stmt) {}

    const statement* m_statement;
  };

  /// @brief Input iterator over the result rows of a statement; see statement::begin.
  ///
  /// All iterators of a statement share its position: incrementing one
  /// advances all copies. Postfix `++` returns `void`, as allowed for C++20
  /// input iterators.
  class row_iterator
  {
  public:
    using iterator_category = std::input_iterator_tag; ///< A single-pass input iterator.
    using value_type = row;                            ///< The current row.
    using difference_type = std::ptrdiff_t;            ///< Required by `std::iterator_traits`.
    using pointer = const row*;                        ///< Pointer to the current row.
    using reference = const row&;                      ///< Reference to the current row.

    /// @brief Constructs the end iterator.
    row_iterator() noexcept = default;

    /// @brief The current row.
    /// @pre The iterator is not the end iterator.
    reference operator*() const noexcept { return m_row; }

    /// @brief The current row, for `it->column<T>(index)`.
    /// @pre The iterator is not the end iterator.
    pointer operator->() const noexcept { return &m_row; }

    /// @brief Steps the statement to the next row.
    ///
    /// Becomes the end iterator, and resets the statement, when it has run
    /// to completion.
    /// @return `*this`.
    /// @throws sqlite::error if stepping fails.
    /// @pre The iterator is not the end iterator.
    row_iterator& operator++()
    {
      if (!m_statement->step()) *this = finished(*m_statement);
      return *this;
    }

    /// @brief Steps the statement to the next row; see operator++().
    void operator++(int) { ++*this; }

    /// @brief Whether both iterators are the end iterator or both iterate the same statement.
    /// @param left,right The iterators to compare.
    friend bool operator==(const row_iterator& left, const row_iterator& right) noexcept { return left.m_statement == right.m_statement; }

    /// @brief Negation of operator==.
    /// @param left,right The iterators to compare.
    friend bool operator!=(const row_iterator& left, const row_iterator& right) noexcept { return !(left == right); }

  private:
    friend class statement;
    explicit row_iterator(statement* stmt) noexcept : m_statement(stmt), m_row(stmt) {}

    /// The end iterator, after resetting a statement that ran to completion,
    /// so that it accepts new bindings right away.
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
