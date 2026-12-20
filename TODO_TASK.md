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

## DETAILS

### Enumeration and ownership

- In `<Vlpp repo>/Source/Collections/Operation.h`, replace `enumeratorPrototype` and the constructors taking a raw or shared `IEnumerator<T>` with a source that can create independent enumerators. Copies of an ordinary query share its definition. Each traversal starts again and runs its own filters and projections.
- Use C++20 `<coroutine>`. Declare the promise type on `LazyList<T>`, define coroutine support, then define the operators. Support `co_yield` directly in a function returning `LazyList<T>` and reuse that support for `CoroutineEnumerable<T>` if introduced.
- Pass the source query and callables into coroutine helpers by value. A temporary receiver or lambda can expire before the first `Next()`. [Coroutine reference parameters](https://eel.is/c++draft/dcl.fct.def.coroutine#13) still refer to the original objects. Retain temporary queries such as the argument to `Concat(Range<vint>(1, 3))` even through `const IEnumerable<T>&`. Keep `Ptr` ownership and copy iterator bounds. Borrowed containers and buffers must still outlive traversal.
- Remove `Clone()` and `Reset()` from `IEnumerator<T>` in `<Vlpp repo>/Source/Collections/Interfaces.h` and its implementations. After a successful `Next()`, keep `Current()` valid until that reader advances or is destroyed. Propagate exceptions through the corresponding `Next()`. Never resume a completed frame. Destroy each frame once on completion or when its last owner releases it.

### Random access and ordering across all operators

- Apply the same rule to `CopyFrom` and every `LazyList` operator. Use static type information first. When `IEnumerable<T>` or `LazyList<T>` hides the concrete source, use `dynamic_cast` only where random access or ordering saves work. Check each relevant operand independently, outside the element loop. Keep the general enumeration path when neither property helps.
- In `<Vlpp repo>/Source/Collections/OperationCopyFrom.h`, `CopyFrom(array, list)` already uses the indexed path. Give `CopyFrom(array, From(list))` and a list passed as `const IEnumerable<T>&` the same benefit. Get the count directly, resize once and copy each element once, preserving the existing prefix when appending. Skip the counting traversal.
- `ArrayBase<T>` covers `Array`, `List` and `SortedList`. Use the count for `Count` and `IsEmpty`, index the endpoints for `First` and `Last`, start `Skip` at the requested offset and loop over indices for `Repeat`. When both lengths are available, `Pairwise` can stop at the shorter length without advancing either input past it.
- A `SortedList` allows `Distinct` to compare adjacent values. `Intersect` and `Except` can merge two inputs with compatible ordering. Preserve first occurrence order, including for `Union`. Only use properties of the current sequence. `Where` can change the count and `Select` can destroy sortedness. Never bypass their callbacks.
- In `<Vlpp repo>/Source/Collections/Dictionary.h`, both associative containers yield `Pair<const K&, const V&>` in key order. `Dictionary` pairs keys and values by index. `Group::Count()` counts keys, while `From(group).Count()` counts all values across keys. Values under one key are in insertion order.

### Operators and storage

- Stream `Where`, `Select`, `Concat`, `Take`, `Skip` and `Pairwise`. For `SelectMany`, traverse one inner sequence at a time. This defers the selector, which currently runs over the entire outer sequence while `Aggregate` builds a chain of concatenations. Use direct loops for scalar results. `Any` and `All` currently evaluate every predicate via `Select` and `Aggregate`.
- Preserve the snapshots made by `OrderBy*` and `Reverse` and the right-hand lookup built by `Intersect` and `Except`. Share completed storage across traversals. Preserve `Evaluated()` propagation so `Evaluate(false)` can reuse evaluated sources and cache computed queries. `Evaluate(true)` copies even evaluated values. A copied pair of references still borrows its referents.
- In `<Vlpp repo>/Source/Collections/List.h`, support move construction and assignment in all six directions for the same element type. Accept non-const rvalues, transfer storage with valid count and capacity, release old contents once and leave the source empty and reusable. Preserve order except when entering `SortedList` from an unsorted source. Sort those elements and keep duplicates. `SortLambda` in `<Vlpp repo>/Source/Collections/Operation.h` currently copies its swap temporary, so account for move-only elements.
- When retiring operator headers, keep `CompareEnumerable` and the iterator, pointer and array entry points. Update includes, `<Vlpp repo>/Test/UnitTest/Vlpp/Vlpp.vcxproj` and its filters together.

### Downstream dependencies

- `<VlppReflection repo>/Source/Reflection/Wrappers/ContainerWrappers.h` constructs a `LazyList` from one `TypedEnumerator`. Retain the `IValueEnumerable` and create a fresh reader per pass.
- Remove the obsolete overrides from `ParsingTokenWalker::LookAheadEnumerator` in `<VlppParser repo>/Source/Parsing/ParsingState.h` and its implementation. Keep the walker's own `Reset()`.
- `<VlppRegex repo>/Test/Source/TestLexerExtended.cpp` and `<Document repo>/Tools/CppDoc/Core/Source/Lexer.cpp` clone partially consumed token streams. Preserve that capability locally, for example by exposing a copyable token cursor backed by the state in `<VlppRegex repo>/Source/Regex/RegexTokens.cpp`. Replaying from the start can invoke callbacks twice.

## VERIFICATION

1. Replace the cloning helpers in `<Vlpp repo>/Test/Source/AssertCollection.h` with two interleaved enumerators. Check independent positions, zero-based indices, stable current values and repeated `false` at exhaustion. Exercise copied and moved queries, nested loops, `indexed`, `Repeat` and `CopyFrom` into both `List` and `Array`.
2. Test a direct `co_yield` function, an empty coroutine and a saved chain built from temporary queries and lambdas. Count resumes and destructions for normal completion, abandonment before the first read, early break and exceptions before and after a yield. Verify `Evaluate(false)` runs a projection once per item and `Evaluate(true)` preserves copied values after source destruction.
3. In the LINQ tests, use a source that fails if advanced past the answer. Check `Any` and `All` on empty inputs (false and true respectively), early and late decisions, `Take(0)`, `Take(1)`, `First`, `IsEmpty` and `SelectMany` with empty inner sequences. Check that `Pairwise` stops at the shorter input and saved `GroupBy` groups remain usable after outer enumeration.
4. For each optimized operator, compare results with a plain enumerable wrapper on the same inputs. Count source advances and callback calls to detect unnecessary work or skipped transformations. Exercise binary operators with the optimization available on the left, the right, both sides and neither side.
   - In `<Vlpp repo>/Test/Source/TestList_CopyFrom.cpp`, copy a random-access source into an `Array` directly, through `const IEnumerable<T>&` and through `From`. Test replace and append with empty and populated inputs. Instrument the source to catch a preliminary counting pass even when the output is correct.
   - Check duplicates, reversed key insertion, multiple values per key and both operand orders. Check throwing and default-value overloads of `First` and `Last` on empty inputs. Change source values after `Reverse` to verify snapshot behavior.
5. Exercise all six move directions with empty and populated sources, nonempty destinations and `Moveonly<vint>`. Check source reuse, duplicate preservation, subsequent sorted lookup and insertion, and balanced construction and destruction for resource-owning elements.
6. Build and run `UnitTest` from `<Vlpp repo>/Test/UnitTest` with the repository wrappers. Check that the affected tests ran, both pass totals are complete and the Debug log ends without leaks. Compare optimized builds before and after the rewrite on the same inputs. Measure setup and traversal separately and count allocations and callback invocations outside timed runs.
7. Regenerate `<Vlpp repo>/Release` with CodePack. Propagate generated files through `VlppOS`, `VlppRegex`, `VlppReflection`, `VlppParser`, `VlppParser2`, `Workflow` and `GacUI` in dependency order. Regenerate affected releases before their consumers. Include `Document` and its `UnitTest_Cases`. Refresh `iGac` and `wGac` through their GacUI import scripts. Leave the separate `Release` repository untouched.
8. Verify each import against its producing release and run each downstream unit test suite. Record pass totals or specific platform blockers. Check repeated reflection enumeration, parser lookahead and delayed C++ parsing. In the lexer test, both readers must see the same edited lookahead token and positions with only one callback for that token.

## REVIEW COMMENTS

### Replaying a directly returned coroutine

**review comment**: One coroutine call produces one resumable frame. Copying its handle shares the position. In the current implementation, `CopyFrom` reads a `LazyList` twice to fill an `Array`, first to count and then to copy. A single-pass result breaks that use. Caching permits replay but retains the longest prefix consumed, which can grow without bound.

**suggested solution**: For direct coroutine results only, cache values on demand in stable storage shared by the list and its readers. Give each reader its own index and replay any exception at the same position. Test `First()` followed by a full traversal and two readers advancing at different speeds. Keep ordinary operators factory-based so streaming queries do not retain their entire output.

For CopyFrom that’s an example of casting, if we know the source is random accessible, we don’t need to read it twice.

Same to all other operators

**review comment**: Detecting random access removes the counting pass. The remaining replay decision concerns a directly returned coroutine with no indexed source. For example, `xs.Pairwise(xs)` needs two independent readers even for a single traversal of its result.

**suggested solution**: Use the indexed path wherever available. Limit the proposed replay cache to direct coroutine results that cannot create fresh readers. Verify that a coroutine yielding `1, 2, 3` paired with itself gives `(1, 1), (2, 2), (3, 3)`.

### Cost of removing `Reset()` from `Repeat`

**review comment**: `RepeatEnumerator` in `<Vlpp repo>/Source/Collections/OperationSequence.h` reuses one upstream chain. For a computed source without random access, recreating a chain of `d` operators for `k` passes can increase enumerator constructions from `O(d)` to `O(k * d)`. Short inputs repeated many times are most exposed. The effect on elapsed time needs measurement.

**suggested solution**: Loop directly over indexed sources and reuse already evaluated storage. For a computed source, preserve per-pass callback execution. Compare a short list and its `Where(...).Select(...)` query for increasing repeat counts, including an early `Take`. Report construction counts and timings before considering further specialization.
