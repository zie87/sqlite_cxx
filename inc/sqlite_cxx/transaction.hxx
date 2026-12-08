// Copyright (c) 2026 Tobias Zindl
//
// Distributed under the Boost Software License, Version 1.0.
// (See accompanying file LICENSE.txt or copy at https://www.boost.org/LICENSE_1_0.txt)
//
// SPDX-License-Identifier: BSL-1.0

/// @file
/// @brief RAII transaction guard (sqlite::transaction).

#ifndef SQLITE_CXX_TRANSACTION_HXX
#define SQLITE_CXX_TRANSACTION_HXX

#include <sqlite_cxx/connection.hxx>
#include <sqlite_cxx/error.hxx>

#include <sqlite3.h>

#include <system_error>

namespace sqlite
{
  /// @brief How `BEGIN` acquires locks; see https://sqlite.org/lang_transaction.html.
  enum class transaction_mode
  {
    deferred,  ///< `BEGIN DEFERRED`: locks on the first read or write.
    immediate, ///< `BEGIN IMMEDIATE`: takes the write lock now; other writers get `SQLITE_BUSY`.
    exclusive, ///< `BEGIN EXCLUSIVE`: like transaction_mode::immediate; in rollback-journal mode also blocks readers.
  };

  /// @brief RAII transaction guard.
  ///
  /// Begins a transaction and rolls it back on destruction unless it was
  /// committed, so an exception or early return discards the changes.
  ///
  /// @code
  /// sqlite::transaction tx(db);
  /// // ... statements on db ...
  /// tx.commit();
  /// @endcode
  ///
  /// The guard refers to the connection's native handle, so it may outlive
  /// moves of the connection, but not the connection itself. Transactions do
  /// not nest: a second guard on the same connection fails to begin.
  /// Guards are movable, not copyable.
  /// @see transaction_example.cxx
  class transaction
  {
  public:
    /// @brief Constructs an inactive guard; call begin() to start a transaction.
    transaction() noexcept = default;

    /// @brief Begins a transaction; see begin().
    /// @param db The connection to run the transaction on.
    /// @param mode How `BEGIN` acquires locks.
    /// @throws sqlite::error if beginning fails.
    explicit transaction(connection& db, transaction_mode mode = transaction_mode::deferred);

    transaction(const transaction&) = delete;
    transaction& operator=(const transaction&) = delete;

    /// @brief Takes over the transaction of @p other, which becomes inactive.
    /// @param other The guard to move from.
    transaction(transaction&& other) noexcept;

    /// @brief Rolls back the own transaction, if active, and takes over the one of @p other, which becomes inactive.
    /// @param other The guard to move from.
    /// @return `*this`.
    transaction& operator=(transaction&& other) noexcept;

    /// @brief Rolls back if still active; errors are ignored.
    ~transaction();

    /// @brief Begins a transaction with `BEGIN`.
    /// @param db The connection to run the transaction on.
    /// @param mode How `BEGIN` acquires locks.
    /// @throws sqlite::error with errc::misuse if this guard is already active
    ///   or @p db is closed, or with SQLite's result code and message if
    ///   `BEGIN` fails (e.g. a transaction is already open on @p db).
    void begin(connection& db, transaction_mode mode = transaction_mode::deferred);

    /// @brief Begins a transaction with `BEGIN`, reporting errors through @p ec.
    /// @param db The connection to run the transaction on.
    /// @param mode How `BEGIN` acquires locks.
    /// @param[out] ec Cleared on success; errc::misuse if this guard is
    ///   already active or @p db is closed, otherwise SQLite's result code.
    /// @see begin(connection&, transaction_mode)
    void begin(connection& db, transaction_mode mode, std::error_code& ec) noexcept;

    /// @brief Commits the transaction with `COMMIT`; the guard becomes inactive.
    ///
    /// If `COMMIT` fails with errc::busy (other connections still reading),
    /// the transaction stays active: retry the commit or roll back. If SQLite
    /// already rolled the transaction back on its own (after errors such as
    /// `SQLITE_FULL`), commit fails and the guard becomes inactive.
    /// @throws sqlite::error with errc::misuse if the guard is not active, or
    ///   with SQLite's result code and message if `COMMIT` fails.
    void commit();

    /// @brief Commits the transaction with `COMMIT`, reporting errors through @p ec.
    /// @param[out] ec Cleared on success; errc::misuse if the guard is not
    ///   active, otherwise SQLite's result code.
    /// @see commit()
    void commit(std::error_code& ec) noexcept;

    /// @brief Rolls the transaction back with `ROLLBACK`; the guard becomes inactive.
    ///
    /// Succeeds if SQLite already rolled the transaction back on its own.
    /// @throws sqlite::error with errc::misuse if the guard is not active, or
    ///   with SQLite's result code and message if `ROLLBACK` fails.
    void rollback();

    /// @brief Rolls the transaction back with `ROLLBACK`, reporting errors through @p ec.
    /// @param[out] ec Cleared on success; errc::misuse if the guard is not
    ///   active, otherwise SQLite's result code.
    /// @see rollback()
    void rollback(std::error_code& ec) noexcept;

    /// @brief Whether a transaction is active: from a successful begin() until commit() or rollback() ends it.
    bool is_active() const noexcept { return nullptr != m_db; }

  private:
    sqlite3* m_db = nullptr;
  };
} // namespace sqlite

#endif /*SQLITE_CXX_TRANSACTION_HXX*/
