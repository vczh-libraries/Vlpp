# !!!INVESTIGATE!!!

# PROBLEM DESCRIPTION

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

### Replaying a directly returned coroutine

**review comment**: One coroutine call produces one resumable frame. Copying its handle shares the position. In the current implementation, `CopyFrom` reads a `LazyList` twice to fill an `Array`, first to count and then to copy. A single-pass result breaks that use. Caching permits replay but retains the longest prefix consumed, which can grow without bound.

**suggested solution**: For direct coroutine results only, cache values on demand in stable storage shared by the list and its readers. Give each reader its own index and replay any exception at the same position. Test `First()` followed by a full traversal and two readers advancing at different speeds. Keep ordinary operators factory-based so streaming queries do not retain their entire output.

For CopyFrom that’s an example of casting, if we know the source is random accessible, we don’t need to read it twice.

Same to all other operators

**review comment**: Detecting random access removes the counting pass. The remaining replay decision concerns a directly returned coroutine with no indexed source. For example, `xs.Pairwise(xs)` needs two independent readers even for a single traversal of its result.

**suggested solution**: Use the indexed path wherever available. Limit the proposed replay cache to direct coroutine results that cannot create fresh readers. Verify that a coroutine yielding `1, 2, 3` paired with itself gives `(1, 1), (2, 2), (3, 3)`.

CopyFrom to array has a new implementation, we could just copy to a List (or when the source is an array list that would be just a cast) and then move to Array, as we are going to support this. Since all data is in ArrayList. Such optimization could apply to other methods when necessary.

### Cost of removing `Reset()` from `Repeat`

**review comment**: `RepeatEnumerator` in `<Vlpp repo>/Source/Collections/OperationSequence.h` reuses one upstream chain. For a computed source without random access, recreating a chain of `d` operators for `k` passes can increase enumerator constructions from `O(d)` to `O(k * d)`. Short inputs repeated many times are most exposed. The effect on elapsed time needs measurement.

**suggested solution**: Loop directly over indexed sources and reuse already evaluated storage. For a computed source, preserve per-pass callback execution. Compare a short list and its `Where(...).Select(...)` query for increasing repeat counts, including an early `Take`. Report construction counts and timings before considering further specialization.

Do you think storing values read for the first pass to a local list helps, when it is a computed or non-random accessible source?

**review comment**: Yes, when later passes need the same values and computing them costs more than storing and rereading them. A local list reduces `k` source traversals to one, but retains up to `O(n)` elements per reader. Lack of random access alone says nothing about that trade-off. Today `Repeat` runs selectors and predicates again on each pass. A cache would change stateful results and suppress exceptions that occur only on later passes.

**suggested solution**: Keep caching explicit for ordinary computations. Compare `query.Repeat(k)` with `query.Evaluate(true).Repeat(k)` on the same expensive, deterministic query, including the cost of evaluation. If first-pass caching is chosen, fill the list as items are requested, skip it for `k <= 1` and reuse existing replay storage. Check `Take(1)` so a short read never drains the source.

Agreed to your suggestion

# UPDATES

# TEST [CONFIRMED]

Run the unchanged Vlpp suite first and record its selection and leak status. Measure optimized setup, traversal and separate operation counts before and after the rewrite. Run the same suite with only required API migrations before committing the implementation. Add the requested coverage in the second commit and compare the selected cases. Verify CodePack outputs, imports, downstream suites and reader behavior in dependency order.

The starting revision `eddec96` passed 32/32 files and 467/467 cases in Debug x64 without a CRT leak dump. A separate Release x64 probe on 4,096 integers observed 4,096 predicate calls for both a first-item `Any` match and a second-item `All` failure. Copying a projection to an array made 8,192 selector calls. Taking one item from 64 two-item inner ranges selected all 64 ranges at construction. These counts expose the extra work even though the original assertions pass.

# PROPOSALS

- No.1 Create fresh streaming readers and share only snapshots and direct coroutine results [CONFIRMED]

## No.1 Create fresh streaming readers and share only snapshots and direct coroutine results

Carry a borrowed collection or an owning factory through the enumerable interface. The factory copies the query and arguments into each coroutine frame. Ordinary readers suspend with one current element. A function returning `LazyList<T>` directly has one frame, so record its yields in stable blocks, retain a terminal exception, and index the blocks independently for each reader. Destroy a finished frame before reporting completion or propagating a failure. Keep storage alive for as long as a reader needs it.

Use indexed access for linear storage and dictionary entries, and walk group values by key in insertion order. Discover ordering only for operations that can exploit it. Merge ordered set operands against a shared right-hand snapshot. Preserve first occurrences and avoid treating the output of an arbitrary callback as the original container. Repeat computations afresh on each pass and let callers request caching explicitly.

### CODE CHANGE

- In `<Vlpp repo>/Source/Collections`, remove general cloning and resetting, share the buffer move implementation, support move-only sorting, and dispatch copying by available source information. Read an unindexed array source into a temporary list, including the prefix for append.
- Keep the public operator descriptions and entry points in `Operation.h`. Replace the separate operator enumerators with C++20 coroutine helpers, direct scalar loops and shared snapshots. Keep the test selection and adapt only `<Vlpp repo>/Test/Source/AssertCollection.h` for the removed interface in the implementation commit.
- Regenerate releases with CodePack. Adapt reflection readers, token lookahead and parser cursors in their owning repositories. Run the original suite before adding regression tests and use the two requested Vlpp commit boundaries.
- For reference pairs, read the original dictionary slots directly, reconstruct nonassignable pairs when reordering and keep the underlying referents borrowed. Delay acquiring a general reader until an operation needs a value. This keeps unused operands and empty prefixes from opening streams and avoids extra readers for unordered unions. Use the same collection view for ordered endpoints, scalar reductions and comparison.
- The first Release probe of the rewrite counted 257 readers and 514 traversal allocations for 128 passes over an eight-item filter and projection. Allow operators to consume a fresh frame by value. Keep the virtual reader at the public enumeration boundary and for custom enumerables. Recheck identical results, callbacks, allocations and timings before retaining this optimization.
- Finish creating the replay factory before it takes ownership of the producer frame. If factory allocation fails, coroutine initialization still owns cleanup. Use a local array of operands in the concatenation frame so its bounds live until the end of traversal.

### CONFIRMED

The implementation passed all 32 files and 467 cases in both Debug and Release x64 before any new tests were added. The Debug log ended at the pass totals without a CRT leak report. The file and case list matched the baseline. Only the randomized text sample changed punctuation. CodePack regenerated the production and include-only headers in `<Vlpp repo>/Release`.

The new readers keep progress local to each traversal. An ordinary operator suspends at the current value until the consumer asks for another one. Its input and callback live in the frame. A direct coroutine retains its longest requested prefix and a terminal failure, so the cost of replay grows with the number of distinct positions reached. Sources held by reference must still outlive their readers. Snapshots of pairs of references preserve those references.

#### Release measurements

These are median times in milliseconds for the stated number of queries on this machine. Seven alternating pairs of Release x64 runs used the same data, with a warm-up and a matching checksum for each workload. Each batch held 32 queries. Setup includes the cost of making any eager snapshot. Traversal sums the output, performs the scalar operation or copies to a new array. Input creation, checksum checks and destruction of the query definitions were outside the timed intervals.

| Operation | Queries | Setup before | Setup after | Traversal before | Traversal after |
|---|---:|---:|---:|---:|---:|
| Indexed × 1 | 32000 | 4.9765 | 0.5889 | 2.9410 | 1.6209 |
| Computed × 1 | 32000 | 18.1314 | 6.0760 | 6.2617 | 7.2356 |
| Indexed × 8 | 16000 | 2.2659 | 1.4202 | 4.7337 | 6.2641 |
| Computed × 8 | 16000 | 8.6645 | 4.2607 | 9.7806 | 28.8957 |
| Indexed × 128 | 1280 | 0.1771 | 0.1399 | 4.4403 | 6.9774 |
| Computed × 128 | 1280 | 0.7079 | 0.3648 | 9.7093 | 34.9863 |
| Computed × 128, take one | 16000 | 11.8027 | 5.4766 | 2.6510 | 5.1294 |
| Expensive × 128 | 128 | 0.0536 | 0.0319 | 51.5197 | 56.8270 |
| Expensive, evaluate then repeat × 128 | 1280 | 4.9562 | 5.3575 | 4.5673 | 6.4023 |
| Filter and project | 800 | 0.3289 | 0.1782 | 18.6940 | 18.3842 |
| Any | 800 | 0.0492 | 0.0102 | 16.4758 | 0.0336 |
| All | 800 | 0.0517 | 0.0101 | 16.1662 | 0.0339 |
| Skip 4,095 | 800 | 0.1303 | 0.0824 | 3.5626 | 0.1071 |
| SelectMany, take one | 128 | 22.5097 | 0.0354 | 0.6908 | 0.0528 |
| Reverse | 480 | 19.5525 | 16.2706 | 11.0953 | 7.7442 |
| Distinct | 128 | 0.0253 | 0.0179 | 9.7306 | 2.1077 |
| Intersect | 96 | 12.5419 | 3.7255 | 17.2364 | 1.3359 |
| Copy list query to array | 800 | 0.0490 | 0.0110 | 10.0464 | 2.0342 |
| Copy projection to array | 800 | 0.2023 | 0.0965 | 30.6853 | 28.3669 |

The repeated input was a list of integers from 0 through 7. Computed passes kept the even values and added one. The expensive projection used 256 rounds of unsigned arithmetic per element. The flattening case used 64 ranges of two values each. Other workloads used 4,096 integers starting at zero. The sorted left operand contained two copies of each integer from 0 through 2,047. The sorted right operand started at 1,024 and contained 4,096 unique integers.

In separate untimed builds, counters recorded calls to scalar `operator new`, collection buffer allocations, `IEnumerator` constructions and user callbacks. Each cell shows setup + traversal for **one query**. Allocation counts include the internal coroutine frames when the compiler allocates them. Reader counts cover the interface objects. The probes were removed before the verification builds.

| Operation | Allocations before | Allocations after | Readers before | Readers after | Callbacks before | Callbacks after |
|---|---:|---:|---:|---:|---:|---:|
| Indexed × 1 | 5 + 2 | 0 + 1 | 3 + 2 | 0 + 1 | 0 + 0 | 0 + 0 |
| Computed × 1 | 18 + 4 | 4 + 3 | 10 + 4 | 0 + 1 | 0 + 12 | 0 + 12 |
| Indexed × 8 | 5 + 2 | 2 + 2 | 3 + 2 | 0 + 1 | 0 + 0 | 0 + 0 |
| Computed × 8 | 18 + 4 | 6 + 18 | 10 + 4 | 0 + 1 | 0 + 96 | 0 + 96 |
| Indexed × 128 | 5 + 2 | 2 + 2 | 3 + 2 | 0 + 1 | 0 + 0 | 0 + 0 |
| Computed × 128 | 18 + 4 | 6 + 258 | 10 + 4 | 0 + 1 | 0 + 1536 | 0 + 1536 |
| Computed × 128, take one | 24 + 5 | 8 + 5 | 15 + 5 | 0 + 1 | 0 + 2 | 0 + 2 |
| Expensive × 128 | 11 + 3 | 4 + 130 | 6 + 3 | 0 + 1 | 0 + 1024 | 0 + 1024 |
| Expensive, evaluate then repeat × 128 | 21 + 2 | 13 + 2 | 8 + 2 | 0 + 1 | 8 + 0 | 8 + 0 |
| Filter and project | 13 + 3 | 4 + 3 | 6 + 3 | 0 + 1 | 0 + 6144 | 0 + 6144 |
| Any | 2 + 7 | 0 + 0 | 1 + 4 | 0 + 0 | 0 + 4096 | 0 + 1 |
| All | 2 + 7 | 0 + 0 | 1 + 4 | 0 + 0 | 0 + 4096 | 0 + 2 |
| Skip 4,095 | 5 + 2 | 2 + 2 | 3 + 2 | 0 + 1 | 0 + 0 | 0 + 0 |
| SelectMany, take one | 4556 + 130 | 6 + 7 | 4423 + 130 | 0 + 1 | 64 + 0 | 0 + 1 |
| Reverse | 35 + 30 | 33 + 2 | 3 + 1 | 0 + 1 | 0 + 0 | 0 + 0 |
| Distinct | 5 + 28 | 2 + 2 | 3 + 2 | 0 + 1 | 0 + 0 | 0 + 0 |
| Intersect | 69 + 54 | 33 + 2 | 7 + 3 | 0 + 1 | 0 + 0 | 0 + 0 |
| Copy list query to array | 2 + 5 | 0 + 1 | 1 + 2 | 0 + 0 | 0 + 0 | 0 + 0 |
| Copy projection to array | 7 + 7 | 2 + 30 | 3 + 4 | 0 + 0 | 0 + 8192 | 0 + 4096 |

#### Review comments on performance

- **Repeated computation costs more.** Replacing reset with fresh frames raised traversal time for 1,280 short filtered queries with 128 passes from 9.71 to 34.99 ms. The two operator frames per pass account for 256 of the 258 traversal allocations. Consuming frames by value reduced the first rewrite's 257 reader objects to one. Callback counts stayed the same. The early take still uses two callbacks. Its traversal alone slowed down, while its combined setup and traversal time fell from 14.45 to 10.61 ms.
- **Indexed repetition also has a traversal cost.** The 128-pass workload rose from 4.44 to 6.98 ms. It reuses the input buffer and allocates twice during traversal regardless of pass count. The single-pass case returns the query directly.
- **Explicit evaluation helps expensive deterministic selectors.** At 128 passes the revised implementation took about 444 microseconds per query without caching and 9.2 microseconds with `Evaluate(true)`, including setup in both figures. The selector ran 1,024 and 8 times respectively. Caller-controlled caching keeps per-pass side effects and exceptions observable by default.
- **Growing a temporary list costs allocations.** Copying a computed sequence to an array now used 30 traversal allocations in place of 7, while halving selector calls from 8,192 to 4,096. An indexed source used just the destination buffer. The new short-circuit and flattening paths stopped at the first decisive result. The ordered distinct and intersection workloads also used fewer allocations and less time.
