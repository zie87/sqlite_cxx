// Copyright (c) 2026 Tobias Zindl
//
// Distributed under the Boost Software License, Version 1.0.
// (See accompanying file LICENSE.txt or copy at https://www.boost.org/LICENSE_1_0.txt)
//
// SPDX-License-Identifier: BSL-1.0

#include <sqlite_cxx/transaction.hxx>

#include <utility>

namespace sqlite
{
  namespace
  {
    /// The BEGIN statement for mode.
    const char* begin_sql(transaction_mode mode) noexcept
    {
      switch (mode)
      {
        case transaction_mode::immediate:
          return "BEGIN IMMEDIATE";
        case transaction_mode::exclusive:
          return "BEGIN EXCLUSIVE";
        case transaction_mode::deferred:
          break;
      }
      return "BEGIN DEFERRED";
    }

    /// True if db has a transaction open (it is not in autocommit mode).
    bool in_transaction(sqlite3* db) noexcept
    {
      return 0 == sqlite3_get_autocommit(db);
    }

    /// Runs sql, which has no parameters or result rows.
    int exec(sqlite3* db, const char* sql) noexcept
    {
      return sqlite3_exec(db, sql, nullptr, nullptr, nullptr);
    }

    /// Result of an operation plus, for errors detected here rather than by
    /// SQLite, a message (sqlite3_errmsg does not describe them).
    struct result
    {
      int code = SQLITE_OK;
      const char* message = nullptr;
    };

    /// Throws sqlite::error with r's message, or else the message of db.
    [[noreturn]] void throw_error(result r, sqlite3* db)
    {
      throw error(r.code, r.message ? r.message : sqlite3_errmsg(db));
    }

    /// Sets ec from r; clears it on success.
    void assign(result r, std::error_code& ec) noexcept
    {
      if (SQLITE_OK == r.code)
        ec.clear();
      else
        ec = make_error_code(r.code);
    }

    /// The operations, sharing the state handling between both error styles.
    /// active is the guard's connection, nullptr while inactive.
    struct transaction_ops
    {
      static result begin(sqlite3*& active, connection& db, transaction_mode mode) noexcept
      {
        if (active) return {SQLITE_MISUSE, "transaction is already active"};
        if (!db.is_open()) return {SQLITE_MISUSE, "connection is not open"};

        int code = exec(db.native_handle(), begin_sql(mode));
        if (SQLITE_OK == code) active = db.native_handle();
        return {code};
      }

      static result commit(sqlite3*& active) noexcept
      {
        if (!active) return {SQLITE_MISUSE, "no transaction is active"};

        int code = exec(active, "COMMIT");
        // A failed COMMIT (e.g. SQLITE_BUSY) leaves the transaction open.
        if (SQLITE_OK == code || !in_transaction(active)) active = nullptr;
        return {code};
      }

      static result rollback(sqlite3*& active) noexcept
      {
        if (!active) return {SQLITE_MISUSE, "no transaction is active"};

        // Already rolled back by SQLite itself: nothing left to do.
        int code = in_transaction(active) ? exec(active, "ROLLBACK") : SQLITE_OK;
        if (SQLITE_OK == code || !in_transaction(active)) active = nullptr;
        return {code};
      }
    };
  } // namespace

  transaction::transaction(connection& db, transaction_mode mode)
  {
    begin(db, mode);
  }

  transaction::transaction(transaction&& other) noexcept : m_db(std::exchange(other.m_db, nullptr)) {}

  transaction& transaction::operator=(transaction&& other) noexcept
  {
    if (this != &other)
    {
      if (is_active()) transaction_ops::rollback(m_db);
      m_db = std::exchange(other.m_db, nullptr);
    }
    return *this;
  }

  transaction::~transaction()
  {
    if (is_active()) transaction_ops::rollback(m_db);
  }

  void transaction::begin(connection& db, transaction_mode mode)
  {
    result r = transaction_ops::begin(m_db, db, mode);
    if (SQLITE_OK != r.code) throw_error(r, db.native_handle());
  }

  void transaction::begin(connection& db, transaction_mode mode, std::error_code& ec) noexcept
  {
    assign(transaction_ops::begin(m_db, db, mode), ec);
  }

  void transaction::commit()
  {
    sqlite3* db = m_db;
    result r = transaction_ops::commit(m_db);
    if (SQLITE_OK != r.code) throw_error(r, db);
  }

  void transaction::commit(std::error_code& ec) noexcept
  {
    assign(transaction_ops::commit(m_db), ec);
  }

  void transaction::rollback()
  {
    sqlite3* db = m_db;
    result r = transaction_ops::rollback(m_db);
    if (SQLITE_OK != r.code) throw_error(r, db);
  }

  void transaction::rollback(std::error_code& ec) noexcept
  {
    assign(transaction_ops::rollback(m_db), ec);
  }
} // namespace sqlite
