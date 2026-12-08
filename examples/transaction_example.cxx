// Copyright (c) 2026 Tobias Zindl
//
// Distributed under the Boost Software License, Version 1.0.
// (See accompanying file LICENSE.txt or copy at https://www.boost.org/LICENSE_1_0.txt)
//
// SPDX-License-Identifier: BSL-1.0

/// @example transaction_example.cxx
/// Usage of sqlite::transaction, the RAII transaction guard.
#include <sqlite_cxx/connection.hxx>
#include <sqlite_cxx/statement.hxx>
#include <sqlite_cxx/transaction.hxx>

#include <cstdio>
#include <stdexcept>

namespace
{
  void print_balances(sqlite::connection& db)
  {
    sqlite::statement select(db, "select name, balance from accounts order by name");
    for (const sqlite::row& row : select)
      std::printf("  %s: %d\n", row.column<const char*>(0), row.column<int>(1));
  }

  // Moves money between two accounts: both updates happen, or neither.
  void transfer(sqlite::connection& db, const char* from, const char* to, int amount)
  {
    sqlite::transaction tx(db, sqlite::transaction_mode::immediate); // take the write lock up front

    sqlite::statement update(db, "update accounts set balance = balance + ?1 where name = ?2");
    update.bind(1, -amount);
    update.bind(2, from);
    update.step(); // throws if the check constraint (balance >= 0) fails

    update.reset();
    update.bind(1, amount);
    update.bind(2, to);
    update.step();

    tx.commit();
  } // without commit, e.g. after an exception, the destructor rolls back

  void throwing_style(sqlite::connection& db)
  {
    std::printf("-- transfer 30 from ada to alan\n");
    transfer(db, "ada", "alan", 30);
    print_balances(db);

    std::printf("-- transfer 500 from ada to alan (overdraws, rolled back)\n");
    try
    {
      transfer(db, "ada", "alan", 500);
    }
    catch (const sqlite::error& e)
    {
      std::printf("failed: %s\n", e.what());
    }
    print_balances(db);
  }

  void any_exception_rolls_back(sqlite::connection& db)
  {
    std::printf("-- an unrelated exception also rolls back\n");
    try
    {
      sqlite::transaction tx(db);
      db.execute("update accounts set balance = 0");
      throw std::runtime_error("validation failed");
    }
    catch (const std::runtime_error& e)
    {
      std::printf("failed: %s\n", e.what());
    }
    print_balances(db);
  }

  void error_code_style(sqlite::connection& db)
  {
    std::printf("-- error_code style\n");

    std::error_code ec;
    sqlite::transaction tx;
    tx.begin(db, sqlite::transaction_mode::deferred, ec);
    if (ec) return;

    db.execute("update accounts set balance = balance + 1", ec);
    if (ec)
    {
      tx.rollback(ec);
      return;
    }

    // A commit can fail with errc::busy while other connections are reading;
    // the transaction then stays active, so retry or roll back.
    tx.commit(ec);
    if (ec == sqlite::errc::busy && tx.is_active()) tx.rollback(ec);
    std::printf("commit: %s\n", ec ? ec.message().c_str() : "ok");
    print_balances(db);
  }
} // namespace

int main()
{
  try
  {
    sqlite::connection db(":memory:");
    db.execute("create table accounts(name text primary key, balance int check (balance >= 0));"
               "insert into accounts values('ada', 100), ('alan', 50);");

    throwing_style(db);
    any_exception_rolls_back(db);
    error_code_style(db);
  }
  catch (const sqlite::error& e)
  {
    std::printf("unexpected: %s\n", e.what());
    return 1;
  }
}
