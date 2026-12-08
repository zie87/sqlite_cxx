// Copyright (c) 2026 Tobias Zindl
//
// Distributed under the Boost Software License, Version 1.0.
// (See accompanying file LICENSE.txt or copy at https://www.boost.org/LICENSE_1_0.txt)
//
// SPDX-License-Identifier: BSL-1.0

#include <sqlite_cxx/statement.hxx>

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <iterator>
#include <string>
#include <system_error>
#include <type_traits>
#include <vector>

#if __has_include(<version>)
#include <version>
#endif
#ifdef __cpp_lib_ranges
#include <ranges>
#endif

static_assert(std::is_same_v<std::iterator_traits<sqlite::row_iterator>::iterator_category, std::input_iterator_tag>);
#ifdef __cpp_lib_ranges
static_assert(std::input_iterator<sqlite::row_iterator>);
static_assert(std::ranges::input_range<sqlite::statement>);
#endif

namespace
{
  sqlite::connection numbers(int count)
  {
    sqlite::connection db(":memory:");
    db.execute("create table t(x integer, name text)");
    sqlite::statement insert(db, "insert into t values(?, ?)");
    for (int i = 1; i <= count; ++i)
    {
      insert.bind(1, i);
      insert.bind(2, "n" + std::to_string(i));
      insert.step();
      insert.reset();
    }
    return db;
  }
} // namespace

TEST_CASE("range-for visits every row", "[statement][range]")
{
  sqlite::connection db = numbers(3);
  sqlite::statement select(db, "select x, name from t order by x");

  std::vector<std::string> seen;
  for (const sqlite::row& row : select)
  {
    CHECK(row.column_count() == 2);
    CHECK(std::string(row.column_name(0)) == "x");
    CHECK(row.column_type(0) == sqlite::datatype::integer);
    seen.push_back(std::to_string(row.column<int>(0)) + row.column<std::string>(1));
  }
  CHECK(seen == std::vector<std::string>{"1n1", "2n2", "3n3"});
}

TEST_CASE("an empty result has no rows", "[statement][range]")
{
  sqlite::connection db = numbers(0);
  sqlite::statement select(db, "select x from t");

  CHECK(select.begin() == select.end());
  int rows = 0;
  for (const sqlite::row& row : select)
    rows += row.column<int>(0) * 0 + 1;
  CHECK(rows == 0);
}

TEST_CASE("each loop runs the query from the start with the current bindings", "[statement][range]")
{
  sqlite::connection db = numbers(5);
  sqlite::statement select(db, "select x from t where x > :min order by x");
  select.bind(":min", 3);

  auto collect = [&] {
    std::vector<int> values;
    for (const sqlite::row& row : select)
      values.push_back(row.column<int>(0));
    return values;
  };

  CHECK(collect() == std::vector<int>{4, 5});
  CHECK(collect() == std::vector<int>{4, 5}); // bindings kept

  select.bind(":min", 1);
  CHECK(collect() == std::vector<int>{2, 3, 4, 5});

  SECTION("also after a loop that stopped early")
  {
    for (const sqlite::row& row : select)
      if (row.column<int>(0) == 3) break;
    CHECK(collect() == std::vector<int>{2, 3, 4, 5});

    // Leaving early keeps the statement running: reset before rebinding.
    for (const sqlite::row& row : select)
      if (row.column<int>(0) == 3) break;
    std::error_code ec;
    select.bind(":min", 4, ec);
    CHECK(ec == sqlite::errc::misuse);
    select.reset();
    select.bind(":min", 4);
    CHECK(collect() == std::vector<int>{5});
  }

  SECTION("also after manual steps")
  {
    REQUIRE(select.step());
    CHECK(collect() == std::vector<int>{2, 3, 4, 5});
  }
}

TEST_CASE("iterator operations", "[statement][range]")
{
  sqlite::connection db = numbers(3);
  sqlite::statement select(db, "select x from t order by x");

  sqlite::row_iterator it = select.begin();
  REQUIRE(it != select.end());
  CHECK(it->column<int>(0) == 1);
  CHECK((*it).column<int>(0) == 1);

  it++;
  CHECK(it->column<int>(0) == 2);

  sqlite::row_iterator copy = it; // copies share the statement's position
  ++it;
  CHECK(copy->column<int>(0) == 3);

  ++it;
  CHECK(it == select.end());
  CHECK(it == sqlite::row_iterator());
}

TEST_CASE("standard algorithms work on the rows", "[statement][range]")
{
  sqlite::connection db = numbers(4);
  sqlite::statement select(db, "select x from t order by x");

  auto is_even = [](const sqlite::row& row) { return row.column<int>(0) % 2 == 0; };
  CHECK(std::count_if(select.begin(), select.end(), is_even) == 2);

  auto it = std::find_if(select.begin(), select.end(), is_even);
  REQUIRE(it != select.end());
  CHECK(it->column<int>(0) == 2);

  std::vector<int> values;
  std::transform(select.begin(), select.end(), std::back_inserter(values), [](const sqlite::row& row) { return row.column<int>(0); });
  CHECK(values == std::vector<int>{1, 2, 3, 4});

#ifdef __cpp_lib_ranges
  CHECK(std::ranges::count_if(select, is_even) == 2);
#endif
}

TEST_CASE("errors during iteration throw", "[statement][range]")
{
  sqlite::connection db = numbers(3);

  SECTION("in the middle of the rows")
  {
    // json() fails on the second row only. The error must depend on the row
    // (constant expressions are evaluated before the first row) and there is
    // no ORDER BY (the sorter would evaluate all rows before the first one).
    sqlite::statement select(db, "select json(case when x = 2 then 'malformed' else x end) from t");
    std::vector<int> values;
    try
    {
      for (const sqlite::row& row : select)
        values.push_back(row.column<int>(0));
      FAIL("expected sqlite::error");
    }
    catch (const sqlite::error& e)
    {
      CHECK(e.code() == sqlite::errc::error);
      CHECK(std::string(e.what()).find("malformed JSON") != std::string::npos);
    }
    CHECK(values == std::vector<int>{1});
  }

  SECTION("unprepared statement")
  {
    sqlite::statement stmt;
    try
    {
      stmt.begin();
      FAIL("expected sqlite::error");
    }
    catch (const sqlite::error& e)
    {
      CHECK(e.code() == sqlite::errc::misuse);
    }
  }
}
