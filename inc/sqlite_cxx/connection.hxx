// Copyright (c) 2026 Tobias Zindl
//
// Distributed under the Boost Software License, Version 1.0.
// (See accompanying file LICENSE.txt or copy at https://www.boost.org/LICENSE_1_0.txt)
//
// SPDX-License-Identifier: BSL-1.0

/// @file
/// @brief Database connections (sqlite::connection).

#ifndef SQLITE_CXX_CONNECTION_HXX
#define SQLITE_CXX_CONNECTION_HXX

#include <sqlite_cxx/detail/handle.hxx>
#include <sqlite_cxx/error.hxx>

#include <sqlite3.h>

#include <string_view>
#include <system_error>

namespace sqlite
{
  /// @brief Flags for connection::open, combined with `|`.
  ///
  /// Exactly one of open_flags::readonly and open_flags::readwrite is required; see
  /// https://sqlite.org/c3ref/open.html.
  enum class open_flags : int
  {
    readonly = SQLITE_OPEN_READONLY,   ///< Open for reading only; the database must exist.
    readwrite = SQLITE_OPEN_READWRITE, ///< Open for reading and writing; the database must exist unless combined with open_flags::create.
    create = SQLITE_OPEN_CREATE,       ///< Create the database if it does not exist (with open_flags::readwrite).
    uri = SQLITE_OPEN_URI,             ///< Interpret the path as a `file:` URI.
    memory = SQLITE_OPEN_MEMORY,       ///< In-memory database; the path names it for shared-cache use.
    nomutex = SQLITE_OPEN_NOMUTEX,     ///< Multi-thread mode: the connection must not be used by two threads at once.
    fullmutex = SQLITE_OPEN_FULLMUTEX, ///< Serialized mode: the connection is safe to share between threads.
    nofollow = SQLITE_OPEN_NOFOLLOW,   ///< Fail if the path is a symbolic link.
  };

  /// @brief Combines two sets of flags.
  /// @param left,right The flags to combine.
  /// @return The union of @p left and @p right.
  constexpr open_flags operator|(open_flags left, open_flags right) noexcept
  {
    return static_cast<open_flags>(static_cast<int>(left) | static_cast<int>(right));
  }

  /// @brief Intersects two sets of flags, e.g. to test for a flag.
  /// @param left,right The flags to intersect.
  /// @return The flags set in both @p left and @p right.
  constexpr open_flags operator&(open_flags left, open_flags right) noexcept
  {
    return static_cast<open_flags>(static_cast<int>(left) & static_cast<int>(right));
  }

  namespace detail
  {
    /// @brief Traits for a handle owning a `sqlite3*` connection.
    struct connection_traits : handle_traits<sqlite3*>
    {
      /// @brief Closes with `sqlite3_close_v2`, which cannot fail.
      ///
      /// With unfinalized statements the connection becomes a zombie and is
      /// closed when the last of them is finalized.
      /// @param value The connection to close.
      static void close(type value) noexcept { sqlite3_close_v2(value); }
    };
  } // namespace detail

  /// @brief A database connection, owning a `sqlite3*`.
  ///
  /// Modelled on the Networking TS `basic_socket`: every operation that can
  /// fail has a throwing overload (sqlite::error) and a `std::error_code`
  /// overload. Extended result codes are enabled on open. Connections are
  /// movable, not copyable.
  ///
  /// @code
  /// sqlite::connection db("app.db");
  /// db.execute("create table if not exists t (x integer)");
  /// @endcode
  /// @see connection_example.cxx
  class connection
  {
  public:
    /// @brief The native SQLite type.
    using native_handle_type = sqlite3*;

    /// @brief The flags used when none are given: open for writing, create if missing.
    static constexpr open_flags default_flags = open_flags::readwrite | open_flags::create;

    /// @brief Constructs a closed connection; call open() to open it.
    connection() noexcept = default;

    /// @brief Opens a connection; see open().
    /// @param path The database file name (`":memory:"` for an in-memory database), UTF-8.
    /// @param flags How to open it.
    /// @throws sqlite::error if opening fails.
    explicit connection(const char* path, open_flags flags = default_flags);

    /// @brief Takes ownership of an open connection.
    /// @param native The connection to own, or `nullptr` for a closed connection.
    explicit connection(native_handle_type native) noexcept : m_handle(native) {}

    /// @brief Takes ownership from another connection, which becomes closed.
    connection(connection&&) noexcept = default;

    /// @brief Closes this connection (like the destructor) and takes ownership from another one, which becomes closed.
    /// @return `*this`.
    connection& operator=(connection&&) noexcept = default;

    /// @brief Closes the connection with `sqlite3_close_v2`, which cannot fail.
    ///
    /// Statements that are still prepared keep it alive until they are finalized.
    ~connection() = default;

    /// @brief Opens a database with `sqlite3_open_v2`.
    ///
    /// On failure the connection stays closed.
    /// @param path The database file name (`":memory:"` for an in-memory database), UTF-8.
    /// @param flags How to open it.
    /// @throws sqlite::error with errc::misuse if the connection is already
    ///   open, or with SQLite's result code and `sqlite3_errmsg` in `what()`
    ///   if opening fails.
    void open(const char* path, open_flags flags = default_flags);

    /// @brief Opens a database with `sqlite3_open_v2`, reporting errors through @p ec.
    /// @param path The database file name (`":memory:"` for an in-memory database), UTF-8.
    /// @param flags How to open it.
    /// @param[out] ec Cleared on success; errc::misuse if the connection is
    ///   already open, otherwise SQLite's result code.
    /// @see open(const char*, open_flags)
    void open(const char* path, open_flags flags, std::error_code& ec) noexcept;

    /// @brief Closes the connection with `sqlite3_close`.
    ///
    /// Closing a closed connection succeeds. Unlike the destructor, this
    /// reports unfinalized statements or blobs instead of deferring the close.
    /// @throws sqlite::error with errc::busy while statements or blobs are
    ///   unfinalized; the connection then stays open.
    void close();

    /// @brief Closes the connection with `sqlite3_close`, reporting errors through @p ec.
    /// @param[out] ec Cleared on success; errc::busy while statements or blobs
    ///   are unfinalized, and the connection then stays open.
    /// @see close()
    void close(std::error_code& ec) noexcept;

    /// @brief Runs an SQL script.
    ///
    /// Runs every statement in @p sql in order, discarding result rows, and
    /// stops at the first error. Meant for schema setup and other scripts; use
    /// sqlite::statement to bind parameters or read results.
    /// @param sql Zero or more SQL statements; need not be NUL-terminated.
    /// @throws sqlite::error with errc::misuse if the connection is closed, or
    ///   with the result code and message of the first failing statement.
    void execute(std::string_view sql);

    /// @brief Runs an SQL script, reporting errors through @p ec.
    /// @param sql Zero or more SQL statements; need not be NUL-terminated.
    /// @param[out] ec Cleared on success; errc::misuse if the connection is
    ///   closed, otherwise the result code of the first failing statement.
    /// @see execute(std::string_view)
    void execute(std::string_view sql, std::error_code& ec) noexcept;

    /// @brief Whether the connection is open.
    bool is_open() const noexcept { return static_cast<bool>(m_handle); }

    /// @brief The native connection, or `nullptr` if closed; ownership is kept.
    native_handle_type native_handle() const noexcept { return m_handle.get(); }

    /// @brief Gives up ownership; the connection becomes closed.
    /// @return The native connection, which the caller must close.
    native_handle_type release() noexcept { return m_handle.release(); }

    /// @brief The message of the most recent failed call on this connection.
    /// @return `sqlite3_errmsg`, or `""` if the connection is closed. Valid
    ///   until the next call on the connection.
    const char* error_message() const noexcept;

  private:
    detail::handle<detail::connection_traits> m_handle;
  };
} // namespace sqlite

#endif /*SQLITE_CXX_CONNECTION_HXX*/
