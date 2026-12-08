// Copyright (c) 2026 Tobias Zindl
//
// Distributed under the Boost Software License, Version 1.0.
// (See accompanying file LICENSE.txt or copy at https://www.boost.org/LICENSE_1_0.txt)
//
// SPDX-License-Identifier: BSL-1.0

#include <sqlite_cxx/error.hxx>

#include <catch2/catch_test_macros.hpp>

#include <string>

TEST_CASE("error codes use the sqlite category", "[error]")
{
  std::error_code ec = sqlite::make_error_code(SQLITE_BUSY);

  CHECK(ec.category() == sqlite::category());
  CHECK(std::string(ec.category().name()) == "sqlite");
  CHECK(ec.message() == sqlite3_errstr(SQLITE_BUSY));
}

TEST_CASE("errc conditions match primary and extended codes", "[error]")
{
  CHECK(sqlite::make_error_code(SQLITE_BUSY) == sqlite::errc::busy);
  CHECK(sqlite::make_error_code(SQLITE_BUSY_SNAPSHOT) == sqlite::errc::busy);
  CHECK(sqlite::make_error_code(SQLITE_CONSTRAINT_UNIQUE) == sqlite::errc::constraint);

  CHECK(sqlite::make_error_code(SQLITE_BUSY_SNAPSHOT) != sqlite::errc::locked);
  CHECK(sqlite::make_error_code(SQLITE_BUSY) != std::error_code(SQLITE_BUSY, std::generic_category()));
}

TEST_CASE("sqlite codes map to portable std::errc conditions", "[error]")
{
  CHECK(sqlite::make_error_code(SQLITE_BUSY) == std::errc::device_or_resource_busy);
  CHECK(sqlite::make_error_code(SQLITE_NOMEM) == std::errc::not_enough_memory);
  CHECK(sqlite::make_error_code(SQLITE_IOERR_READ) == std::errc::io_error);
  CHECK(sqlite::make_error_code(SQLITE_CONSTRAINT) != std::errc::io_error);

  CHECK(sqlite::make_error_code(SQLITE_CONSTRAINT_UNIQUE).default_error_condition() == sqlite::errc::constraint);
}

TEST_CASE("error carries the code and the detailed message", "[error]")
{
  sqlite::error e(SQLITE_ERROR, "no such table: foo");

  CHECK(e.code() == sqlite::errc::error);
  CHECK(std::string(e.what()).find("no such table: foo") != std::string::npos);
}
