# !!!INVESTIGATE!!!

# PROBLEM DESCRIPTION

let’s do this, so we can eliminate EnumerableSource, and now we also have CoroutineEnumerable.That was actually my point. This time you only need to run Debug x64 for all repos testing

# TEST [CONFIRMED]

At `6ae10d2`, check where the source abstraction enters the collection interface. Look for an enumerable that can return a new suspended coroutine reader on each call to `CreateEnumerator()`. Run the existing Debug x64 suite and keep its complete file and case selection as a reference.

Exercise the proposed public enumerable both as an operator factory and as the return type of a function using `co_yield`. Check creation, suspension, independent readers and callback counts, including a reader whose source has gone out of scope. Verify that an early exit releases a suspended frame and that a completed or failed producer is destroyed once. Check replay, temporary queries erased to an enumerable reference, borrowing, retained owners and the indexed and ordered paths.

The result must remove `EnumerableSource` and its accessor from the code and generated headers, retain all previous cases and pass the expanded suite without a CRT leak report. Regenerate affected releases, compare each downstream import to its producer and test only Debug x64. Keep Document and the separate Release repository out of scope.

The original Debug x64 wrapper run passed 32/32 files and 495/495 cases without warnings, skipped files or a leak report. At that revision `<Vlpp repo>/Source/Collections/Interfaces.h` exposed a collection pointer, a callable returning an internal stream and an evaluation flag through `EnumerableSource<T>`. Both the linear and associative collections had to override its accessor. The coroutine stream in `<Vlpp repo>/Source/Collections/OperationEnumerable.h` did not implement the enumerator interface. A second class in `<Vlpp repo>/Source/Collections/Operation.h` adapted the stream to an enumerator. There was no public `CoroutineEnumerable<T>`.

`<Vlpp repo>/Source/Collections/OperationForEach.h` and the collection reader in `<Vlpp repo>/Source/Collections/OperationEnumerable.h` delete the returned enumerator. Returning a pointer to a promise embedded in a frame would violate that ownership contract.

# PROPOSALS

- No.1 Make the coroutine return object an enumerator and share its factory through an enumerable

## No.1 Make the coroutine return object an enumerator and share its factory through an enumerable

`CoroutineEnumerator<T>` implements `IEnumerator<T>` and owns a suspended frame. Each call to `CoroutineEnumerable<T>::CreateEnumerator()` invokes the factory. The first call to `Next()` enters the coroutine body. A public reader also keeps the factory alive so the closure of a coroutine lambda can outlive its enumerable. Operators pass their arguments by value to a fresh frame on every traversal.

A directly returned coroutine already has a producer at the time the caller receives the query. Both return types share the same replay design for this case. The enumerable holds the state through a counted pointer, the state owns the producer frame and the promise borrows the state. This keeps the cache alive after completion and allows abandonment without a reference cycle.

### CODE CHANGE

- Remove the source record and its accessor from `<Vlpp repo>/Source/Collections/Interfaces.h`, `<Vlpp repo>/Source/Collections/List.h` and `<Vlpp repo>/Source/Collections/Dictionary.h`. Leave ordinary collections independent of coroutine support.
- Define the public coroutine types and the frame and replay support in `<Vlpp repo>/Source/Collections/OperationEnumerable.h`. Use a shared coroutine enumerable for computed queries. Keep borrowed storage visible to indexed and ordered operations. Retain pointer-owned storage in the factory and each reader. Recognize query definitions behind an enumerable reference without exposing a borrowed collection to reflection as a writable object.
- Update the operator factories in `<Vlpp repo>/Source/Collections/Operation.h`. Preserve the internal path that consumes a coroutine by value. Copy the operator arguments into each frame before suspension.
- Add lifetime and traversal cases to `<Vlpp repo>/Test/Source/TestList_LoopFrom_LazyList.cpp`. Compare the full Debug x64 selection with the original and check release generation and downstream imports in dependency order.
