// Copyright (c) 2026 Tobias Zindl
//
// Distributed under the Boost Software License, Version 1.0.
// (See accompanying file LICENSE.txt or copy at https://www.boost.org/LICENSE_1_0.txt)
//
// SPDX-License-Identifier: BSL-1.0

#ifndef SQLITE_CXX_ERROR_HXX
#define SQLITE_CXX_ERROR_HXX

#include <sqlite3.h>

#include <system_error>

namespace sqlite
{
  // Category of error codes returned by the SQLite C API. Values are SQLite
  // result codes, including extended ones (e.g. SQLITE_BUSY_SNAPSHOT).
  const std::error_category& category() noexcept;

  inline std::error_code make_error_code(int result) noexcept
  {
    return {result, category()};
  }

  // Primary result codes, usable as error conditions:
  // `ec == sqlite::errc::busy` also matches extended codes such as
  // SQLITE_BUSY_SNAPSHOT.
  enum class errc
  {
    error = SQLITE_ERROR,
    internal = SQLITE_INTERNAL,
    perm = SQLITE_PERM,
    abort = SQLITE_ABORT,
    busy = SQLITE_BUSY,
    locked = SQLITE_LOCKED,
    nomem = SQLITE_NOMEM,
    readonly = SQLITE_READONLY,
    interrupt = SQLITE_INTERRUPT,
    ioerr = SQLITE_IOERR,
    corrupt = SQLITE_CORRUPT,
    notfound = SQLITE_NOTFOUND,
    full = SQLITE_FULL,
    cantopen = SQLITE_CANTOPEN,
    protocol = SQLITE_PROTOCOL,
    empty = SQLITE_EMPTY,
    schema = SQLITE_SCHEMA,
    toobig = SQLITE_TOOBIG,
    constraint = SQLITE_CONSTRAINT,
    mismatch = SQLITE_MISMATCH,
    misuse = SQLITE_MISUSE,
    nolfs = SQLITE_NOLFS,
    auth = SQLITE_AUTH,
    format = SQLITE_FORMAT,
    range = SQLITE_RANGE,
    notadb = SQLITE_NOTADB,
    notice = SQLITE_NOTICE,
    warning = SQLITE_WARNING,
  };

  inline std::error_condition make_error_condition(errc value) noexcept
  {
    return {static_cast<int>(value), category()};
  }

  // Thrown by the throwing overloads. what() carries the detailed message from
  // sqlite3_errmsg (e.g. "no such table: foo"), code() the result code.
  class error : public std::system_error
  {
  public:
    error(int result, const char* message) : std::system_error(make_error_code(result), message) {}
  };
} // namespace sqlite

namespace std
{
  template <>
  struct is_error_condition_enum<sqlite::errc> : true_type
  {
  };
} // namespace std

#endif /*SQLITE_CXX_ERROR_HXX*/
