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

## UPDATE

Ignore the Document repo, if you updated anything there just revert

# TEST [CONFIRMED]

Run the unchanged Vlpp suite first and record its selection and leak status. Measure optimized setup, traversal and separate operation counts before and after the rewrite. Run the same suite with only required API migrations before committing the implementation. Add the requested coverage in the second commit and compare the selected cases. Verify CodePack outputs, imports, downstream suites and reader behavior in dependency order.

The starting revision `eddec96` passed 32/32 files and 467/467 cases in Debug x64 without a CRT leak dump. A separate Release x64 probe on 4,096 integers observed 4,096 predicate calls for both a first-item `Any` match and a second-item `All` failure. Copying a projection to an array made 8,192 selector calls. Taking one item from 64 two-item inner ranges selected all 64 ranges at construction. These counts expose the extra work even though the original assertions pass.

#### Regression coverage

After pushing implementation `0d016e7`, add cases in the existing test files. Use one wrapper to hide a collection and count all calls to `CreateEnumerator` and `Next`. A second wrapper counts virtual reader requests on the concrete collection. Compare each optimized result with the enumerated result, including empty sources, both operand orders and the four combinations of hidden and visible storage. Limit reads for early results, count side effects and verify the exact output order.

Check ordinary and directly returned coroutines with interleaved readers and loops. Hold the first reference while another reader crosses multiple storage blocks. Count producer resumes and parameter destruction on completion, abandonment and exceptions. Test the six move directions with both constructors and assignments for populated and empty inputs, with move-only values and separately counted owned resources. Verify the buffer address, duplicate order, lookup, insertion, source reuse and release of replaced resources. Include a direct call to `SortLambda` with move-only values and a descending comparer. Pass move-only owners through a replayed coroutine, filter and repeat them, and verify that readers share the same two resources until the last reader releases them.

The first full GacUI x64 run stopped with `0xC00000FD` at `GuiBindableDataGrid / List / MakeInvisibleItems` in `TestControls_List_GuiVirtualListView.cpp`. Reproduce it under CDB with that file selected, identify the deepest active calls, and require both GacUI configurations to complete with the existing stack reserve. Recheck storage ownership and all downstream imports after the correction.

After the teardown change, the incremental Release x64 executable twice stopped with an access violation in the console test. Inspect the failing throw in CDB, do a full rebuild, then repeat the same selection. Cross-check the coroutine and move tests with both installed MSVC toolsets.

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
- In `<VlppRegex repo>/Source/Regex/RegexTokens.h`, expose `IRegexTokenCursor_<T>` from the typed collection. Copy the lexer walker, current token, offsets and edited lookahead through the existing state copy constructor.
- Keep the inherited return type on `RegexTokens_<T>::CreateEnumerator()` and add a separate `CreateCursor()` entry point for callers that need to save a position. This avoids MSVC error C2908 on the four explicit template instantiations with a covariant override.
- Adapt `<VlppReflection repo>/Source/Reflection/Wrappers/ContainerWrappers.h` by retaining the reflected enumerable in a typed collection. Its reader opens the reflected sequence once. Interleave two readers and traverse the result again after giving up the original pointer to verify ownership and fresh projections.
- Remove the saved reset position and enumerator copying from `<VlppParser repo>/Source/Parsing/ParsingState.cpp`. Verify independent lookahead readers on the generated NameList table, including a discarded space, reduction at the current token, end of input and resetting the walker itself.
- The parser run swapped the two comma transitions of `EnumMember.2` in five Syngram logs. A new two-element `OrderByKey` case reproduced the reversed equivalent keys. Keep the original pivot for supplied comparers. Use a middle pivot for natural ordering of the buffers transferred to sorted storage and set lookups. Regenerate the release and check all five logs again.
- The installed parser generator from November removed `WorkflowTokenEnding` when the full Workflow build regenerated its lexer. Rebuild `GlrParserGen` from the current `<VlppParser2 repo>/Tools/GlrParserGen`, use the Tools deployment helpers and regenerate the parser from its XML. Require the tracked lexer to match before accepting a full Workflow build.
- Exercise the custom comparer branch in `<Vlpp repo>/Test/Source/TestSort.cpp` and move-only replay through an operator chain in `<Vlpp repo>/Test/Source/TestList_LoopFrom_LazyList.cpp`.
- CDB reproduced the overflow on the last scroll frame. The stack had 3,600 frames, including 215 calls each to `~ListBase`, `~ArrayBase` and `CallDtors`, under `JsonToString` at `<GacUI repo>/Source/UnitTestUtilities/GuiUnitTestUtilities.cpp` line 318. Restore element destruction to `Array` and `ListBase` in `<Vlpp repo>/Source/Collections/List.h`. Keep buffer transfers in `ArrayBase`. This removes one active frame per nested container without increasing stack reserves. Repeat the failing test and the complete suites.
- Recheck performance after the comparer and destruction fixes in separate local checkouts of the baseline and the revised source. Use the same temporary probes, confirm checksums and counts, and time alternating pairs with no other builds running. Remove the temporary checkouts once the results are recorded.

### CONFIRMED

The implementation passed all 32 files and 467 cases in both Debug and Release x64 before any new tests were added. The Debug log ended at the pass totals without a CRT leak report. The file and case list matched the baseline. Only the randomized text sample changed punctuation. CodePack regenerated the production and include-only headers in `<Vlpp repo>/Release`.

The new readers keep progress local to each traversal. An ordinary operator suspends at the current value until the consumer asks for another one. Its input and callback live in the frame. A direct coroutine retains its longest requested prefix and a terminal failure, so the cost of replay grows with the number of distinct positions reached. Sources held by reference must still outlive their readers. Snapshots of pairs of references preserve those references.

#### Release measurements

These are median times in milliseconds for the stated number of queries on this machine. After both downstream corrections, I compared the baseline and final Release x64 builds across nine pairs of runs on the same inputs. The builds alternated which ran first. Each workload included a warm-up and matched the expected checksum. Each batch held 32 queries. Setup includes the cost of making any eager snapshot. Traversal sums the output, performs the scalar operation or copies to a new array. Combined times below use the median of the setup and traversal sum from each run. Input creation, checksum checks and destruction of the query definitions were outside the timed intervals.

| Operation | Queries | Setup before | Setup after | Traversal before | Traversal after |
|---|---:|---:|---:|---:|---:|
| Indexed × 1 | 32000 | 5.1814 | 0.5147 | 2.9619 | 1.3115 |
| Computed × 1 | 32000 | 17.4174 | 6.2549 | 6.0176 | 7.3552 |
| Indexed × 8 | 16000 | 2.4471 | 1.4791 | 4.9482 | 6.6155 |
| Computed × 8 | 16000 | 9.1562 | 4.4681 | 10.4357 | 29.7606 |
| Indexed × 128 | 1280 | 0.1964 | 0.1251 | 4.8014 | 6.2218 |
| Computed × 128 | 1280 | 0.7161 | 0.3624 | 10.1993 | 35.7477 |
| Computed × 128, take one | 16000 | 11.9210 | 5.7219 | 2.7293 | 5.1913 |
| Expensive × 128 | 128 | 0.0569 | 0.0278 | 51.3092 | 53.5281 |
| Expensive, evaluate then repeat × 128 | 1280 | 4.9105 | 4.7514 | 4.5083 | 5.7393 |
| Filter and project | 800 | 0.3133 | 0.1588 | 17.4274 | 16.5050 |
| Any | 800 | 0.0450 | 0.0097 | 15.1338 | 0.0331 |
| All | 800 | 0.0467 | 0.0099 | 15.7567 | 0.0338 |
| Skip 4,095 | 800 | 0.1173 | 0.0778 | 3.2578 | 0.1029 |
| SelectMany, take one | 128 | 18.5727 | 0.0323 | 0.5385 | 0.0522 |
| Reverse | 480 | 16.1475 | 14.8056 | 9.4405 | 6.6993 |
| Distinct | 128 | 0.0204 | 0.0178 | 8.1743 | 1.8510 |
| Intersect | 96 | 10.7829 | 3.1230 | 14.8548 | 1.0913 |
| Copy list query to array | 800 | 0.0468 | 0.0087 | 9.2204 | 1.7111 |
| Copy projection to array | 800 | 0.1841 | 0.0851 | 28.1745 | 24.8639 |

The repeated input was a list of integers from 0 through 7. Computed passes kept the even values and added one. The expensive projection used 256 rounds of unsigned arithmetic per element. The flattening case used 64 ranges of two values each. Other workloads used 4,096 integers starting at zero. The sorted left operand contained two copies of each integer from 0 through 2,047. The sorted right operand started at 1,024 and contained 4,096 unique integers.

In separate untimed builds, counters recorded calls to scalar `operator new`, collection buffer allocations, `IEnumerator` constructions and user callbacks. Each cell shows setup + traversal for **one query**. Allocation counts include the internal coroutine frames when the compiler allocates them. Reader counts cover the interface objects. A second comparison using the final source reproduced all allocation, callback, reader and checksum counts for both builds. The counters were disabled for the timed runs. The verification builds contain no probes. Both temporary checkouts were removed after the comparison.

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

- **Repeated computation costs more.** Replacing reset with fresh frames raised traversal time for 1,280 short filtered queries with 128 passes from 10.20 to 35.75 ms. The computed workload took longer in all nine pairs. The two operator frames per pass account for 256 of the 258 traversal allocations. Consuming frames by value reduced the first rewrite's 257 reader objects to one. Callback counts stayed the same. The early take still uses two callbacks. Its traversal alone slowed down, while its combined setup and traversal time fell from 14.65 to 10.91 ms.
- **The number of passes matters.** For 16,000 eight-pass queries, traversal rose from 10.44 to 29.76 ms on the computed source and from 4.95 to 6.62 ms on the list. Both took longer in all nine pairs. With a single computed pass, traversal rose from 6.02 to 7.36 ms for 32,000 queries. Faster setup brought the median combined time down from 23.43 to 13.57 ms.
- **Indexed repetition also has a traversal cost.** Traversal of the 128-pass workload rose from 4.80 to 6.22 ms and took longer in eight of nine pairs. It reuses the input buffer and allocates twice during traversal regardless of pass count. The single-pass case returns the query directly.
- **Explicit evaluation helps expensive deterministic selectors.** At 128 passes the revised implementation took about 418 microseconds per query without caching and 8.2 microseconds with `Evaluate(true)`, including setup in both figures. The selector ran 1,024 and 8 times respectively. Traversing the 1,280 explicitly cached queries took 5.74 ms, up from 4.51 ms on the original build. Caller-controlled caching keeps per-pass side effects and exceptions observable by default.
- **Growing a temporary list costs allocations.** Copying a computed sequence to an array now used 30 traversal allocations in place of 7, while halving selector calls from 8,192 to 4,096. The median traversal fell from 28.17 to 24.86 ms across 800 projected copies. An indexed source used just the destination buffer and took 1.71 ms for 800 copies, down from 9.22 ms. The new short-circuit and flattening paths stopped at the first decisive result. The ordered distinct and intersection workloads also used fewer allocations and less time.

#### Expanded suite

All four clean MSVC 19.51 builds passed 32/32 files and 495/495 cases without compiler or linker warnings. I tested Debug and Release on both x64 and Win32. The x64 logs retain the original sequence of files and cases with 28 additions. Win32 has the same selection in a different file order. The comparisons exclude the variable punctuation in the generated text sample. The Debug logs ended without a CRT leak report. The final optimized probes used the same source as the clean builds, including the comparator and list destruction corrections.

CDB located the Release x64 access violation during an expected exception in `<Vlpp repo>/Test/Source/TestConsole.cpp` at line 116. After a full rebuild with the same sources and MSVC 19.51, all 495 cases passed four consecutive times. The underlying cause of the earlier executable failure remains unconfirmed. The console test and exception handling were unchanged.

I made an additional Debug x64 check with MSVC 19.44. Both the revised solution and a separate checkout of `eddec96` failed at the same assertion on line 13 of `<Vlpp repo>/Test/Source/TestBasic.cpp`. That toolset accepts `ThreeWayComparableWith<vint32_t, vuint32_t>` there. The assertion and `<Vlpp repo>/Source/Basic.h` were byte-identical across the checkouts. All six expanded test translation units compiled individually in C++20 mode with that compiler. The full run requires the newer toolset on this host.

I also built Debug x64 with AddressSanitizer. The log showed `/fsanitize=address` on the library and tests, and the executable imported the sanitizer runtime. The same 32/32 files and 495/495 cases passed without a sanitizer diagnostic or a CRT leak dump. LNK4300 disabled incremental linking on the two instrumented executables. A subsequent normal Debug build passed all 495 cases without warnings. Its link dependencies no longer included the sanitizer runtime.

Clang-Tidy 22.1.3 parsed the six expanded test translation units in C++20 mode. Its move checks flagged four accesses to `capacity` in `<Vlpp repo>/Source/Collections/List.h`. Moving the `ArrayBase` subobject transfers only the buffer and count. The derived list still needs to transfer or clear its separate capacity. The move tests verify that each source can accept new values. Two other warnings concern existing forwarding constructors in `<Vlpp repo>/Source/Primitives/Tuple.h`. The source and test diffs passed the whitespace check. Against `eddec96`, Git reports 32 lines of trailing whitespace in the combined release header. Thirty appear in matching five-line blocks from the original header. The remaining two source lines date to 2015 in `<Vlpp repo>/Source/Collections/Interfaces.h` and `<Vlpp repo>/Source/Collections/OperationCopyFrom.h`. CodePack moved these sections.

#### Downstream checks

Per the scope update, both local lexer edits in Document were reverted. Its working tree was clean at `ad848a953`. Its imports and CppDoc tests were excluded.

The rebuilt parser generator restored the exact tracked Workflow lexer. The full `<Tools repo>/Tools/Build.ps1` run for Workflow passed all seven projects on Win32 and x64 in Release. I reran each Release executable with the project wrappers. Both architectures passed 26/26 files and 1,939/1,939 cases each. The Debug run passed 46/46 files and 3,004/3,004 cases across both architectures, with the x64 compiler covering both targets in one run. Each of the four metadata files matched its reloaded copy byte for byte. All 780 tracked RPC metadata and wrapper text files were unchanged, and all 260 TypeScript schema copies matched their producers. The rebuilt CodePack reproduced all 52 release and include-only files from Vlpp through Workflow and all 48 GacUI files byte for byte. The six retired headers have no remaining references in the checked source files or Visual Studio projects. The changed lexer, reflection and parser test files also passed Clang-Tidy checks for dangling handles, invalid memory operations and capturing coroutine lambdas on Windows.

The port import scripts pull the complete current snapshot, including parser and Workflow files that had been behind their producers. The iGac script changed 12 files and the wGac script changed 13. For each port, I verified 24 dependencies and 24 GacUI files using the script's line endings, then compared the Git blobs with those bytes. Both `syncProj.sh` runs stopped before changing application sources because `make` was unavailable for CppMerge. I restored the generated CppMerge makefile and verified all nine generator inputs against their pre-run hashes. This Windows host has no Linux distribution under WSL and no container runtime for the Wayland build.

After restoring the original depth of list destruction, the GacUI x64 executable still reserved 1 MiB of stack. CDB reached the last scroll in `MakeInvisibleItems`, continued to `UpdateVisibleItems` and finished all 95 cases in the selected file.

The saved x64 filter listed 26 source files, including four editor key helpers. It passed 22/22 files and 552/552 cases. I temporarily added the 78 skipped files, ran all 100 files and verified the debugger settings were restored byte for byte. The full run restored the compiler snapshots whose assignments were reordered by the filtered runs. Both architectures passed all 2,034 cases. All case output matched after accounting for `system::Int64` and `system::Int32` in two expected diagnostics in `<GacUI repo>/Test/GacUISrc/UnitTest/TestResource.cpp`. Both builds reported two C4566 warnings for Unicode characters in the existing assertion at `<GacUI repo>/Test/GacUISrc/UnitTest/TestRemote_Caret.cpp` line 88. The assertion passed on both platforms. All 12 metadata files matched their original hashes.

Three asynchronous file-dialog tests produced 31 changed snapshot files after Win32 verification. I resolved the identifiers in every changed frame and compared the element descriptions, tree order and geometry. All 2,957 nodes across 22 changed frames matched. In `CreateAndDelete` and `DeleteFailures`, replaying the 63 and 32 protocol steps yielded the same trees and command sequences after mapping identifiers. In `ScrollResetOnNavigation`, the same six saved frames spanned 29 steps on x64, 30 on Win32 and 31 in the baseline. The x64 intermediate layouts and rendering commands all occurred in the baseline or the previous Windows run. The 11 Win32 files matched that run at `a8de3d06a` exactly. I restored the reviewed outputs and verified that only the four generated import files remained changed.

Each count gives passed files and cases over the number selected. The import checks compared each file with its producer after CodePack. Tests ran in Debug on Windows unless indicated. The Debug logs had no CRT leak reports.

| Repository | Import files | Verification |
|---|---:|---|
| VlppOS | 4 | x64 UnitTest 16/16 files and 322/322 cases. The HTTP tests retried wildcard bindings on localhost after access was denied and ran successfully. |
| VlppRegex | 10 | x64 UnitTest 14/14 files and 359/359 cases. A copied cursor and the original consumed the same edited lookahead with matching positions and one callback. |
| VlppReflection | 12 | On both Win32 and x64, Metadata_Generate 3/3 and 175/175, Metadata_Test 4/4 and 183/183, UnitTest 9/9 and 63/63. The repeated enumeration test passed and all four metadata pairs matched byte for byte. |
| VlppParser | 14 | x64 UnitTest 3/3 and 131/131. Generated, metadata-only and reflection tests each passed 3/3 and 48/48. The walker opened independent readers and reset successfully. All five Syngram logs matched after restoring the custom comparer partition order. |
| VlppParser2 | 14 | The 12 x64 projects passed 51/51 files and 3,175/3,175 cases combined, including 1,201 C++ and 861 Workflow cases. No parser baselines changed. TypeScript checked 113 JSON, 15 XML and 860 Workflow files. The initial build logged LNK4075 for `/INCREMENTAL` with `/LTCG` in BuiltInTest_Compiler. |
| Workflow | 18 | In Release on each architecture, LibraryTest 3/3 and 21/21, metadata 1/1 and 2/2, compiler 6/6 and 874/874, RuntimeTest 4/4 and 286/286, and each of CppTest, Metaonly and Reflection 4/4 and 252/252. Both Debug and Release matched 127/127 stdio results on each architecture, with only the three listed shared-memory fixtures excluded. TypeScript checked both sets of 130 RPC schemas. |
| GacUI | 24 | Debug Win32 and x64 each passed 100/100 files and 2,034/2,034 cases. Both metadata generators and the x64 reload test passed. |
| iGac | 48 | The import passed, including 11 CRLF files. On Windows, `build.sh` stopped at the required Apple Network framework in `<iGac repo>/MacShared/CMakeLists.txt`. The macOS test applications could not run. |
| wGac | 48 | The import passed, including 22 CRLF files. On Windows, `build.sh` could not find `pkg-config` in `<wGac repo>/WGacShared/CMakeLists.txt`. The Linux Wayland test applications could not run. |
