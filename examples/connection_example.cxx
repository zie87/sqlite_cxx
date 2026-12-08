// Copyright (c) 2026 Tobias Zindl
//
// Distributed under the Boost Software License, Version 1.0.
// (See accompanying file LICENSE.txt or copy at https://www.boost.org/LICENSE_1_0.txt)
//
// SPDX-License-Identifier: BSL-1.0

/// @example connection_example.cxx
/// Usage of sqlite::connection: opening, running scripts, both error styles,
/// closing and ownership. Queries with parameters and results are in
/// statement_example.cxx.
#include <sqlite_cxx/connection.hxx>
#include <sqlite_cxx/statement.hxx>

#include <cstdio>

namespace
{
  // Throwing style: errors surface as sqlite::error with the detailed message.
  void throwing_style()
  {
    std::printf("-- throwing style\n");

    sqlite::connection db(":memory:"); // opens, or throws sqlite::error

    // execute runs a whole script and discards result rows.
    db.execute("create table users(name text, age int);"
               "insert into users values('ada', 36), ('alan', 41);");
    std::printf("users created\n");

    try
    {
      sqlite::connection missing("/nonexistent-dir/data.db", sqlite::open_flags::readonly);
    }
    catch (const sqlite::error& e)
    {
      // what(): detailed message; code(): result code, comparable against sqlite::errc.
      std::printf("open failed: %s (cantopen: %d)\n", e.what(), e.code() == sqlite::errc::cantopen);
    }

    db.close(); // throws if statements are still unfinalized
  } // a still-open connection would be closed here by the destructor

  // error_code style: no exceptions, every call reports through ec.
  void error_code_style()
  {
    std::printf("-- error_code style\n");

    std::error_code ec;
    sqlite::connection db;
    db.open("/nonexistent-dir/data.db", sqlite::open_flags::readwrite, ec);
    if (ec)
    {
      // Only the generic text: the failed connection is already closed.
      std::printf("open failed: %s [%s:%d]\n", ec.message().c_str(), ec.category().name(), ec.value());
    }

    db.open(":memory:", sqlite::connection::default_flags, ec);
    if (ec) return;

    // The detailed message of a failed call is available from the connection.
    db.execute("select * from missing", ec);
    if (ec) std::printf("query failed: %s (%s)\n", ec.message().c_str(), db.error_message());

    db.close(ec);
  }

  // close() reports SQLITE_BUSY while statements are open; the destructor does not.
  void closing_with_open_statements()
  {
    std::printf("-- closing with open statements\n");

    sqlite::connection db(":memory:");
    sqlite::statement stmt(db, "select 1");

    std::error_code ec;
    db.close(ec);
    if (ec == sqlite::errc::busy) std::printf("close: %s, still open: %d\n", db.error_message(), db.is_open());

    stmt.finalize();
    db.close(ec);
    std::printf("close after finalize: %s, still open: %d\n", ec ? ec.message().c_str() : "ok", db.is_open());
  }

  // Ownership: connections move like unique_ptr and interoperate with raw handles.
  void ownership()
  {
    std::printf("-- ownership\n");

    sqlite::connection a(":memory:");
    sqlite::connection b = std::move(a); // a is closed now, b owns the connection
    std::printf("a open: %d, b open: %d\n", a.is_open(), b.is_open());

    sqlite3* raw = b.release();      // hand the connection to C code...
    sqlite::connection adopted(raw); // ...and take ownership back
    std::printf("adopted open: %d\n", adopted.is_open());
  }
} // namespace

int main()
{
  try
  {
    throwing_style();
    error_code_style();
    closing_with_open_statements();
    ownership();
  }
  catch (const sqlite::error& e)
  {
    std::printf("unexpected: %s\n", e.what());
    return 1;
  }
}
