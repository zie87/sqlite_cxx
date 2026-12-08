// Copyright (c) 2018-2026 Tobias Zindl
//
// Distributed under the Boost Software License, Version 1.0.
// (See accompanying file LICENSE.txt or copy at https://www.boost.org/LICENSE_1_0.txt)
//
// SPDX-License-Identifier: BSL-1.0

#ifndef SQLITE_CXX_DETAIL_HANDLE_HXX
#define SQLITE_CXX_DETAIL_HANDLE_HXX

#include <utility>

namespace sqlite
{
  namespace detail
  {
    template <typename T>
    struct handle_traits
    {
      using type = T;
      static type invalid() noexcept { return nullptr; }

      // Derived traits must provide:
      //   static void close(type value) noexcept;
      // It is called from the destructor and from reset(), so it must not be
      // able to fail or leak (e.g. sqlite3_close_v2, sqlite3_finalize).
      // Owners that need a close that can fail (sqlite3_close returning
      // SQLITE_BUSY) call the C function on get() and release() on success.
    };

    // Unique ownership of a native SQLite handle. It never acquires a handle
    // itself: the owner calls the C function (sqlite3_open_v2,
    // sqlite3_prepare_v2, ...) into a raw variable and passes the result in.
    template <typename traits>
    class handle
    {
    public:
      using type = decltype(traits::invalid());

      handle(const handle&) = delete;
      handle& operator=(const handle&) = delete;

      explicit handle(type value = traits::invalid()) noexcept : m_value(value) {}
      ~handle() noexcept { close(); }

      handle(handle&& other) noexcept : m_value(other.release()) {}
      handle& operator=(handle&& other) noexcept
      {
        if (this != &other) reset(other.release());
        return *this;
      }

      explicit operator bool() const noexcept { return m_value != traits::invalid(); }

      type get() const noexcept { return m_value; }

      type release() noexcept
      {
        type value = m_value;
        m_value = traits::invalid();
        return value;
      }

      bool reset(type value = traits::invalid()) noexcept
      {
        if (m_value != value)
        {
          close();
          m_value = value;
        }
        return static_cast<bool>(*this);
      }

      void swap(handle<traits>& other) noexcept { std::swap(m_value, other.m_value); }

    private:
      void close() noexcept
      {
        if (*this) traits::close(m_value);
      }
      type m_value;
    };

    template <typename traits>
    void swap(handle<traits>& left, handle<traits>& right) noexcept
    {
      left.swap(right);
    }

    template <typename traits>
    bool operator==(const handle<traits>& left, const handle<traits>& right) noexcept
    {
      return left.get() == right.get();
    }

    template <typename traits>
    bool operator!=(const handle<traits>& left, const handle<traits>& right) noexcept
    {
      return !(left == right);
    }
  } // namespace detail
} // namespace sqlite

#endif /*SQLITE_CXX_DETAIL_HANDLE_HXX*/
