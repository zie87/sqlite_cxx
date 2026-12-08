// Copyright (c) 2026 Tobias Zindl
//
// Distributed under the Boost Software License, Version 1.0.
// (See accompanying file LICENSE.txt or copy at https://www.boost.org/LICENSE_1_0.txt)
//
// SPDX-License-Identifier: BSL-1.0

#include <sqlite_cxx/detail/handle.hxx>

#include <catch2/catch_test_macros.hpp>

#include <utility>

namespace fake
{
  // Traits deliberately live in their own namespace (neither global nor sqlite)
  // so lookup cannot find the handle's free functions through the traits type.
  int close_count = 0;

  struct traits : sqlite::detail::handle_traits<int*>
  {
    static void close(type) noexcept { ++close_count; }
  };

  using handle = sqlite::detail::handle<traits>;
} // namespace fake

namespace sqlite
{
  namespace handle_test
  {
    // Decoys: an unqualified call from this namespace finds these first, which
    // hides any swap/operator== declared in an enclosing (e.g. global) namespace.
    // The handle overloads must therefore be found via ADL in sqlite::detail.
    struct decoy
    {
    };
    bool operator==(decoy, decoy);
    bool operator!=(decoy, decoy);
    void swap(decoy&, decoy&);

    TEST_CASE("handle free functions are found via ADL", "[handle]")
    {
      fake::close_count = 0;
      int a = 0;
      int b = 0;

      {
        fake::handle x(&a);
        fake::handle y(&b);

        SECTION("swap exchanges the held values")
        {
          swap(x, y);
          CHECK(x.get() == &b);
          CHECK(y.get() == &a);
          CHECK(fake::close_count == 0);
        }

        SECTION("equality compares the held values")
        {
          fake::handle z(&a);
          CHECK(x == z);
          CHECK_FALSE(x != z);
          CHECK(x != y);
          CHECK_FALSE(x == y);
          z.release();
        }
      }

      CHECK(fake::close_count == 2);
    }

    TEST_CASE("handle owns exactly one value", "[handle]")
    {
      fake::close_count = 0;
      int a = 0;
      int b = 0;

      SECTION("default constructed handle is empty and closes nothing")
      {
        {
          fake::handle x;
          CHECK_FALSE(x);
          CHECK(x.get() == nullptr);
        }
        CHECK(fake::close_count == 0);
      }

      SECTION("destructor closes the held value")
      {
        {
          fake::handle x(&a);
          CHECK(x);
        }
        CHECK(fake::close_count == 1);
      }

      SECTION("release gives up ownership without closing")
      {
        {
          fake::handle x(&a);
          CHECK(x.release() == &a);
          CHECK_FALSE(x);
        }
        CHECK(fake::close_count == 0);
      }

      SECTION("reset closes the old value and takes the new one")
      {
        fake::handle x(&a);
        CHECK(x.reset(&b));
        CHECK(fake::close_count == 1);
        CHECK(x.get() == &b);

        CHECK_FALSE(x.reset());
        CHECK(fake::close_count == 2);
      }

      SECTION("reset with the held value does not close it")
      {
        fake::handle x(&a);
        CHECK(x.reset(&a));
        CHECK(fake::close_count == 0);
        x.release();
      }

      SECTION("move transfers ownership")
      {
        {
          fake::handle x(&a);
          fake::handle y(std::move(x));
          CHECK_FALSE(x);
          CHECK(y.get() == &a);

          fake::handle z(&b);
          z = std::move(y);
          CHECK(fake::close_count == 1); // z's old value
          CHECK(z.get() == &a);
        }
        CHECK(fake::close_count == 2);
      }
    }
  } // namespace handle_test
} // namespace sqlite
