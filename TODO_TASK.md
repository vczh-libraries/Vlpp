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

Create two main commits in `Vlpp`.

1. The first commit contains the implementation. Leave existing test cases unchanged except where breaking API changes require updates. Run the existing suite before adding any new cases so we can tell whether the implementation breaks existing behavior.
2. The second commit contains all additional test cases, including those that fill coverage gaps and exercise the container combinations affected by the optimizations above.

## DETAILS

### Enumeration and ownership

- In `<Vlpp repo>/Source/Collections/Operation.h`, replace `enumeratorPrototype` and the constructors taking a raw or shared `IEnumerator<T>` with a source that can create independent enumerators. Copies of an ordinary query share its definition. Each traversal starts again and runs its own filters and projections.
- Use C++20 `<coroutine>`. Declare the promise type on `LazyList<T>`, define coroutine support, then define the operators. Support `co_yield` directly in a function returning `LazyList<T>` and reuse that support for `CoroutineEnumerable<T>` if introduced.
- A directly returned coroutine has one frame. If it cannot create fresh readers, share the yielded prefix on demand in stable storage and give each reader its own position. This supports interleaved readers such as `xs.Pairwise(xs)`. `CopyFrom` itself needs only one reader.
- Pass the source query and callables into coroutine helpers by value. A temporary receiver or lambda can expire before the first `Next()`. [Coroutine reference parameters](https://eel.is/c++draft/dcl.fct.def.coroutine#13) still refer to the original objects. Retain temporary queries such as the argument to `Concat(Range<vint>(1, 3))` even through `const IEnumerable<T>&`. Keep `Ptr` ownership and copy iterator bounds. Borrowed containers and buffers must still outlive traversal.
- Remove `Clone()` and `Reset()` from `IEnumerator<T>` in `<Vlpp repo>/Source/Collections/Interfaces.h` and its implementations. After a successful `Next()`, keep `Current()` valid until that reader advances or is destroyed. Propagate exceptions through the corresponding `Next()`. Never resume a completed frame. Destroy each frame once on completion or when its last owner releases it.

### Random access and ordering across all operators

- Apply the same rule to `CopyFrom` and every `LazyList` operator. Use static type information first. When `IEnumerable<T>` or `LazyList<T>` hides the concrete source, use `dynamic_cast` only where random access or ordering saves work. Check each relevant operand independently, outside the element loop. Keep the general enumeration path when neither property helps.
- `ArrayBase<T>` covers `Array`, `List` and `SortedList`. Use the count for `Count` and `IsEmpty`, index the endpoints for `First` and `Last`, start `Skip` at the requested offset and loop over indices for `Repeat`. When both lengths are available, `Pairwise` can stop at the shorter length without advancing either input past it.
- A `SortedList` allows `Distinct` to compare adjacent values. `Intersect` and `Except` can merge two inputs with compatible ordering. Preserve first occurrence order, including for `Union`. Only use properties of the current sequence. `Where` can change the count and `Select` can destroy sortedness. Never bypass their callbacks.
- In `<Vlpp repo>/Source/Collections/Dictionary.h`, both associative containers yield `Pair<const K&, const V&>` in key order. `Dictionary` pairs keys and values by index. `Group::Count()` counts keys, while `From(group).Count()` counts all values across keys. Values under one key are in insertion order.

### Copying to an array in one pass

In `<Vlpp repo>/Source/Collections/OperationCopyFrom.h`, remove the preliminary counting pass for `CopyFrom` into `Array<D>`. Read the source once for both replacement and append.

- Keep the existing indexed path when the source type supports it. For a container hidden behind `const IEnumerable<T>&` or `From(container)`, a successful cast to `const ArrayBase<T>*` gives access to `Count()` and `Get()`. Use them directly to resize once and copy. The cast borrows the source's storage.
- Otherwise, build a local `List<D>`. For append, start with the existing destination values. Add each incoming element in destination form, then transfer the completed buffer with `array = std::move(items)`. Only move from the temporary list. This keeps the original array available to queries that read from it.
- Apply the same approach to other operators that need a complete result. For example, `Reverse` can fill its snapshot in one traversal and read it backwards. Keep streaming operators lazy.

### Operators and storage

- Stream `Where`, `Select`, `Concat`, `Take`, `Skip` and `Pairwise`. For `SelectMany`, traverse one inner sequence at a time. This defers the selector, which currently runs over the entire outer sequence while `Aggregate` builds a chain of concatenations. Use direct loops for scalar results. `Any` and `All` currently evaluate every predicate via `Select` and `Aggregate`.
- Keep caching explicit for `Repeat`. Reuse indexed storage and any replay storage already owned by a direct coroutine. For a restartable computation, run callbacks on each pass without buffering the first pass. Callers can use `Evaluate(true).Repeat(k)` to read the whole source once and repeat the stored values.
- Preserve the snapshots made by `OrderBy*` and `Reverse` and the right-hand lookup built by `Intersect` and `Except`. Share completed storage across traversals. Preserve `Evaluated()` propagation so `Evaluate(false)` can reuse evaluated sources and cache computed queries. `Evaluate(true)` copies even evaluated values. A copied pair of references still borrows its referents.
- In `<Vlpp repo>/Source/Collections/List.h`, support move construction and assignment in all six directions for the same element type. Accept non-const rvalues, transfer storage with valid count and capacity, release old contents once and leave the source empty and reusable. Preserve order except when entering `SortedList` from an unsorted source. Sort those elements and keep duplicates. `SortLambda` in `<Vlpp repo>/Source/Collections/Operation.h` currently copies its swap temporary, so account for move-only elements.
- When retiring operator headers, keep `CompareEnumerable` and the iterator, pointer and array entry points. Update includes, `<Vlpp repo>/Test/UnitTest/Vlpp/Vlpp.vcxproj` and its filters together.

### Downstream dependencies

- `<VlppReflection repo>/Source/Reflection/Wrappers/ContainerWrappers.h` constructs a `LazyList` from one `TypedEnumerator`. Retain the `IValueEnumerable` and create a fresh reader per pass.
- Remove the obsolete overrides from `ParsingTokenWalker::LookAheadEnumerator` in `<VlppParser repo>/Source/Parsing/ParsingState.h` and its implementation. Keep the walker's own `Reset()`.
- `<VlppRegex repo>/Test/Source/TestLexerExtended.cpp` and `<Document repo>/Tools/CppDoc/Core/Source/Lexer.cpp` clone partially consumed token streams. Preserve that capability locally, for example by exposing a copyable token cursor backed by the state in `<VlppRegex repo>/Source/Regex/RegexTokens.cpp`. Replaying from the start can invoke callbacks twice.

## VERIFICATION

### First Vlpp commit

- Limit test edits to those required by breaking changes. In `<Vlpp repo>/Test/Source/AssertCollection.h`, replace uses of the removed `Clone()` and `Reset()` APIs with fresh enumerators. Retain the existing value and index checks, all other expectations and the test selection.
- Build and run `UnitTest` from `<Vlpp repo>/Test/UnitTest` with the repository wrappers. Record the existing suite's file and case totals and check the Debug log for leaks. Verify and commit this implementation before adding coverage.

### Second Vlpp commit

1. Interleave two enumerators and check independent positions, zero-based indices, stable current values and repeated `false` at exhaustion. Exercise copied and moved queries, nested loops and `indexed`. Pair a directly returned coroutine yielding `1, 2, 3` with itself and expect `(1, 1), (2, 2), (3, 3)`.
2. Test a direct `co_yield` function, an empty coroutine and a saved chain built from temporary queries and lambdas. Count resumes and destructions for normal completion, abandonment before the first read, early break and exceptions before and after a yield. Verify `Evaluate(false)` runs a projection once per item and `Evaluate(true)` preserves copied values after source destruction.
3. In the LINQ tests, use a source that fails if advanced past the answer. Check `Any` and `All` on empty inputs (false and true respectively), early and late decisions, `Take(0)`, `Take(1)`, `First`, `IsEmpty` and `SelectMany` with empty inner sequences. Check that `Pairwise` stops at the shorter input and saved `GroupBy` groups remain usable after outer enumeration.
4. For each optimized operator, compare results with a plain enumerable wrapper on the same inputs. Count source advances and callback calls to detect unnecessary work or skipped transformations. Exercise binary operators with the optimization available on the left, the right, both sides and neither side.
   - In `<Vlpp repo>/Test/Source/TestList_CopyFrom.cpp`, copy `Array`, `List` and `SortedList` inputs directly, through `const IEnumerable<T>&` and through `From`. Verify replace and append into an `Array`, including empty inputs, an existing prefix and unchanged source contents.
   - Test the fallback in both modes with a source that fails on a second `CreateEnumerator()`. Require one projection call per input element. Copy a `Group<vint, vint>` into an `Array<Pair<vint, vint>>` to check conversion from pairs of references. Appending `From(array).Where(isOdd)` to `[1, 2, 3]` should give `[1, 2, 3, 1, 3]`.
   - Check duplicates, reversed key insertion, multiple values per key and both operand orders. Check throwing and default-value overloads of `First` and `Last` on empty inputs. Change source values after `Reverse` to verify snapshot behavior.
5. Exercise all six move directions with empty and populated sources, nonempty destinations and `Moveonly<vint>`. Check source reuse, duplicate preservation, subsequent sorted lookup and insertion, and balanced construction and destruction for resource-owning elements.
6. For `Repeat`, use a one-item source with a selector that captures `calls` by reference and returns `++calls`. Start each scenario at zero. Expect `1, 2, 3` from `Repeat(3)` and `1, 1, 1` from `Evaluate(true).Repeat(3)`. Check zero calls for `Repeat(0)` and one for `Repeat(3).Take(1)` on a longer computed source.
7. Rebuild and rerun the suite with the new cases. Verify all previous and new cases ran and passed, check the Debug log for leaks and commit the additional tests together.

### Performance and downstream verification

1. Compare optimized builds before and after the rewrite on the same inputs. Measure setup and traversal separately and count allocations and callback invocations outside timed runs.
2. Regenerate `<Vlpp repo>/Release` with CodePack. Propagate generated files through `VlppOS`, `VlppRegex`, `VlppReflection`, `VlppParser`, `VlppParser2`, `Workflow` and `GacUI` in dependency order. Regenerate affected releases before their consumers. Include `Document` and its `UnitTest_Cases`. Refresh `iGac` and `wGac` through their GacUI import scripts. Leave the separate `Release` repository untouched.
3. Verify each import against its producing release and run each downstream unit test suite. Record pass totals or specific platform blockers. Check repeated reflection enumeration, parser lookahead and delayed C++ parsing. In the lexer test, both readers must see the same edited lookahead token and positions with only one callback for that token.

## REVIEW COMMENTS

### Replaying a directly returned coroutine [CLOSED]

**review comment**: One coroutine call produces one resumable frame. Copying its handle shares the position. In the current implementation, `CopyFrom` reads a `LazyList` twice to fill an `Array`, first to count and then to copy. A single-pass result breaks that use. Caching permits replay but retains the longest prefix consumed, which can grow without bound.

**suggested solution**: For direct coroutine results only, cache values on demand in stable storage shared by the list and its readers. Give each reader its own index and replay any exception at the same position. Test `First()` followed by a full traversal and two readers advancing at different speeds. Keep ordinary operators factory-based so streaming queries do not retain their entire output.

For CopyFrom that’s an example of casting, if we know the source is random accessible, we don’t need to read it twice.

Same to all other operators

**review comment**: Detecting random access removes the counting pass. The remaining replay decision concerns a directly returned coroutine with no indexed source. For example, `xs.Pairwise(xs)` needs two independent readers even for a single traversal of its result.

**suggested solution**: Use the indexed path wherever available. Limit the proposed replay cache to direct coroutine results that cannot create fresh readers. Verify that a coroutine yielding `1, 2, 3` paired with itself gives `(1, 1), (2, 2), (3, 3)`.

CopyFrom to array has a new implementation, we could just copy to a List (or when the source is an array list that would be just a cast) and then move to Array, as we are going to support this. Since all data is in ArrayList. Such optimization could apply to other methods when necessary.

### Cost of removing `Reset()` from `Repeat` [CLOSED]

**review comment**: `RepeatEnumerator` in `<Vlpp repo>/Source/Collections/OperationSequence.h` reuses one upstream chain. For a computed source without random access, recreating a chain of `d` operators for `k` passes can increase enumerator constructions from `O(d)` to `O(k * d)`. Short inputs repeated many times are most exposed. The effect on elapsed time needs measurement.

**suggested solution**: Loop directly over indexed sources and reuse already evaluated storage. For a computed source, preserve per-pass callback execution. Compare a short list and its `Where(...).Select(...)` query for increasing repeat counts, including an early `Take`. Report construction counts and timings before considering further specialization.

Do you think storing values read for the first pass to a local list helps, when it is a computed or non-random accessible source?

**review comment**: Yes, when later passes need the same values and computing them costs more than storing and rereading them. A local list reduces `k` source traversals to one, but retains up to `O(n)` elements per reader. Lack of random access alone says nothing about that trade-off. Today `Repeat` runs selectors and predicates again on each pass. A cache would change stateful results and suppress exceptions that occur only on later passes.

**suggested solution**: Keep caching explicit for ordinary computations. Compare `query.Repeat(k)` with `query.Evaluate(true).Repeat(k)` on the same expensive, deterministic query, including the cost of evaluation. If first-pass caching is chosen, fill the list as items are requested, skip it for `k <= 1` and reuse existing replay storage. Check `Take(1)` so a short read never drains the source.

Agreed to your suggestion
