// Copyright (c) 2018-2026 Tobias Zindl
//
// Distributed under the Boost Software License, Version 1.0.
// (See accompanying file LICENSE.txt or copy at https://www.boost.org/LICENSE_1_0.txt)
//
// SPDX-License-Identifier: BSL-1.0

/// @file
/// @brief Unique ownership of native SQLite handles (sqlite::detail::handle).

#ifndef SQLITE_CXX_DETAIL_HANDLE_HXX
#define SQLITE_CXX_DETAIL_HANDLE_HXX

#include <utility>

namespace sqlite
{
  /// @brief Implementation details; not part of the stable API.
  namespace detail
  {
    /// @brief Base for the traits that tell handle how to manage a native type.
    ///
    /// Derived traits must provide
    /// @code
    /// static void close(type value) noexcept;
    /// @endcode
    /// It is called from the destructor and from handle::reset(), so it must
    /// not be able to fail or leak (e.g. `sqlite3_close_v2`,
    /// `sqlite3_finalize`). Owners that need a close that can fail
    /// (`sqlite3_close` returning `SQLITE_BUSY`) call the C function on
    /// handle::get() and handle::release() on success.
    ///
    /// @tparam T The native handle type, a pointer such as `sqlite3*`.
    template <typename T>
    struct handle_traits
    {
      /// @brief The native handle type.
      using type = T;

      /// @brief The value of an empty handle.
      static type invalid() noexcept { return nullptr; }
    };

    /// @brief Unique ownership of a native SQLite handle, like `std::unique_ptr`.
    ///
    /// It never acquires a handle itself: the owner calls the C function
    /// (`sqlite3_open_v2`, `sqlite3_prepare_v2`, ...) into a raw variable and
    /// passes the result in.
    ///
    /// @tparam traits Derived from handle_traits; provides `invalid()` and `close()`.
    template <typename traits>
    class handle
    {
    public:
      /// @brief The native handle type.
      using type = decltype(traits::invalid());

      handle(const handle&) = delete;
      handle& operator=(const handle&) = delete;

      /// @brief Takes ownership of @p value.
      /// @param value A native handle, or `traits::invalid()` for an empty handle.
      explicit handle(type value = traits::invalid()) noexcept : m_value(value) {}

      /// @brief Closes the owned handle, if any, with `traits::close`.
      ~handle() noexcept { close(); }

      /// @brief Takes ownership from @p other, which becomes empty.
      /// @param other The handle to move from.
      handle(handle&& other) noexcept : m_value(other.release()) {}

      /// @brief Closes the owned handle and takes ownership from @p other, which becomes empty.
      /// @param other The handle to move from.
      /// @return `*this`.
      handle& operator=(handle&& other) noexcept
      {
        if (this != &other) reset(other.release());
        return *this;
      }

      /// @brief Whether a handle is owned.
      explicit operator bool() const noexcept { return m_value != traits::invalid(); }

      /// @brief The owned native handle, or `traits::invalid()`; ownership is kept.
      type get() const noexcept { return m_value; }

      /// @brief Gives up ownership without closing.
      /// @return The previously owned handle; the caller must close it.
      type release() noexcept
      {
        type value = m_value;
        m_value = traits::invalid();
        return value;
      }

      /// @brief Closes the owned handle and takes ownership of @p value.
      ///
      /// Nothing happens if @p value is the handle already owned.
      /// @param value The new native handle, or `traits::invalid()` to just close.
      /// @return Whether a handle is owned afterwards.
      bool reset(type value = traits::invalid()) noexcept
      {
        if (m_value != value)
        {
          close();
          m_value = value;
        }
        return static_cast<bool>(*this);
      }

      /// @brief Exchanges the owned handles of `*this` and @p other.
      /// @param other The handle to swap with.
      void swap(handle<traits>& other) noexcept { std::swap(m_value, other.m_value); }

    private:
      void close() noexcept
      {
        if (*this) traits::close(m_value);
      }
      type m_value;
    };

    /// @brief Exchanges the owned handles of @p left and @p right.
    /// @param left,right The handles to swap.
    /// @relates handle
    template <typename traits>
    void swap(handle<traits>& left, handle<traits>& right) noexcept
    {
      left.swap(right);
    }

    /// @brief Whether @p left and @p right own the same native handle.
    /// @param left,right The handles to compare.
    /// @relates handle
    template <typename traits>
    bool operator==(const handle<traits>& left, const handle<traits>& right) noexcept
    {
      return left.get() == right.get();
    }

    /// @brief Whether @p left and @p right own different native handles.
    /// @param left,right The handles to compare.
    /// @relates handle
    template <typename traits>
    bool operator!=(const handle<traits>& left, const handle<traits>& right) noexcept
    {
      return !(left == right);
    }
  } // namespace detail
} // namespace sqlite

#endif /*SQLITE_CXX_DETAIL_HANDLE_HXX*/
