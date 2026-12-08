// Copyright (c) 2026 Tobias Zindl
//
// Distributed under the Boost Software License, Version 1.0.
// (See accompanying file LICENSE.txt or copy at https://www.boost.org/LICENSE_1_0.txt)
//
// SPDX-License-Identifier: BSL-1.0

#ifndef SQLITE_CXX_CONNECTION_HXX
#define SQLITE_CXX_CONNECTION_HXX

#include <sqlite_cxx/detail/handle.hxx>
#include <sqlite_cxx/error.hxx>

#include <sqlite3.h>

#include <string_view>
#include <system_error>

namespace sqlite
{
  enum class open_flags : int
  {
    readonly = SQLITE_OPEN_READONLY,
    readwrite = SQLITE_OPEN_READWRITE,
    create = SQLITE_OPEN_CREATE,
    uri = SQLITE_OPEN_URI,
    memory = SQLITE_OPEN_MEMORY,
    nomutex = SQLITE_OPEN_NOMUTEX,
    fullmutex = SQLITE_OPEN_FULLMUTEX,
    nofollow = SQLITE_OPEN_NOFOLLOW,
  };

  constexpr open_flags operator|(open_flags left, open_flags right) noexcept
  {
    return static_cast<open_flags>(static_cast<int>(left) | static_cast<int>(right));
  }

  constexpr open_flags operator&(open_flags left, open_flags right) noexcept
  {
    return static_cast<open_flags>(static_cast<int>(left) & static_cast<int>(right));
  }

  namespace detail
  {
    struct connection_traits : handle_traits<sqlite3*>
    {
      // Cannot fail: with unfinalized statements the connection becomes a
      // zombie and is closed when the last of them is finalized.
      static void close(type value) noexcept { sqlite3_close_v2(value); }
    };
  } // namespace detail

  // A database connection, modelled on the Networking TS basic_socket: every
  // operation that can fail has a throwing overload (sqlite::error) and an
  // std::error_code overload. Extended result codes are enabled on open.
  class connection
  {
  public:
    using native_handle_type = sqlite3*;

    static constexpr open_flags default_flags = open_flags::readwrite | open_flags::create;

    connection() noexcept = default;

    // Opens path; throws sqlite::error on failure.
    explicit connection(const char* path, open_flags flags = default_flags);

    // Takes ownership of an open connection.
    explicit connection(native_handle_type native) noexcept : m_handle(native) {}

    connection(connection&&) noexcept = default;
    connection& operator=(connection&&) noexcept = default;

    // Closes with sqlite3_close_v2, which cannot fail.
    ~connection() = default;

    // Fails with errc::misuse if already open. On failure the connection
    // stays closed; the throwing overload carries sqlite3_errmsg in what().
    void open(const char* path, open_flags flags = default_flags);
    void open(const char* path, open_flags flags, std::error_code& ec) noexcept;

    // Fails with errc::busy while statements or blobs are unfinalized; the
    // connection then stays open. Closing a closed connection succeeds.
    void close();
    void close(std::error_code& ec) noexcept;

    // Runs every statement in sql in order, discarding result rows; stops at
    // the first error. For schema setup and other scripts; use
    // sqlite::statement to bind parameters or read results.
    void execute(std::string_view sql);
    void execute(std::string_view sql, std::error_code& ec) noexcept;

    bool is_open() const noexcept { return static_cast<bool>(m_handle); }
    native_handle_type native_handle() const noexcept { return m_handle.get(); }

    // Gives up ownership; the caller must close the returned handle.
    native_handle_type release() noexcept { return m_handle.release(); }

    // sqlite3_errmsg of the most recent failed call on this connection, or ""
    // if it is closed.
    const char* error_message() const noexcept;

  private:
    detail::handle<detail::connection_traits> m_handle;
  };
} // namespace sqlite

#endif /*SQLITE_CXX_CONNECTION_HXX*/
