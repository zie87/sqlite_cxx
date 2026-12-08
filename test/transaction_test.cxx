// Copyright (c) 2026 Tobias Zindl
//
// Distributed under the Boost Software License, Version 1.0.
// (See accompanying file LICENSE.txt or copy at https://www.boost.org/LICENSE_1_0.txt)
//
// SPDX-License-Identifier: BSL-1.0

#include <sqlite_cxx/statement.hxx>
#include <sqlite_cxx/transaction.hxx>

#include <catch2/catch_test_macros.hpp>

#include <filesystem>
#include <random>
#include <stdexcept>
#include <string>
#include <utility>

namespace
{
  // Database file in the temp directory, removed with its journal afterwards.
  // Locking needs a real file shared by two connections.
  class temp_database
  {
  public:
    temp_database() : m_path(std::filesystem::temp_directory_path() / ("sqlite_cxx_transaction_test_" + std::to_string(std::random_device()()) + ".db")) {}

    ~temp_database()
    {
      std::error_code ignored;
      std::filesystem::remove(m_path, ignored);
      std::filesystem::remove(m_path.string() + "-journal", ignored);
    }

    std::string path() const { return m_path.string(); }

  private:
    std::filesystem::path m_path;
  };

  int count_rows(sqlite::connection& db)
  {
    sqlite::statement stmt(db, "select count(*) from t");
    REQUIRE(stmt.step());
    return stmt.column<int>(0);
  }

  bool in_transaction(sqlite::connection& db)
  {
    return 0 == sqlite3_get_autocommit(db.native_handle());
  }

  bool contains(const char* text, const char* part)
  {
    return std::string(text).find(part) != std::string::npos;
  }
} // namespace

TEST_CASE("commit keeps the changes", "[transaction]")
{
  sqlite::connection db(":memory:");
  db.execute("create table t(x)");

  sqlite::transaction tx(db);
  CHECK(tx.is_active());
  CHECK(in_transaction(db));

  db.execute("insert into t values(1)");
  tx.commit();

  CHECK_FALSE(tx.is_active());
  CHECK_FALSE(in_transaction(db));
  CHECK(count_rows(db) == 1);
}

TEST_CASE("an uncommitted transaction is rolled back", "[transaction]")
{
  sqlite::connection db(":memory:");
  db.execute("create table t(x)");

  SECTION("by the destructor")
  {
    {
      sqlite::transaction tx(db);
      db.execute("insert into t values(1)");
    }
    CHECK_FALSE(in_transaction(db));
    CHECK(count_rows(db) == 0);
  }

  SECTION("when an exception leaves the scope")
  {
    try
    {
      sqlite::transaction tx(db);
      db.execute("insert into t values(1)");
      throw std::runtime_error("abort");
    }
    catch (const std::runtime_error&)
    {
    }
    CHECK(count_rows(db) == 0);
  }

  SECTION("by an explicit rollback")
  {
    sqlite::transaction tx(db);
    db.execute("insert into t values(1)");
    tx.rollback();
    CHECK_FALSE(tx.is_active());
    CHECK(count_rows(db) == 0);
  }

  SECTION("by move assignment over an active guard")
  {
    sqlite::transaction tx(db);
    db.execute("insert into t values(1)");
    tx = sqlite::transaction();
    CHECK_FALSE(tx.is_active());
    CHECK(count_rows(db) == 0);
  }
}

TEST_CASE("misuse of the guard", "[transaction]")
{
  sqlite::connection db(":memory:");

  SECTION("commit and rollback need an active guard")
  {
    sqlite::transaction tx;
    std::error_code ec;
    tx.commit(ec);
    CHECK(ec == sqlite::errc::misuse);
    tx.rollback(ec);
    CHECK(ec == sqlite::errc::misuse);
    CHECK_THROWS_AS(tx.commit(), sqlite::error);
    CHECK_THROWS_AS(tx.rollback(), sqlite::error);
  }

  SECTION("commit twice")
  {
    sqlite::transaction tx(db);
    tx.commit();
    try
    {
      tx.commit();
      FAIL("expected sqlite::error");
    }
    catch (const sqlite::error& e)
    {
      CHECK(e.code() == sqlite::errc::misuse);
      CHECK(contains(e.what(), "no transaction is active"));
    }
  }

  SECTION("begin on an active guard")
  {
    sqlite::transaction tx(db);
    std::error_code ec;
    tx.begin(db, sqlite::transaction_mode::deferred, ec);
    CHECK(ec == sqlite::errc::misuse);
    CHECK(tx.is_active());
  }

  SECTION("begin on a closed connection")
  {
    sqlite::connection closed;
    sqlite::transaction tx;
    std::error_code ec;
    tx.begin(closed, sqlite::transaction_mode::deferred, ec);
    CHECK(ec == sqlite::errc::misuse);
    CHECK_FALSE(tx.is_active());
    CHECK_THROWS_AS(sqlite::transaction(closed), sqlite::error);
  }

  SECTION("transactions do not nest")
  {
    sqlite::transaction outer(db);
    try
    {
      sqlite::transaction inner(db);
      FAIL("expected sqlite::error");
    }
    catch (const sqlite::error& e)
    {
      CHECK(e.code() == sqlite::errc::error);
      CHECK(contains(e.what(), "within a transaction"));
    }
    CHECK(outer.is_active());
    CHECK(in_transaction(db));
  }
}

TEST_CASE("transaction ended outside the guard", "[transaction]")
{
  sqlite::connection db(":memory:");
  db.execute("create table t(x)");

  // Stands in for SQLite rolling back on its own after SQLITE_FULL & co.
  sqlite::transaction tx(db);
  db.execute("insert into t values(1); rollback");

  SECTION("rollback succeeds")
  {
    std::error_code ec;
    tx.rollback(ec);
    CHECK_FALSE(ec);
    CHECK_FALSE(tx.is_active());
  }

  SECTION("commit fails and ends the guard")
  {
    std::error_code ec;
    tx.commit(ec);
    CHECK(ec == sqlite::errc::error);
    CHECK(contains(db.error_message(), "no transaction is active"));
    CHECK_FALSE(tx.is_active());
  }

  SECTION("destructor does not disturb a later transaction")
  {
    tx = sqlite::transaction(); // destroys the stale guard
    db.execute("begin; insert into t values(2)");
    CHECK(in_transaction(db));
    db.execute("commit");
    CHECK(count_rows(db) == 1);
  }
}

TEST_CASE("guards move", "[transaction]")
{
  sqlite::connection db(":memory:");
  db.execute("create table t(x)");

  sqlite::transaction a(db);
  db.execute("insert into t values(1)");

  sqlite::transaction b(std::move(a));
  CHECK_FALSE(a.is_active());
  CHECK(b.is_active());

  // The guard holds the native handle, so moving the connection is fine.
  sqlite::connection moved(std::move(db));
  b.commit();
  CHECK(count_rows(moved) == 1);
}

TEST_CASE("transaction modes lock as documented", "[transaction]")
{
  temp_database file;
  sqlite::connection a(file.path().c_str());
  sqlite::connection b(file.path().c_str());
  a.execute("create table t(x); insert into t values(1)");

  SECTION("deferred takes no lock until used")
  {
    sqlite::transaction tx(a);
    sqlite::transaction other(b, sqlite::transaction_mode::immediate);
    CHECK(other.is_active());
  }

  SECTION("immediate blocks other writers but not readers")
  {
    sqlite::transaction tx(a, sqlite::transaction_mode::immediate);

    std::error_code ec;
    sqlite::transaction other;
    other.begin(b, sqlite::transaction_mode::immediate, ec);
    CHECK(ec == sqlite::errc::busy);
    CHECK_FALSE(other.is_active());
    CHECK(count_rows(b) == 1);
  }

  SECTION("exclusive also blocks readers")
  {
    sqlite::transaction tx(a, sqlite::transaction_mode::exclusive);

    std::error_code ec;
    b.execute("select * from t", ec);
    CHECK(ec == sqlite::errc::busy);
  }
}

TEST_CASE("a busy commit keeps the transaction active", "[transaction]")
{
  temp_database file;
  sqlite::connection writer(file.path().c_str());
  sqlite::connection reader(file.path().c_str());
  writer.execute("create table t(x); insert into t values(1)");

  // A statement in the middle of reading holds a shared lock, so the writer
  // cannot get the exclusive lock it needs to commit.
  sqlite::statement read(reader, "select x from t");
  REQUIRE(read.step());

  sqlite::transaction tx(writer);
  writer.execute("insert into t values(2)");

  std::error_code ec;
  tx.commit(ec);
  CHECK(ec == sqlite::errc::busy);
  CHECK(tx.is_active());

  read.finalize();
  tx.commit();
  CHECK_FALSE(tx.is_active());
  CHECK(count_rows(reader) == 2);
}
