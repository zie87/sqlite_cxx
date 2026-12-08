#include <sqlite_cxx/detail/wrapper.hxx>

#include <catch2/catch_test_macros.hpp>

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
  namespace wrapper_test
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

    TEST_CASE("handle free functions are found via ADL", "[wrapper]")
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
          z.detach();
        }
      }

      CHECK(fake::close_count == 2);
    }
  } // namespace wrapper_test
} // namespace sqlite
