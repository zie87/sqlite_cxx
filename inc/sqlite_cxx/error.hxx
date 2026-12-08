// Copyright (c) 2026 Tobias Zindl
//
// Distributed under the Boost Software License, Version 1.0.
// (See accompanying file LICENSE.txt or copy at https://www.boost.org/LICENSE_1_0.txt)
//
// SPDX-License-Identifier: BSL-1.0

/// @file
/// @brief Error reporting: the sqlite error category, sqlite::errc and sqlite::error.

#ifndef SQLITE_CXX_ERROR_HXX
#define SQLITE_CXX_ERROR_HXX

#include <sqlite3.h>

#include <system_error>

/// @brief The sqlite_cxx library.
///
/// The API is modelled on the Networking TS `basic_socket`: every operation
/// that can fail has a throwing overload, which throws sqlite::error, and an
/// overload taking a `std::error_code&`, whose codes belong to
/// sqlite::category() and compare against sqlite::errc.
namespace sqlite
{
  /// @brief The category of error codes returned by the SQLite C API.
  ///
  /// Values are SQLite result codes, including extended ones (e.g.
  /// `SQLITE_BUSY_SNAPSHOT`). `message()` is `sqlite3_errstr`. Codes map to
  /// the portable `std::errc` conditions where one fits (e.g. `SQLITE_BUSY`
  /// to `std::errc::device_or_resource_busy`).
  /// @return The singleton category, named `"sqlite"`.
  const std::error_category& category() noexcept;

  /// @brief Makes an error code of sqlite::category().
  /// @param result An SQLite result code, primary or extended.
  /// @return `{result, category()}`.
  inline std::error_code make_error_code(int result) noexcept
  {
    return {result, category()};
  }

  /// @brief The primary SQLite result codes, usable as error conditions.
  ///
  /// A condition matches its primary code and all extended codes derived from
  /// it: `ec == sqlite::errc::busy` also holds for `SQLITE_BUSY_SNAPSHOT`.
  /// See https://sqlite.org/rescode.html for the meaning of each code.
  enum class errc
  {
    error = SQLITE_ERROR,           ///< Generic error (`SQLITE_ERROR`).
    internal = SQLITE_INTERNAL,     ///< Internal malfunction in SQLite (`SQLITE_INTERNAL`).
    perm = SQLITE_PERM,             ///< Access permission denied (`SQLITE_PERM`).
    abort = SQLITE_ABORT,           ///< Operation aborted (`SQLITE_ABORT`).
    busy = SQLITE_BUSY,             ///< Database file is locked by another connection (`SQLITE_BUSY`).
    locked = SQLITE_LOCKED,         ///< Table is locked within the same connection (`SQLITE_LOCKED`).
    nomem = SQLITE_NOMEM,           ///< Out of memory (`SQLITE_NOMEM`).
    readonly = SQLITE_READONLY,     ///< Attempt to write a read-only database (`SQLITE_READONLY`).
    interrupt = SQLITE_INTERRUPT,   ///< Interrupted by `sqlite3_interrupt` (`SQLITE_INTERRUPT`).
    ioerr = SQLITE_IOERR,           ///< Disk I/O error (`SQLITE_IOERR`).
    corrupt = SQLITE_CORRUPT,       ///< Database disk image is malformed (`SQLITE_CORRUPT`).
    notfound = SQLITE_NOTFOUND,     ///< Unknown file-control opcode (`SQLITE_NOTFOUND`).
    full = SQLITE_FULL,             ///< Database or disk is full (`SQLITE_FULL`).
    cantopen = SQLITE_CANTOPEN,     ///< Unable to open the database file (`SQLITE_CANTOPEN`).
    protocol = SQLITE_PROTOCOL,     ///< Locking protocol error (`SQLITE_PROTOCOL`).
    empty = SQLITE_EMPTY,           ///< Not used by SQLite (`SQLITE_EMPTY`).
    schema = SQLITE_SCHEMA,         ///< Database schema changed (`SQLITE_SCHEMA`).
    toobig = SQLITE_TOOBIG,         ///< String or blob too big (`SQLITE_TOOBIG`).
    constraint = SQLITE_CONSTRAINT, ///< Constraint violation (`SQLITE_CONSTRAINT`).
    mismatch = SQLITE_MISMATCH,     ///< Datatype mismatch (`SQLITE_MISMATCH`).
    misuse = SQLITE_MISUSE,         ///< Library used incorrectly (`SQLITE_MISUSE`).
    nolfs = SQLITE_NOLFS,           ///< Large file support unavailable (`SQLITE_NOLFS`).
    auth = SQLITE_AUTH,             ///< Authorization denied (`SQLITE_AUTH`).
    format = SQLITE_FORMAT,         ///< Not used by SQLite (`SQLITE_FORMAT`).
    range = SQLITE_RANGE,           ///< Parameter index out of range (`SQLITE_RANGE`).
    notadb = SQLITE_NOTADB,         ///< File is not a database (`SQLITE_NOTADB`).
    notice = SQLITE_NOTICE,         ///< Notification from `sqlite3_log` (`SQLITE_NOTICE`).
    warning = SQLITE_WARNING,       ///< Warning from `sqlite3_log` (`SQLITE_WARNING`).
  };

  /// @brief Makes an error condition of sqlite::category(); enables `ec == errc::...`.
  /// @param value The primary result code to match.
  /// @return `{value, category()}`.
  inline std::error_condition make_error_condition(errc value) noexcept
  {
    return {static_cast<int>(value), category()};
  }

  /// @brief The exception thrown by the throwing overloads.
  ///
  /// `what()` carries the detailed message from `sqlite3_errmsg` (e.g.
  /// `"no such table: foo"`), `code()` the result code, which compares
  /// against sqlite::errc.
  class error : public std::system_error
  {
  public:
    /// @brief Constructs the exception.
    /// @param result The SQLite result code, primary or extended.
    /// @param message The detailed message, returned by `what()`.
    error(int result, const char* message) : std::system_error(make_error_code(result), message) {}
  };
} // namespace sqlite

namespace std
{
  /// @brief Marks sqlite::errc as an error condition enum.
  template <>
  struct is_error_condition_enum<sqlite::errc> : true_type
  {
  };
} // namespace std

#endif /*SQLITE_CXX_ERROR_HXX*/
