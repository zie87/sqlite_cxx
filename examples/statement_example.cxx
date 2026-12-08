// Copyright (c) 2026 Tobias Zindl
//
// Distributed under the Boost Software License, Version 1.0.
// (See accompanying file LICENSE.txt or copy at https://www.boost.org/LICENSE_1_0.txt)
//
// SPDX-License-Identifier: BSL-1.0

/// @example statement_example.cxx
/// Usage of sqlite::statement: prepare, bind, step and read columns, with
/// step() loops and range-for.
#include <sqlite_cxx/connection.hxx>
#include <sqlite_cxx/statement.hxx>
#include <sqlite_cxx/transaction.hxx>

#include <cstdio>
#include <optional>
#include <string>
#include <string_view>

namespace
{
  struct user
  {
    std::string name;
    int age;
    std::optional<std::string> email;
  };

  void hello_world(sqlite::connection& db)
  {
    std::printf("-- hello world\n");

    sqlite::statement query(db, "select 'Hello world!'");
    while (query.step()) // true: a row is available; false: done; throws on error
      std::printf("%s\n", query.column<const char*>(0));
  }

  void insert_rows(sqlite::connection& db)
  {
    std::printf("-- insert with a reused statement\n");

    const user users[] = {{"ada", 36, "ada@example.com"}, {"alan", 41, std::nullopt}, {"grace", 85, std::nullopt}};

    sqlite::transaction tx(db); // rolled back if anything below throws
    sqlite::statement insert(db, "insert into users(name, age, email) values(?, ?, ?)");
    for (const user& u : users)
    {
      insert.bind(1, u.name);
      insert.bind(2, u.age);
      insert.bind(3, u.email); // empty optional binds NULL
      insert.step();
      insert.reset(); // rewind for the next row; bindings are kept until rebound
    }
    tx.commit();
    std::printf("inserted %zu users\n", sizeof(users) / sizeof(users[0]));
  }

  void select_rows(sqlite::connection& db)
  {
    std::printf("-- select with a named parameter, older than 40\n");

    sqlite::statement select(db, "select name, age, email from users where age > :min_age order by age");
    select.bind(":min_age", 40);

    // Range-for: each loop runs the query from the start. A row is a view
    // of the current result row.
    for (const sqlite::row& row : select)
    {
      // string_view points into SQLite's buffer: valid until the next row.
      std::string_view name = row.column<std::string_view>(0);
      int age = row.column<int>(1);
      std::optional<std::string> email = row.column<std::optional<std::string>>(2);

      std::printf("%.*s (%d): %s\n", static_cast<int>(name.size()), name.data(), age, email ? email->c_str() : "no email");
    }

    // After a complete loop the statement is reset: bind and run it again.
    std::printf("-- same statement, older than 80\n");
    select.bind(":min_age", 80);
    for (const sqlite::row& row : select)
      std::printf("%s\n", row.column<const char*>(0));
  }

  void column_metadata(sqlite::connection& db)
  {
    std::printf("-- column names and types\n");

    sqlite::statement select(db, "select name, age, email, 1.5 as ratio from users limit 1");
    if (!select.step()) return;

    const char* type_names[] = {"", "integer", "real", "text", "blob", "null"};
    for (int i = 0; i < select.column_count(); ++i)
      std::printf("%s: %s\n", select.column_name(i), type_names[static_cast<int>(select.column_type(i))]);
  }

  void error_code_style(sqlite::connection& db)
  {
    std::printf("-- error_code style\n");

    std::error_code ec;
    sqlite::statement stmt;

    stmt.prepare(db, "select * from missing", ec);
    if (ec) std::printf("prepare: %s (%s)\n", ec.message().c_str(), db.error_message());

    stmt.prepare(db, "insert into users(name, age) values(?, ?)", ec);
    stmt.bind(3, "too many", ec);
    if (ec == sqlite::errc::range) std::printf("bind: %s\n", ec.message().c_str());

    stmt.bind(1, "ada", ec);
    stmt.bind(2, 36, ec);
    stmt.step(ec); // name is unique
    if (ec == sqlite::errc::constraint) std::printf("step: %s (%s)\n", ec.message().c_str(), db.error_message());
  }

  void throwing_style(sqlite::connection& db)
  {
    std::printf("-- throwing style\n");

    try
    {
      sqlite::statement stmt(db, "select 1; select 2"); // one statement only; use execute for scripts
    }
    catch (const sqlite::error& e)
    {
      std::printf("prepare: %s\n", e.what());
    }
  }
} // namespace

int main()
{
  try
  {
    sqlite::connection db(":memory:");
    db.execute("create table users(name text unique, age int, email text)");

    hello_world(db);
    insert_rows(db);
    select_rows(db);
    column_metadata(db);
    error_code_style(db);
    throwing_style(db);
  }
  catch (const sqlite::error& e)
  {
    std::printf("unexpected: %s\n", e.what());
    return 1;
  }
}
