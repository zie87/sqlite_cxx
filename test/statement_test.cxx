// Copyright (c) 2026 Tobias Zindl
//
// Distributed under the Boost Software License, Version 1.0.
// (See accompanying file LICENSE.txt or copy at https://www.boost.org/LICENSE_1_0.txt)
//
// SPDX-License-Identifier: BSL-1.0

#include <sqlite_cxx/statement.hxx>

#include <catch2/catch_test_macros.hpp>

#include <cstdint>
#include <cstring>
#include <limits>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace
{
  bool contains(const char* text, const char* part)
  {
    return std::string(text).find(part) != std::string::npos;
  }

  // Binds value to ?1 of "select ?1, typeof(?1)" and steps to the row.
  template <typename T>
  sqlite::statement select_bound(sqlite::connection& db, const T& value)
  {
    sqlite::statement stmt(db, "select ?1, typeof(?1)");
    stmt.bind(1, value);
    REQUIRE(stmt.step());
    return stmt;
  }
} // namespace

TEST_CASE("prepare, step and read a row", "[statement]")
{
  sqlite::connection db(":memory:");
  sqlite::statement stmt(db, "select 'Hello world!' as greeting");

  CHECK(stmt.is_open());
  CHECK(stmt.column_count() == 1);
  CHECK(std::string(stmt.column_name(0)) == "greeting");

  REQUIRE(stmt.step());
  CHECK(stmt.column_type(0) == sqlite::datatype::text);
  CHECK(stmt.column<std::string>(0) == "Hello world!");
  CHECK_FALSE(stmt.step());
}

TEST_CASE("bound values round-trip with their datatype", "[statement]")
{
  sqlite::connection db(":memory:");

  SECTION("integers")
  {
    auto stmt = select_bound(db, std::numeric_limits<std::int64_t>::max());
    CHECK(stmt.column<std::int64_t>(0) == std::numeric_limits<std::int64_t>::max());
    CHECK(stmt.column<std::string>(1) == "integer");

    stmt = select_bound(db, 42u);
    CHECK(stmt.column<unsigned>(0) == 42u);
    CHECK(stmt.column<int>(0) == 42);

    stmt = select_bound(db, true);
    CHECK(stmt.column<bool>(0));
    CHECK(stmt.column<int>(0) == 1);
  }

  SECTION("floating point")
  {
    auto stmt = select_bound(db, 2.5);
    CHECK(stmt.column<double>(0) == 2.5);
    CHECK(stmt.column<std::string>(1) == "real");
  }

  SECTION("text")
  {
    auto stmt = select_bound(db, "literal");
    CHECK(stmt.column<std::string>(0) == "literal");
    CHECK(stmt.column<std::string>(1) == "text");

    stmt = select_bound(db, std::string("string"));
    CHECK(stmt.column<std::string_view>(0) == "string");

    // Not NUL-terminated: only the viewed part is bound.
    stmt = select_bound(db, std::string_view("view-and-more").substr(0, 4));
    CHECK(std::string(stmt.column<const char*>(0)) == "view");

    stmt = select_bound(db, std::string_view());
    CHECK(stmt.column<std::string>(1) == "text");
    CHECK(stmt.column<std::string>(0).empty());
  }

  SECTION("blobs")
  {
    const unsigned char bytes[] = {0, 1, 2, 255};
    auto stmt = select_bound(db, sqlite::blob_view{bytes, sizeof(bytes)});
    CHECK(stmt.column<std::string>(1) == "blob");
    auto blob = stmt.column<sqlite::blob_view>(0);
    REQUIRE(blob.size == sizeof(bytes));
    CHECK(std::memcmp(blob.data, bytes, sizeof(bytes)) == 0);

    stmt = select_bound(db, sqlite::blob_view{});
    CHECK(stmt.column<std::string>(1) == "blob");
    CHECK(stmt.column<sqlite::blob_view>(0).size == 0);
  }

  SECTION("NULL")
  {
    auto stmt = select_bound(db, nullptr);
    CHECK(stmt.column<std::string>(1) == "null");
    CHECK(stmt.column_type(0) == sqlite::datatype::null);

    stmt = select_bound(db, static_cast<const char*>(nullptr));
    CHECK(stmt.column<std::string>(1) == "null");

    stmt = select_bound(db, std::optional<int>());
    CHECK(stmt.column<std::string>(1) == "null");

    stmt = select_bound(db, std::optional<int>(7));
    CHECK(stmt.column<std::optional<int>>(0) == 7);
  }
}

TEST_CASE("NULL columns read as defaults unless optional", "[statement]")
{
  sqlite::connection db(":memory:");
  sqlite::statement stmt(db, "select null");
  REQUIRE(stmt.step());

  CHECK(stmt.column<int>(0) == 0);
  CHECK(stmt.column<double>(0) == 0.0);
  CHECK(stmt.column<std::string>(0).empty());
  CHECK(stmt.column<std::string_view>(0).empty());
  CHECK(stmt.column<const char*>(0) == nullptr);
  CHECK(stmt.column<sqlite::blob_view>(0).size == 0);
  CHECK_FALSE(stmt.column<std::optional<int>>(0).has_value());
  CHECK_FALSE(stmt.column<std::optional<std::string>>(0).has_value());
}

TEST_CASE("reset reruns a statement with new bindings", "[statement]")
{
  sqlite::connection db(":memory:");
  db.execute("create table t(x)");

  sqlite::statement insert(db, "insert into t values(:x)");
  CHECK(insert.parameter_count() == 1);
  REQUIRE(insert.parameter_index(":x") == 1);
  CHECK(insert.parameter_index(":missing") == 0);

  for (int i = 1; i <= 3; ++i)
  {
    insert.bind(":x", i);
    CHECK_FALSE(insert.step());
    insert.reset();
  }
  insert.clear_bindings();
  CHECK_FALSE(insert.step());

  sqlite::statement select(db, "select count(x), sum(x) from t");
  REQUIRE(select.step());
  CHECK(select.column<int>(0) == 3); // count ignores the NULL row
  CHECK(select.column<int>(1) == 6);
}

TEST_CASE("bind by name", "[statement]")
{
  sqlite::connection db(":memory:");

  SECTION("all prefixes; a repeated name is one parameter")
  {
    sqlite::statement stmt(db, "select :a, @b, $c, :a");
    CHECK(stmt.parameter_count() == 3);
    stmt.bind(":a", 1);
    stmt.bind("@b", "two");
    stmt.bind("$c", std::optional<double>());
    REQUIRE(stmt.step());
    CHECK(stmt.column<int>(0) == 1);
    CHECK(stmt.column<std::string>(1) == "two");
    CHECK_FALSE(stmt.column<std::optional<double>>(2).has_value());
    CHECK(stmt.column<int>(3) == 1);
  }

  SECTION("name and index refer to the same parameter")
  {
    sqlite::statement stmt(db, "select :a");
    stmt.bind(":a", 1);
    stmt.bind(1, 2);
    REQUIRE(stmt.step());
    CHECK(stmt.column<int>(0) == 2);
  }

  SECTION("index overloads still win for integer literals")
  {
    sqlite::statement stmt(db, "select ?");
    std::error_code ec;
    stmt.bind(0, 1, ec); // int overload: index 0 is out of range, not a null name
    CHECK(ec == sqlite::errc::range);
  }

  SECTION("unknown name")
  {
    sqlite::statement stmt(db, "select :a");
    std::error_code ec;
    stmt.bind(":b", 1, ec);
    CHECK(ec == sqlite::errc::range);
    stmt.bind("a", 1, ec); // the prefix is part of the name
    CHECK(ec == sqlite::errc::range);
    stmt.bind(static_cast<const char*>(nullptr), 1, ec);
    CHECK(ec == sqlite::errc::range);

    try
    {
      stmt.bind(":b", 1);
      FAIL("expected sqlite::error");
    }
    catch (const sqlite::error& e)
    {
      CHECK(e.code() == sqlite::errc::range);
      CHECK(std::string(e.what()).find("no parameter named :b") != std::string::npos);
    }
  }

  SECTION("unprepared statement")
  {
    sqlite::statement stmt;
    std::error_code ec;
    stmt.bind(":a", 1, ec);
    CHECK(ec == sqlite::errc::misuse);
    CHECK_THROWS_AS(stmt.bind(":a", 1), sqlite::error);
  }

  SECTION("running statement")
  {
    sqlite::statement stmt(db, "select :a union all select :a");
    stmt.bind(":a", 1);
    REQUIRE(stmt.step());
    std::error_code ec;
    stmt.bind(":a", 2, ec);
    CHECK(ec == sqlite::errc::misuse);
  }
}

TEST_CASE("prepare failures leave the statement unprepared", "[statement]")
{
  sqlite::connection db(":memory:");

  SECTION("syntax error")
  {
    sqlite::statement stmt;
    std::error_code ec;
    stmt.prepare(db, "selec 1", ec);
    CHECK(ec == sqlite::errc::error);
    CHECK(contains(db.error_message(), "syntax error"));
    CHECK_FALSE(stmt.is_open());

    try
    {
      stmt.prepare(db, "select * from missing");
      FAIL("expected sqlite::error");
    }
    catch (const sqlite::error& e)
    {
      CHECK(e.code() == sqlite::errc::error);
      CHECK(contains(e.what(), "no such table: missing"));
    }
  }

  SECTION("failed prepare finalizes the previous statement")
  {
    sqlite::statement stmt(db, "select 1");
    std::error_code ec;
    stmt.prepare(db, "selec 1", ec);
    CHECK(ec);
    CHECK_FALSE(stmt.is_open());
  }

  SECTION("no statement")
  {
    std::error_code ec;
    sqlite::statement stmt;
    stmt.prepare(db, "  -- only a comment", ec);
    CHECK(ec == sqlite::errc::misuse);
    CHECK_THROWS_AS(stmt.prepare(db, ""), sqlite::error);
  }

  SECTION("more than one statement")
  {
    std::error_code ec;
    sqlite::statement stmt;
    stmt.prepare(db, "select 1; select 2", ec);
    CHECK(ec == sqlite::errc::misuse);
    CHECK_FALSE(stmt.is_open());

    try
    {
      stmt.prepare(db, "create table a(x); insert into a values(1)");
      FAIL("expected sqlite::error");
    }
    catch (const sqlite::error& e)
    {
      CHECK(e.code() == sqlite::errc::misuse);
      CHECK(contains(e.what(), "more than one statement"));
    }
  }

  SECTION("trailing semicolons, whitespace and comments are fine")
  {
    std::error_code ec;
    sqlite::statement stmt;
    stmt.prepare(db, "select 1; ;  -- comment\n /* block */ ", ec);
    CHECK_FALSE(ec);
    CHECK(stmt.is_open());
  }

  SECTION("closed connection")
  {
    sqlite::connection closed;
    std::error_code ec;
    sqlite::statement stmt;
    stmt.prepare(closed, "select 1", ec);
    CHECK(ec == sqlite::errc::misuse);
    CHECK_THROWS_AS(sqlite::statement(closed, "select 1"), sqlite::error);
  }
}

TEST_CASE("bind errors", "[statement]")
{
  sqlite::connection db(":memory:");

  SECTION("index out of range")
  {
    sqlite::statement stmt(db, "select ?");
    std::error_code ec;
    stmt.bind(2, 1, ec);
    CHECK(ec == sqlite::errc::range);
    CHECK_THROWS_AS(stmt.bind(0, 1), sqlite::error);
    stmt.bind(1, 1, ec);
    CHECK_FALSE(ec);
  }

  SECTION("unprepared statement")
  {
    sqlite::statement stmt;
    std::error_code ec;
    stmt.bind(1, 1, ec);
    CHECK(ec == sqlite::errc::misuse);
    CHECK_THROWS_AS(stmt.bind(1, "text"), sqlite::error);
  }

  SECTION("running statement")
  {
    sqlite::statement stmt(db, "select ?1 union all select ?1");
    stmt.bind(1, 1);
    REQUIRE(stmt.step());
    std::error_code ec;
    stmt.bind(1, 2, ec);
    CHECK(ec == sqlite::errc::misuse);
  }
}

TEST_CASE("step errors", "[statement]")
{
  sqlite::connection db(":memory:");
  db.execute("create table t(x unique); insert into t values(1);");
  sqlite::statement insert(db, "insert into t values(1)");

  SECTION("error_code overload")
  {
    std::error_code ec;
    CHECK_FALSE(insert.step(ec));
    CHECK(ec == sqlite::errc::constraint);
    CHECK(ec.value() == SQLITE_CONSTRAINT_UNIQUE);
    CHECK(contains(db.error_message(), "UNIQUE constraint failed"));
  }

  SECTION("throwing overload")
  {
    try
    {
      insert.step();
      FAIL("expected sqlite::error");
    }
    catch (const sqlite::error& e)
    {
      CHECK(e.code().value() == SQLITE_CONSTRAINT_UNIQUE);
      CHECK(contains(e.what(), "UNIQUE constraint failed"));
    }
  }

  SECTION("unprepared statement")
  {
    sqlite::statement stmt;
    std::error_code ec;
    CHECK_FALSE(stmt.step(ec));
    CHECK(ec == sqlite::errc::misuse);
    CHECK_THROWS_AS(stmt.step(), sqlite::error);
  }
}

TEST_CASE("statement lifetime and ownership", "[statement]")
{
  SECTION("statement may outlive its connection")
  {
    sqlite::statement stmt;
    {
      sqlite::connection db(":memory:");
      stmt.prepare(db, "select 5");
    }
    REQUIRE(stmt.step());
    CHECK(stmt.column<int>(0) == 5);
  }

  SECTION("connection close reports open statements")
  {
    sqlite::connection db(":memory:");
    sqlite::statement stmt(db, "select 1");
    std::error_code ec;
    db.close(ec);
    CHECK(ec == sqlite::errc::busy);
    stmt.finalize();
    CHECK_FALSE(stmt.is_open());
    db.close(ec);
    CHECK_FALSE(ec);
  }

  SECTION("move, release and adopt")
  {
    sqlite::connection db(":memory:");
    sqlite::statement a(db, "select 1");
    sqlite3_stmt* native = a.native_handle();

    sqlite::statement b(std::move(a));
    CHECK_FALSE(a.is_open());
    CHECK(b.native_handle() == native);

    sqlite::statement c(b.release());
    CHECK_FALSE(b.is_open());
    CHECK(c.native_handle() == native);
  }
}
