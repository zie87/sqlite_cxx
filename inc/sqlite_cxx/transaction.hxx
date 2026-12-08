// Copyright (c) 2026 Tobias Zindl
//
// Distributed under the Boost Software License, Version 1.0.
// (See accompanying file LICENSE.txt or copy at https://www.boost.org/LICENSE_1_0.txt)
//
// SPDX-License-Identifier: BSL-1.0

#ifndef SQLITE_CXX_TRANSACTION_HXX
#define SQLITE_CXX_TRANSACTION_HXX

#include <sqlite_cxx/connection.hxx>
#include <sqlite_cxx/error.hxx>

#include <sqlite3.h>

#include <system_error>

namespace sqlite
{
  // How BEGIN acquires locks; see https://sqlite.org/lang_transaction.html.
  enum class transaction_mode
  {
    deferred,  // locks on first read or write
    immediate, // takes the write lock now; other writers get SQLITE_BUSY
    exclusive, // like immediate; in rollback-journal mode also blocks readers
  };

  // RAII transaction guard: begins a transaction and rolls it back on
  // destruction unless it was committed, so an exception or early return
  // discards the changes.
  //
  //   sqlite::transaction tx(db);
  //   ... statements on db ...
  //   tx.commit();
  //
  // The guard refers to the connection's native handle, so it may outlive
  // moves of the connection, but not the connection itself. Transactions do
  // not nest: a second guard on the same connection fails to begin.
  class transaction
  {
  public:
    // Inactive guard; call begin to start a transaction.
    transaction() noexcept = default;

    // Begins a transaction; throws sqlite::error on failure.
    explicit transaction(connection& db, transaction_mode mode = transaction_mode::deferred);

    transaction(const transaction&) = delete;
    transaction& operator=(const transaction&) = delete;

    transaction(transaction&& other) noexcept;
    transaction& operator=(transaction&& other) noexcept;

    // Rolls back if still active; errors are ignored.
    ~transaction();

    // Fails with errc::misuse if this guard is already active or db is closed.
    void begin(connection& db, transaction_mode mode = transaction_mode::deferred);
    void begin(connection& db, transaction_mode mode, std::error_code& ec) noexcept;

    // Fails with errc::misuse if the guard is not active. If COMMIT fails
    // with errc::busy (other connections still reading) the transaction stays
    // active: retry the commit or roll back. If SQLite already rolled the
    // transaction back on its own (after errors such as SQLITE_FULL), commit
    // fails and the guard becomes inactive.
    void commit();
    void commit(std::error_code& ec) noexcept;

    // Fails with errc::misuse if the guard is not active. Succeeds if SQLite
    // already rolled the transaction back on its own.
    void rollback();
    void rollback(std::error_code& ec) noexcept;

    // True from a successful begin until commit or rollback ends it.
    bool is_active() const noexcept { return nullptr != m_db; }

  private:
    sqlite3* m_db = nullptr;
  };
} // namespace sqlite

#endif /*SQLITE_CXX_TRANSACTION_HXX*/
