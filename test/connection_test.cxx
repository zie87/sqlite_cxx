// Copyright (c) 2026 Tobias Zindl
//
// Distributed under the Boost Software License, Version 1.0.
// (See accompanying file LICENSE.txt or copy at https://www.boost.org/LICENSE_1_0.txt)
//
// SPDX-License-Identifier: BSL-1.0

#include <sqlite_cxx/connection.hxx>

#include <catch2/catch_test_macros.hpp>

#include <string>
#include <utility>

namespace
{
  // Directory that does not exist, so opening fails with SQLITE_CANTOPEN.
  const char* const unopenable = "/nonexistent-sqlite-cxx-dir/test.db";

  sqlite3_stmt* prepare(sqlite::connection& db, const char* sql)
  {
    sqlite3_stmt* stmt = nullptr;
    REQUIRE(SQLITE_OK == sqlite3_prepare_v2(db.native_handle(), sql, -1, &stmt, nullptr));
    return stmt;
  }
} // namespace

TEST_CASE("default constructed connection is closed", "[connection]")
{
  sqlite::connection db;
  CHECK_FALSE(db.is_open());
  CHECK(db.native_handle() == nullptr);
  CHECK(std::string(db.error_message()).empty());

  std::error_code ec = sqlite::make_error_code(SQLITE_ERROR);
  db.close(ec);
  CHECK_FALSE(ec);
  CHECK_NOTHROW(db.close());
}

TEST_CASE("open an in-memory database", "[connection]")
{
  SECTION("throwing constructor")
  {
    sqlite::connection db(":memory:");
    CHECK(db.is_open());
    CHECK(db.native_handle() != nullptr);
  }

  SECTION("error_code overload")
  {
    sqlite::connection db;
    std::error_code ec = sqlite::make_error_code(SQLITE_ERROR);
    db.open(":memory:", sqlite::connection::default_flags, ec);
    CHECK_FALSE(ec);
    CHECK(db.is_open());
  }
}

TEST_CASE("failed open leaves the connection closed", "[connection]")
{
  SECTION("throwing overload carries code and message")
  {
    try
    {
      sqlite::connection db(unopenable);
      FAIL("expected sqlite::error");
    }
    catch (const sqlite::error& e)
    {
      CHECK(e.code() == sqlite::errc::cantopen);
      CHECK(std::string(e.what()).find("unable to open database file") != std::string::npos);
    }
  }

  SECTION("error_code overload")
  {
    sqlite::connection db;
    std::error_code ec;
    db.open(unopenable, sqlite::connection::default_flags, ec);
    CHECK(ec == sqlite::errc::cantopen);
    CHECK_FALSE(db.is_open());
  }
}

TEST_CASE("opening an open connection is misuse", "[connection]")
{
  sqlite::connection db(":memory:");
  sqlite3* before = db.native_handle();

  std::error_code ec;
  db.open(":memory:", sqlite::connection::default_flags, ec);
  CHECK(ec == sqlite::errc::misuse);
  CHECK_THROWS_AS(db.open(":memory:"), sqlite::error);
  CHECK(db.native_handle() == before);
}

TEST_CASE("close fails while statements are unfinalized", "[connection]")
{
  sqlite::connection db(":memory:");
  sqlite3_stmt* stmt = prepare(db, "select 1");

  std::error_code ec;
  db.close(ec);
  CHECK(ec == sqlite::errc::busy);
  CHECK(db.is_open());

  try
  {
    db.close();
    FAIL("expected sqlite::error");
  }
  catch (const sqlite::error& e)
  {
    CHECK(e.code() == sqlite::errc::busy);
    CHECK(std::string(e.what()).find("unfinalized") != std::string::npos);
  }
  CHECK(db.is_open());

  sqlite3_finalize(stmt);
  db.close(ec);
  CHECK_FALSE(ec);
  CHECK_FALSE(db.is_open());
}

TEST_CASE("destructor closes despite unfinalized statements", "[connection]")
{
  // The connection becomes a zombie and is freed by the finalize; a leak would
  // be reported by the sanitizer build.
  sqlite3_stmt* stmt = nullptr;
  {
    sqlite::connection db(":memory:");
    stmt = prepare(db, "select 1");
  }
  CHECK(SQLITE_ROW == sqlite3_step(stmt));
  CHECK(SQLITE_OK == sqlite3_finalize(stmt));
}

TEST_CASE("extended result codes are enabled", "[connection]")
{
  sqlite::connection db(":memory:");
  int result = sqlite3_exec(db.native_handle(), "create table t(x unique); insert into t values(1); insert into t values(1);", nullptr, nullptr, nullptr);
  CHECK(result == SQLITE_CONSTRAINT_UNIQUE);
  CHECK(std::string(db.error_message()).find("UNIQUE") != std::string::npos);
}

TEST_CASE("execute runs a script", "[connection]")
{
  sqlite::connection db(":memory:");

  SECTION("all statements run, rows are discarded")
  {
    db.execute("create table t(x); -- comment\n insert into t values(1); select * from t; insert into t values(2);");
    sqlite3_stmt* stmt = nullptr;
    REQUIRE(SQLITE_OK == sqlite3_prepare_v2(db.native_handle(), "select count(*) from t", -1, &stmt, nullptr));
    REQUIRE(SQLITE_ROW == sqlite3_step(stmt));
    CHECK(sqlite3_column_int(stmt, 0) == 2);
    sqlite3_finalize(stmt);
  }

  SECTION("sql need not be NUL-terminated")
  {
    std::string_view sql("create table t(x);garbage");
    CHECK_NOTHROW(db.execute(sql.substr(0, 18)));
  }

  SECTION("empty script")
  {
    std::error_code ec = sqlite::make_error_code(SQLITE_ERROR);
    db.execute("", ec);
    CHECK_FALSE(ec);
  }

  SECTION("stops at the first error")
  {
    try
    {
      db.execute("create table t(x); insert into missing values(1); create table u(x);");
      FAIL("expected sqlite::error");
    }
    catch (const sqlite::error& e)
    {
      CHECK(e.code() == sqlite::errc::error);
      CHECK(std::string(e.what()).find("no such table: missing") != std::string::npos);
    }

    std::error_code ec;
    db.execute("select * from u", ec);
    CHECK(ec == sqlite::errc::error); // u was never created
  }

  SECTION("closed connection")
  {
    sqlite::connection closed;
    std::error_code ec;
    closed.execute("select 1", ec);
    CHECK(ec == sqlite::errc::misuse);
    CHECK_THROWS_AS(closed.execute("select 1"), sqlite::error);
  }
}

TEST_CASE("connection ownership", "[connection]")
{
  SECTION("move transfers the connection")
  {
    sqlite::connection a(":memory:");
    sqlite3* native = a.native_handle();

    sqlite::connection b(std::move(a));
    CHECK_FALSE(a.is_open());
    CHECK(b.native_handle() == native);

    sqlite::connection c;
    c = std::move(b);
    CHECK(c.native_handle() == native);
  }

  SECTION("release and adopt")
  {
    sqlite::connection a(":memory:");
    sqlite3* native = a.release();
    CHECK_FALSE(a.is_open());

    sqlite::connection b(native);
    CHECK(b.native_handle() == native);
  }
}
