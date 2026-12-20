# Coroutine for `LazyList`.

- https://en.cppreference.com/w/cpp/language/coroutines
- Rewrite `LazyList` operators using coroutine as much as possible.
  - `IEnumerator`'s `Clone` and `Reset` are no longer needed, `VlppReflection` and `VlppRegex` will be very limited affected.
  - Release `Vlpp` to all downstream repos except `Release`, make sure their unit test is running.
- `LazyList` operators test container types (dynamic_cast on self's enumerable and arguments) and perform different solution to improve performance.
  - Including `Array`, `List`, `SortedList`, `Dictionary`, `Group`.
  - Only cast if knowing the source is random accessible or ordered would help.
- Allow `std::move` between `Array`, `List` and `SortedList`.

The basic file organization would be
```C++
namespace vl::collections
{
    // define LazyList
}

namespace whatever
{
    // make LazyList supports coroutine
}

namespace vl::collections
{
    // Implement LazyList's member functions based on coroutine
}
```

Basic thoughts:
- Functions like `Any` and `All` should have short circiut.
- `Clone` and `Reset` are invented for performance purpose. If removing them cause any LazyList's function's performance getting worse, put them in review comments.
- Many files are for implementing LazyList member functions' enumerable, those will no longer needed.
- A `vl::collections::CoroutineEnumerable` might be needed.
- When possible, `CoroutineEnumerable` should also support coroutine, that is, a function returning a `CoroutineEnumerable` could use coroutine inside. `LazyList` is a must have here.
