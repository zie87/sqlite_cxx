// Copyright (c) 2026 Tobias Zindl
//
// Distributed under the Boost Software License, Version 1.0.
// (See accompanying file LICENSE.txt or copy at https://www.boost.org/LICENSE_1_0.txt)
//
// SPDX-License-Identifier: BSL-1.0

#include <sqlite_cxx/error.hxx>

namespace sqlite
{
  namespace
  {
    /// The primary result code of a possibly extended one (its low byte).
    int primary(int result) noexcept
    {
      return result & 0xff;
    }

    /// The implementation of sqlite::category().
    class category_impl : public std::error_category
    {
    public:
      const char* name() const noexcept override { return "sqlite"; }

      std::string message(int result) const override { return sqlite3_errstr(result); }

      std::error_condition default_error_condition(int result) const noexcept override
      {
        switch (primary(result))
        {
          case SQLITE_PERM:
          case SQLITE_AUTH:
            return std::errc::permission_denied;
          case SQLITE_BUSY:
            return std::errc::device_or_resource_busy;
          case SQLITE_NOMEM:
            return std::errc::not_enough_memory;
          case SQLITE_INTERRUPT:
            return std::errc::interrupted;
          case SQLITE_IOERR:
            return std::errc::io_error;
          case SQLITE_FULL:
            return std::errc::no_space_on_device;
          case SQLITE_TOOBIG:
            return std::errc::value_too_large;
          default:
            return {primary(result), *this};
        }
      }

      bool equivalent(int result, const std::error_condition& condition) const noexcept override
      {
        // sqlite::errc conditions compare by primary code, so extended codes match.
        if (condition.category() == *this) return primary(result) == condition.value();
        return default_error_condition(result) == condition;
      }
    };
  } // namespace

  const std::error_category& category() noexcept
  {
    static const category_impl instance;
    return instance;
  }
} // namespace sqlite
