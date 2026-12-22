# !!!LEARNING!!!

# Orders

- Preserve native and Wasm semantics inside shared Linux implementations [1]
- Use only the access guarantees of the current sequence [1]
- Keep caching explicit for repeatable queries [1]
- Keep coroutine ownership in the query and its readers [1]

# Refinements

## Preserve native and Wasm semantics inside shared Linux implementations

`Source/Primitives/DateTime.Linux.cpp` and `Source/UnitTest/UnitTest.Linux.cpp` serve native GCC/Clang and Wasm through positive guards. Keep the small date/time encoding and timezone differences explicit. `Source/Strings/Conversion.Linux.cpp` retains native locale-based conversion, while `Source/Strings/Conversion.Wasm.cpp` implements locale-independent UTF-8; do not replace the Wasm conversion merely because the SDK offers multibyte functions. `Source/Console.Wasm.cpp` stays separate for the JavaScript bridge.

## Use only the access guarantees of the current sequence

In `<Vlpp repo>/Source/Collections/Operation.h` and `<Vlpp repo>/Source/Collections/OperationCopyFrom.h`, use static information first. For an erased source, check each operand once when indexed or ordered access saves work. A filter can change the count and a projection can change the order. Preserve their callbacks. For a single-pass copy into an array, accumulate the destination values in a temporary list and transfer its storage after reading the source. This also keeps the original array valid during a self-append.

## Keep caching explicit for repeatable queries

In `<Vlpp repo>/Source/Collections/Operation.h`, let `Repeat` reopen an ordinary computation on each pass. Preserve indexed storage and any replay state the source already owns. Callers can choose `Evaluate(true).Repeat(k)` for a finite snapshot. Silently caching a computed first pass changes later callbacks and exceptions.

## Keep coroutine ownership in the query and its readers

Use `CoroutineEnumerable<T>` in `<Vlpp repo>/Source/Collections/OperationEnumerable.h` for computed queries. Keep coroutine state out of the ordinary collection interface. Public and internal readers must both retain the factory closure. A direct `co_yield` result needs one shared producer with stable storage for the requested prefix and a saved terminal exception. Give each reader its own position. When the source arrives as `Ptr<const IEnumerable<T>>`, preserve its owner and evaluation flag.
