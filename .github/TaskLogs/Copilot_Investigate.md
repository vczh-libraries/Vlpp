# !!!INVESTIGATE!!!

# PROBLEM DESCRIPTION

let’s do this, so we can eliminate EnumerableSource, and now we also have CoroutineEnumerable.That was actually my point. This time you only need to run Debug x64 for all repos testing

# TEST [CONFIRMED]

At `6ae10d2`, check where the source abstraction enters the collection interface. Look for an enumerable that can return a new suspended coroutine reader on each call to `CreateEnumerator()`. Run the existing Debug x64 suite and keep its complete file and case selection as a reference.

Exercise the proposed public enumerable both as an operator factory and as the return type of a function using `co_yield`. Check creation, suspension, independent readers and callback counts, including a reader whose source has gone out of scope. Verify that an early exit releases a suspended frame and that a completed or failed producer is destroyed once. Check replay, temporary queries erased to an enumerable reference, borrowing, retained owners and the indexed and ordered paths.

The result must remove `EnumerableSource` and its accessor from the code and generated headers, retain all previous cases and pass the expanded suite without a CRT leak report. Regenerate affected releases, compare each downstream import to its producer and test only Debug x64. Keep Document and the separate Release repository out of scope.

The original Debug x64 wrapper run passed 32/32 files and 495/495 cases without warnings, skipped files or a leak report. At that revision `<Vlpp repo>/Source/Collections/Interfaces.h` exposed a collection pointer, a callable returning an internal stream and an evaluation flag through `EnumerableSource<T>`. Both the linear and associative collections had to override its accessor. The coroutine stream in `<Vlpp repo>/Source/Collections/OperationEnumerable.h` did not implement the enumerator interface. A second class in `<Vlpp repo>/Source/Collections/Operation.h` adapted the stream to an enumerator. There was no public `CoroutineEnumerable<T>`.

`<Vlpp repo>/Source/Collections/OperationForEach.h` and the collection reader in `<Vlpp repo>/Source/Collections/OperationEnumerable.h` delete the returned enumerator. Returning a pointer to a promise embedded in a frame would violate that ownership contract.
