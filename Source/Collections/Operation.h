/***********************************************************************
Author: Zihan Chen (vczh)
Licensed under https://github.com/vczh-libraries/License

Functions:
	CopyFrom(TargetContainer, SourceContainer)
	[T]			.Select(T->K) => [K]
	[T]			.Where(T->bool) => [T]
	[Ptr<T>]	.Cast<K>() => [Ptr<K>]
	[Ptr<T>]	.FindType<K>() => [Ptr<K>]
	[T]			.OrderBy(T->T->std::strong_ordering) => [T]
	[T]			.OrderByKey(T->U) => [T]
	[T]			.OrderBySelf() => [T]

	[T]			.Aggregate(T->T->T) => T
	[T]			.Aggregate(T, T->T->T) => T
	[T]			.All(T->bool) => bool
	[T]			.Any(T->bool) => bool
	[T]			.Max() => T
	[T]			.Min() => T
	[T]			.First() => T
	[T]			.First(T) => T
	[T]			.Last() => T
	[T]			.Last(T) => T
	[T]			.Count() => vint
	[T]			.IsEmpty() => bool

	[T]			.Concat([T]) => [T]				(evaluated)
	[T]			.Take(vint) => [T]				(evaluated)
	[T]			.Skip(vint) => [T]				(evaluated)
	[T]			.Repeat(vint) => [T]			(evaluated)
	[T]			.Distinct() => [T]
	[T]			.Reverse() => [T]				(evaluated)

	[T]			.Pairwise([K]) => [(T,K)]		(evaluated)
	[T]			.Intersect([T]) => [T]
	[T]			.Except([T]) => [T]
	[T]			.Union([T]) => [T]

	[T]			.Evaluate() => [T]
	[T]			.SelectMany(T->[K]) => [K]
	[T]			.GroupBy(T->K) => [(K, [T])]

	(evaluated) means the lazy list is evaluated when all sources are evaluated

	From(begin, end) => [T]
	From(array) => [T]
	Range(start, count) => [vint]

	for (auto x : xs);
	for (auto [x, i] : indexed(xs));
***********************************************************************/

#ifndef VCZH_COLLECTIONS_OPERATION
#define VCZH_COLLECTIONS_OPERATION

#include "OperationCopyFrom.h"
#include "OperationString.h"
#include "OperationForEach.h"

namespace vl
{
	namespace collections
	{

/***********************************************************************
LazyList
***********************************************************************/

		/// <summary>A lazy evaluated container with rich operations. <see cref="From`*"/> is useful to create lazy list from arrays or containers.</summary>
		/// <typeparam name="T">The type of elements.</typeparam>
		/// <remarks>
		/// <p>A lazy list is usually created directly from a container source, or from a calculation on a source.</p>
		/// <p>Each traversal of an ordinary query runs its filters and projections independently.</p>
		/// <p>A function returning a lazy list with co_yield runs once. Readers share the values yielded so far and keep independent positions.</p>
		/// <p>Containers, buffers and references borrowed by a query must live through its traversal.</p>
		/// <p>
		/// If this lazy list needs to be used after the source is deleted,
		/// you are recommended to use [F:vl.collections.LazyList`1.Evaluate], <b>with forceCopy set to true</b>.
		/// </p>
		/// <p>This copies values. References inside a value still borrow their original objects.</p>
		/// </remarks>
		template<typename T>
		class LazyList : public EnumerableBase<T>
		{
		protected:
			friend struct randomaccess_internal::CollectionView<T>;
			using TInput = const T&;

			EnumerableSource<T>				source = { nullptr, {}, true };

		public:
			struct promise_type;

			/// <summary>Create an empty lazy list.</summary>
			LazyList() = default;

			/// <summary>Create a query from a source that can make independent readers.</summary>
			explicit LazyList(EnumerableSource<T> _source)
				: source(std::move(_source))
			{
			}

			/// <summary>Borrow a collection or retain a query's definition.</summary>
			LazyList(const IEnumerable<T>& enumerable)
				: source(enumerable.GetEnumerableSource())
			{
			}

			/// <summary>Share the definition of another query.</summary>
			LazyList(const LazyList<T>& lazyList)
				: source(lazyList.source)
			{
			}

			LazyList(LazyList<T>&& lazyList)
				: source(std::move(lazyList.source))
			{
				lazyList.source = { nullptr, {}, true };
			}

			/// <summary>Keep the container alive for the query and each of its readers.</summary>
			template<typename C>
				requires std::is_convertible_v<C*, const IEnumerable<T>*>
			LazyList(Ptr<C> container);

			LazyList<T>& operator=(const LazyList<T>& lazyList)
			{
				source = lazyList.source;
				return *this;
			}

			LazyList<T>& operator=(LazyList<T>&& lazyList)
			{
				if (this != &lazyList)
				{
					source = std::move(lazyList.source);
					lazyList.source = { nullptr, {}, true };
				}
				return *this;
			}

			EnumerableSource<T> GetEnumerableSource() const override
			{
				return source;
			}

			IEnumerator<T>* CreateEnumerator() const override;

			//-------------------------------------------------------

			/// <summary>Create a new lazy list with all elements transformed.</summary>
			/// <typeparam name="F">Type of the transformer.</typeparam>
			/// <returns>The created lazy list.</returns>
			/// <param name="f">The transformer.</param>
			/// <example><![CDATA[
			/// int main()
			/// {
			///     vint xs[] = {1, 2, 3, 4, 5};
			///     auto ys = From(xs).Select([](vint x){ return x * 2; });
			///     for (auto y : ys) Console::Write(itow(y) + L" ");
			/// }
			/// ]]></example>
			template<typename F>
			auto Select(F&& f) const -> LazyList<decltype(f(std::declval<TInput>()))>;

			/// <summary>Create a new lazy list with all elements filtered.</summary>
			/// <typeparam name="F">Type of the filter.</typeparam>
			/// <returns>The created lazy list.</returns>
			/// <param name="f">The filter.</param>
			/// <example><![CDATA[
			/// int main()
			/// {
			///     vint xs[] = {1, 2, 3, 4, 5};
			///     auto ys = From(xs).Where([](vint x){ return x % 2 == 0; });
			///     for (auto y : ys) Console::Write(itow(y) + L" ");
			/// }
			/// ]]></example>
			template<typename F>
			LazyList<T> Where(F&& f) const;

			/// <summary>Create a new lazy list with all elements casted to a new type.</summary>
			/// <typeparam name="U">The new type.</typeparam>
			/// <returns>The created lazy list.</returns>
			/// <remarks>
			/// The lazy list being casted contains elements of type [T:vl.Ptr`1].
			/// [F:vl.Ptr`1.Cast`1] is called on each elements.
			/// If some elements fail to cast, they become empty shared pointers.
			/// </remarks>
			template<typename U>
			LazyList<Ptr<U>> Cast() const;

			/// <summary>Create a new lazy list with only elements that successfully casted to a new type.</summary>
			/// <typeparam name="U">The new type.</typeparam>
			/// <returns>The created lazy list.</returns>
			/// <remarks>
			/// The lazy list being casted contains elements of type [T:vl.Ptr`1].
			/// [F:vl.Ptr`1.Cast`1] is called on each elements.
			/// If some elements fail to cast, they are eliminated from the result.
			/// </remarks>
			template<typename U>
			LazyList<Ptr<U>> FindType() const;

			/// <summary>Create a new lazy list with all elements sorted.</summary>
			/// <typeparam name="F">Type of the comparer.</typeparam>
			/// <returns>The created lazy list.</returns>
			/// <param name="f">
			/// The comparar for two elements returning std::(strong|weak|partial)_ordering.
			/// </param>
			/// <example><![CDATA[
			/// int main()
			/// {
			///     vint xs[] = {1, 2, 3, 4, 5};
			///     auto ys = From(xs).OrderBy([](vint x, vint y){ return x <=> y; });
			///     for (auto y : ys) Console::Write(itow(y) + L" ");
			/// }
			/// ]]></example>
			template<typename F>
			LazyList<T> OrderBy(F&& f) const;

			/// <summary>Create a new lazy list with all elements sorted.</summary>
			/// <returns>The created lazy list.</returns>
			/// <param name="f">
			/// The key retriver function. Comparing of two element a and b are defined as f(a)<=>f(b).
			/// </param>
			/// <example><![CDATA[
			/// int main()
			/// {
			///     vint xs[] = {1, 2, 3, 4, 5};
			///     auto ys = From(xs).OrderByKey([](vint a){ return -a; });
			///     for (auto y : ys) Console::Write(itow(y) + L" ");
			/// }
			/// ]]></example>
			template<typename F>
			LazyList<T> OrderByKey(F&& f) const;

			/// <summary>Create a new lazy list with all elements sorted.</summary>
			/// <returns>The created lazy list.</returns>
			/// <example><![CDATA[
			/// int main()
			/// {
			///     vint xs[] = {1, 2, 3, 4, 5};
			///     auto ys = From(xs).OrderBySelf();
			///     for (auto y : ys) Console::Write(itow(y) + L" ");
			/// }
			/// ]]></example>
			LazyList<T> OrderBySelf() const;

			//-------------------------------------------------------

			/// <summary>Aggregate a lazy list. It will crash if the lazy list is empty.</summary>
			/// <typeparam name="F">Type of the aggregator.</typeparam>
			/// <returns>The aggregated value.</returns>
			/// <param name="f">
			/// The aggregator.
			/// The first argument is the aggregated value of any prefix.
			/// The second argument is the element right after a prefix.
			/// Returns the aggregated value of the new prefix.
			/// For the first call, the first argument is the first element in the lazy list.
			/// </param>
			/// <example><![CDATA[
			/// int main()
			/// {
			///     vint xs[] = {1, 2, 3, 4, 5};
			///     auto ys = From(xs).Aggregate([](vint x, vint y){ return x + y; });
			///     Console::WriteLine(itow(ys));
			/// }
			/// ]]></example>
			template<typename F>
			T Aggregate(F&& f) const;

			/// <summary>Aggregate a lazy list.</summary>
			/// <typeparam name="I">Type of the initial value.</typeparam>
			/// <typeparam name="F">Type of the aggregator.</typeparam>
			/// <returns>The aggregated value.</returns>
			/// <param name="init">The aggregated value defined for the empty prefix.</param>
			/// <param name="f">
			/// The aggregator.
			/// The first argument is the aggregated value of any prefix.
			/// The second argument is the element right after a prefix.
			/// Returns the aggregated value of the new prefix.
			/// </param>
			/// <example><![CDATA[
			/// int main()
			/// {
			///     vint xs[] = {1, 2, 3, 4, 5};
			///     auto ys = From(xs).Aggregate(1, [](vint x, vint y){ return x * y; });
			///     Console::WriteLine(itow(ys));
			/// }
			/// ]]></example>
			template<typename I, typename F>
			I Aggregate(I init, F&& f) const;

			/// <summary>Test if all elements in the lazy list satisfy a filter.</summary>
			/// <typeparam name="F">Type of the filter.</typeparam>
			/// <returns>Returns true if all elements satisfy the filter.</returns>
			/// <param name="f">The filter.</param>
			/// <example><![CDATA[
			/// int main()
			/// {
			///     vint xs[] = {1, 2, 3, 4, 5};
			///     auto ys = From(xs).All([](vint x){ return x % 2 == 0; });
			///     Console::WriteLine(ys ? L"All numbers are even" : L"Not all numbers are even");
			/// }
			/// ]]></example>
			template<typename F>
			bool All(F&& f) const;

			/// <summary>Test if any elements in the lazy list satisfy a filter.</summary>
			/// <typeparam name="F">Type of the filter.</typeparam>
			/// <returns>Returns true if there is at least one element satisfies the filter.</returns>
			/// <param name="f">The filter.</param>
			/// <example><![CDATA[
			/// int main()
			/// {
			///     vint xs[] = {1, 2, 3, 4, 5};
			///     auto ys = From(xs).Any([](vint x){ return x % 2 == 0; });
			///     Console::WriteLine(ys ? L"There are even numbers" : L"There is no even number");
			/// }
			/// ]]></example>
			template<typename F>
			bool Any(F&& f) const;

			/// <summary>Get the maximum value in the lazy list. It will crash if the lazy list is empty.</summary>
			/// <returns>The maximum value.</returns>
			/// <example><![CDATA[
			/// int main()
			/// {
			///     vint xs[] = {1, 2, 3, 4, 5};
			///     auto ys = From(xs).Max();
			///     Console::WriteLine(itow(ys));
			/// }
			/// ]]></example>
			T Max() const;

			/// <summary>Get the minimum value in the lazy list. It will crash if the lazy list is empty.</summary>
			/// <returns>The minimum value.</returns>
			/// <example><![CDATA[
			/// int main()
			/// {
			///     vint xs[] = {1, 2, 3, 4, 5};
			///     auto ys = From(xs).Min();
			///     Console::WriteLine(itow(ys));
			/// }
			/// ]]></example>
			T Min() const;

			/// <summary>Get the first value in the lazy list. It will crash if the lazy list is empty.</summary>
			/// <returns>The first value.</returns>
			T First() const;

			/// <summary>Get the first value in the lazy list.</summary>
			/// <returns>The first value. If the lazy list is empty, the argument is returned.</returns>
			/// <param name="defaultValue">The argument to return if the lazy list is empty.</param>
			T First(T defaultValue) const;

			/// <summary>Get the last value in the lazy list. It will crash if the lazy list is empty.</summary>
			/// <returns>The last value.</returns>
			T Last() const;

			/// <summary>Get the last value in the lazy list.</summary>
			/// <returns>The last value. If the lazy list is empty, the argument is returned.</returns>
			/// <param name="defaultValue">The argument to return if the lazy list is empty.</param>
			T Last(T defaultValue) const;

			/// <summary>Get the number of elements in the lazy list.</summary>
			/// <returns>The number of elements.</returns>
			vint Count() const;

			/// <summary>Test if the lazy list is empty.</summary>
			/// <returns>Returns true if the lazy list is empty.</returns>
			bool IsEmpty() const;

			//-------------------------------------------------------

			/// <summary>Create a new lazy list containing elements of the two container in order.</summary>
			/// <returns>The created lazy list.</returns>
			/// <param name="remains">Elements to be appended.</param>
			/// <example><![CDATA[
			/// int main()
			/// {
			///     vint xs[] = {1, 2, 3, 4, 5};
			///     vint ys[] = {6, 7, 8, 9, 10};
			///     auto zs = From(xs).Concat(From(ys));
			///     for (auto z : zs) Console::Write(itow(z) + L" ");
			/// }
			/// ]]></example>
			LazyList<T> Concat(const IEnumerable<T>& remains) const;

			/// <summary>Create a new lazy list with a prefix of the lazy list.</summary>
			/// <returns>The created lazy list.</returns>
			/// <param name="count">The size of the prefix.</param>
			/// <example><![CDATA[
			/// int main()
			/// {
			///     vint xs[] = {1, 2, 3, 4, 5};
			///     auto ys = From(xs).Take(3);
			///     for (auto y : ys) Console::Write(itow(y) + L" ");
			/// }
			/// ]]></example>
			LazyList<T> Take(vint count) const;

			/// <summary>Create a new lazy list with a postfix of the lazy list.</summary>
			/// <returns>The created lazy list.</returns>
			/// <param name="count">The number of elements to skip.</param>
			/// <example><![CDATA[
			/// int main()
			/// {
			///     vint xs[] = {1, 2, 3, 4, 5};
			///     auto ys = From(xs).Skip(3);
			///     for (auto y : ys) Console::Write(itow(y) + L" ");
			/// }
			/// ]]></example>
			LazyList<T> Skip(vint count) const;

			/// <summary>Create a new lazy list with several copies of the lazy list in order.</summary>
			/// <returns>The created lazy list.</returns>
			/// <param name="count">The number of passes.</param>
			/// <remarks>Each pass runs the source query again. Use Evaluate(true) before Repeat to compute the values once.</remarks>
			/// <example><![CDATA[
			/// int main()
			/// {
			///     vint xs[] = {1, 2, 3, 4, 5};
			///     auto ys = From(xs).Repeat(3);
			///     for (auto y : ys) Console::Write(itow(y) + L" ");
			/// }
			/// ]]></example>
			LazyList<T> Repeat(vint count) const;

			/// <summary>Create a new lazy list with duplicated elements removed in this lazy list.</summary>
			/// <returns>The created lazy list.</returns>
			/// <example><![CDATA[
			/// int main()
			/// {
			///     vint xs[] = {1, 2, 2, 3, 3, 3, 4, 4, 5};
			///     auto ys = From(xs).Distinct();
			///     for (auto y : ys) Console::Write(itow(y) + L" ");
			/// }
			/// ]]></example>
			LazyList<T> Distinct() const;

			/// <summary>Create a new lazy list with all elements in this lazy list in a reverse order.</summary>
			/// <returns>The created lazy list.</returns>
			/// <example><![CDATA[
			/// int main()
			/// {
			///     vint xs[] = {1, 2, 3, 4, 5};
			///     auto ys = From(xs).Reverse();
			///     for (auto y : ys) Console::Write(itow(y) + L" ");
			/// }
			/// ]]></example>
			LazyList<T> Reverse() const;

			//-------------------------------------------------------

			/// <summary>Create a new lazy list of pairs from elements from two containers.</summary>
			/// <typeparam name="U">Type of all elements in the second container.</typeparam>
			/// <returns>
			/// The created lazy list, which contains pairs of elements from two containers at the same position.
			/// If the two container have different sizes, the created lazy list has the size of the shorter one.
			/// </returns>
			/// <param name="remains">The second container.</param>
			/// <example><![CDATA[
			/// int main()
			/// {
			///     vint xs[] = {1, 2, 3, 4, 5, 6, 7};
			///     vint ys[] = {60, 70, 80, 90, 100};
			///     auto zs = From(xs).Pairwise(From(ys)).Select([](Pair<vint, vint> p){ return p.key + p.value; });
			///     for (auto z : zs) Console::Write(itow(z) + L" ");
			/// }
			/// ]]></example>
			template<typename U>
			LazyList<Pair<T, U>> Pairwise(const IEnumerable<U>& remains) const;

			/// <summary>Create a new lazy list with elements from the lazy list, which also appear in the second container.</summary>
			/// <returns>The created lazy list. Elements in the create lazy list is in the same order as in this lazy list.</returns>
			/// <param name="remains">The second container.</param>
			/// <example><![CDATA[
			/// int main()
			/// {
			///     vint xs[] = {1, 2, 3, 4, 5};
			///     vint ys[] = {3, 4, 5, 6, 7};
			///     auto zs = From(xs).Intersect(From(ys));
			///     for (auto z : zs) Console::Write(itow(z) + L" ");
			/// }
			/// ]]></example>
			LazyList<T> Intersect(const IEnumerable<T>& remains) const;

			/// <summary>Create a new lazy list with elements from the lazy list, which do not appear in the second container.</summary>
			/// <returns>The created lazy list. Elements in the create lazy list is in the same order as in this lazy list.</returns>
			/// <param name="remains">The second container.</param>
			/// <example><![CDATA[
			/// int main()
			/// {
			///     vint xs[] = {1, 2, 3, 4, 5};
			///     vint ys[] = {3, 4, 5, 6, 7};
			///     auto zs = From(xs).Except(From(ys));
			///     for (auto z : zs) Console::Write(itow(z) + L" ");
			/// }
			/// ]]></example>
			LazyList<T> Except(const IEnumerable<T>& remains) const;

			/// <summary>Create a new lazy list with elements in two containers. Duplicated elements will be removed.</summary>
			/// <returns>The created lazy list.</returns>
			/// <param name="remains">The second container.</param>
			/// <example><![CDATA[
			/// int main()
			/// {
			///     vint xs[] = {1, 2, 3, 4, 5};
			///     vint ys[] = {3, 4, 5, 6, 7};
			///     auto zs = From(xs).Union(From(ys));
			///     for (auto z : zs) Console::Write(itow(z) + L" ");
			/// }
			/// ]]></example>
			LazyList<T> Union(const IEnumerable<T>& remains) const;

			//-------------------------------------------------------

			/// <summary>Get an evaluated copy of this lazy list.</summary>
			/// <returns>
			/// The created lazy list.
			/// If this lazy list has been evaluated before, it returns a reference to this lazy list.
			/// If this lazy list has not been evaluated before, it go through this lazy list and copy all values.
			/// </returns>
			/// <param name="forceCopy">Set to true to force copying values, regardless of whether this lazy list is evaluated or not.</param>
			/// <remarks>
			/// <p>"Evaluated" means reading from this lazy list cause no extra calculation.</p>
			/// <p>In most of the cases, the created lazy list relies on its source.</p>
			/// <p>For example, a lazy list can be created from a reference to a <see cref="List`*"/>, or from an array on stack.</p>
			/// <p>If this list or array is deleted, then iterating the created lazy list will crash.</p>
			/// <p>By calling the Evaluate function <b>with forceCopy set to true</b>, a new lazy list is created, with all values cached in it.</p>
			/// <p>References stored inside copied values still require their referents to remain alive.</p>
			/// </remarks>
			LazyList<T> Evaluate(bool forceCopy = false) const;

			/// <summary>Create a new lazy list, whose elements are from transformed elements in this lazy list.</summary>
			/// <typeparam name="F">Type of the transformer.</typeparam>
			/// <returns>The created lazy list.</returns>
			/// <param name="f">
			/// The transformer.
			/// The first argument is any element in this lazy list.
			/// Returns the transformed lazy list from this argument.
			/// </param>
			/// <example><![CDATA[
			/// int main()
			/// {
			///     vint xs[] = {1, 2, 3, 4, 5};
			///     auto ys = From(xs).SelectMany([](vint x)
			///     {
			///         vint factors[] = {1, 10, 100};
			///         return From(factors).Select([=](vint f){ return f * x; }).Evaluate(true);
			///     });
			///     for (auto y : ys) Console::Write(itow(y) + L" ");
			/// }
			/// ]]></example>
			template<typename F>
			auto SelectMany(F&& f) const -> LazyList<typename std::remove_cvref_t<decltype(f(std::declval<TInput>()))>::ElementType>;

			/// <summary>Create a new lazy list, with elements from this lazy list grouped by a key function.</summary>
			/// <typeparam name="F">Type of the key function.</typeparam>
			/// <returns>The created lazy list.</returns>
			/// <param name="f">
			/// The key function.
			/// The first argument is any element in this lazy list.
			/// Returns a key calculated from this argument.
			/// Elements that have the same key will be grouped together.
			/// </param>
			/// <example><![CDATA[
			/// int main()
			/// {
			///     vint xs[] = {1, 2, 3, 4, 5, 6, 7, 8, 9};
			///     auto ys = From(xs).GroupBy([](vint x){ return x % 3; });
			///     using TY = Pair<vint, LazyList<vint>>;
			///     for (auto y : ys)
			///     {
			///         Console::Write(itow(y.key) + L":");
			///         for (auto z : y.value) Console::Write(L" " + itow(z));
			///         Console::WriteLine(L"");
			///     }
			/// }
			/// ]]></example>
			template<typename F>
			auto GroupBy(F&& f) const -> LazyList<Pair<decltype(f(std::declval<TInput>())), LazyList<T>>>;
		};
	}
}

/***********************************************************************
Coroutine support
***********************************************************************/

namespace vl::collections::operation_internal
{
	// Internal operators consume frames by value. Only a caller of the public
	// enumeration interface needs a separately allocated reader.
	template<typename T>
	class StreamEnumerator : public Object, public virtual IEnumerator<T>
	{
	private:
		Stream<T>							stream;
		bool								evaluated;
		const T*							current = nullptr;
		vint								index = -1;

	public:
		StreamEnumerator(Stream<T> _stream, bool _evaluated)
			: stream(std::move(_stream))
			, evaluated(_evaluated)
		{
		}

		const T& Current() const override
		{
			return *current;
		}

		vint Index() const override
		{
			return index;
		}

		bool Next() override
		{
			current = stream.Next();
			if (!current) return false;
			index++;
			return true;
		}

		bool Evaluated() const override
		{
			return evaluated;
		}
	};

	// The factory is not a coroutine. Its captures are copied into parameters
	// before the operator suspends, even if the query is a temporary.
	template<typename T, typename ...TArgs>
	LazyList<T> Generate(bool evaluated, Stream<T>(*operation)(TArgs...), std::type_identity_t<TArgs>... args)
	{
		auto factory = [operation, ...args = std::move(args)]()
		{
			return operation(args...);
		};
		return LazyList<T>(EnumerableSource<T>{ nullptr, std::move(factory), evaluated });
	}

	// A direct coroutine call has exactly one producer. Blocks keep Current()
	// stable when another reader extends the shared prefix.
	template<typename T>
	struct Replay
	{
		using Producer = typename LazyList<T>::promise_type;

		PushOnlyAllocator<Nullable<T>>		values{ 32 };
		vint								count = 0;
		Frame<Producer>						frame;

		static Stream<T> Read(Ptr<Replay> replay)
		{
			vint index = 0;
			while (index < replay->count || replay->frame.Next())
			{
				co_yield replay->values.Get(index++)->Value();
			}
		}
	};
}

namespace vl::collections
{
	template<typename T>
	struct LazyList<T>::promise_type : operation_internal::Promise
	{
		using Replay = operation_internal::Replay<T>;

		Replay*								replay = nullptr;

		LazyList<T> get_return_object()
		{
			auto state = Ptr(new Replay);
			replay = state.Obj();
			auto result = operation_internal::Generate(false, Replay::Read, std::move(state));
			replay->frame = std::coroutine_handle<promise_type>::from_promise(*this);
			return result;
		}

		std::suspend_always yield_value(T value)
		{
			*replay->values.Create() = std::move(value);
			replay->count++;
			return {};
		}
	};
}

/***********************************************************************
Streaming operators
***********************************************************************/

namespace vl::collections::operation_internal
{
	using randomaccess_internal::CollectionView;

	template<typename T>
	Stream<T> RangeValues(T start, T count)
	{
		for (T i = 0; i < count; i++)
		{
			co_yield T(start + i);
		}
	}

	template<typename T, typename I>
	Stream<T> IteratorValues(I first, I last)
	{
		for (; first != last; ++first)
		{
			co_yield *first;
		}
	}

	template<typename T, typename C>
	Stream<T> OwnedValues(Ptr<C> container)
	{
		CollectionView<T> view(*container.Obj());
		auto reader = view.Read();
		while (auto item = reader.Next())
		{
			co_yield *item;
		}
	}

	template<typename T, typename U, typename F>
	Stream<U> Select(LazyList<T> input, F selector)
	{
		CollectionView<T> view(input);
		auto reader = view.Read();
		while (auto item = reader.Next())
		{
			co_yield selector(*item);
		}
	}

	template<typename T, typename F>
	Stream<T> Where(LazyList<T> input, F predicate)
	{
		CollectionView<T> view(input);
		auto reader = view.Read();
		while (auto item = reader.Next())
		{
			if (predicate(*item)) co_yield *item;
		}
	}

	template<typename T>
	Stream<T> Concat(LazyList<T> first, LazyList<T> second)
	{
		LazyList<T>* inputs[] = { &first, &second };
		for (auto input : inputs)
		{
			CollectionView<T> view(*input);
			auto reader = view.Read();
			while (auto item = reader.Next())
			{
				co_yield *item;
			}
		}
	}

	template<typename T>
	Stream<T> Take(LazyList<T> input, vint count)
	{
		if (count <= 0) co_return;
		CollectionView<T> view(input);
		auto reader = view.Read();
		while (count-- > 0)
		{
			auto item = reader.Next();
			if (!item) co_return;
			co_yield *item;
		}
	}

	template<typename T>
	Stream<T> Skip(LazyList<T> input, vint count)
	{
		CollectionView<T> view(input);
		auto reader = view.Read();
		if (!reader.Skip(count)) co_return;
		while (auto item = reader.Next())
		{
			co_yield *item;
		}
	}

	template<typename T>
	Stream<T> Repeat(LazyList<T> input, vint count)
	{
		CollectionView<T> view(input);
		for (vint i = 0; i < count; i++)
		{
			if (view.array)
			{
				for (vint j = 0; j < view.array->Count(); j++)
				{
					co_yield view.array->Get(j);
				}
			}
			else
			{
				auto reader = view.Read();
				while (auto item = reader.Next())
				{
					co_yield *item;
				}
			}
		}
	}

	template<typename T>
	Stream<T> Reverse(Ptr<List<T>> snapshot)
	{
		for (vint i = snapshot->Count(); i > 0; i--)
		{
			co_yield snapshot->Get(i - 1);
		}
	}

	template<typename T, typename U>
	Stream<Pair<T, U>> Pairwise(LazyList<T> first, LazyList<U> second)
	{
		CollectionView<T> left(first);
		CollectionView<U> right(second);
		auto a = left.Read();
		auto b = right.Read();
		while (!a.AtEnd() && !b.AtEnd())
		{
			auto x = a.Next();
			if (!x) co_return;
			auto y = b.Next();
			if (!y) co_return;
			co_yield Pair<T, U>(*x, *y);
		}
	}

	template<typename T, typename U, typename F>
	Stream<U> SelectMany(LazyList<T> input, F selector)
	{
		CollectionView<T> view(input);
		auto outer = view.Read();
		while (auto item = outer.Next())
		{
			auto&& values = selector(*item);
			CollectionView<U> inner(values);
			auto reader = inner.Read();
			while (auto value = reader.Next())
			{
				co_yield *value;
			}
		}
	}

	template<typename T, typename K, typename F>
	Stream<Pair<K, LazyList<T>>> GroupBy(LazyList<T> input, F selector)
	{
		List<K> keys;
		Dictionary<K, Ptr<List<T>>> groups;
		CollectionView<T> view(input);
		auto reader = view.Read();
		while (auto item = reader.Next())
		{
			auto key = selector(*item);
			auto index = groups.Keys().IndexOf(KeyType<K>::GetKeyValue(key));
			if (index == -1)
			{
				auto values = Ptr(new List<T>);
				values->Add(*item);
				keys.Add(key);
				groups.Add(key, std::move(values));
			}
			else
			{
				groups.Values()[index]->Add(*item);
			}
		}
		for (auto&& key : keys)
		{
			co_yield Pair<K, LazyList<T>>(key, groups[KeyType<K>::GetKeyValue(key)]);
		}
	}
}

/***********************************************************************
Set operators
***********************************************************************/

namespace vl::collections::operation_internal
{
	template<typename T>
	Ptr<List<T>> Snapshot(const CollectionView<T>& view)
	{
		auto items = Ptr(new List<T>);
		auto reader = view.Read();
		while (auto item = reader.Next())
		{
			items->Add(*item);
		}
		if (!view.Ordered() && items->Count() > 1)
		{
			Sort(&(*items.Obj())[0], items->Count());
		}
		return items;
	}

	// Ordered sequences only need the previous value. For other sources
	// remember which values were emitted, preserving first occurrence order.
	template<typename T>
	Stream<T> FilterSet(LazyList<T> input, Ptr<List<T>> lookup, bool intersect)
	{
		CollectionView<T> view(input);
		auto ordered = view.Ordered();
		auto reader = view.Read();
		SortedList<T> seen;
		Nullable<T> previous;
		vint index = 0;
		while (auto item = reader.Next())
		{
			if (ordered)
			{
				if (previous && (previous.Value() <=> *item) == 0) continue;
				previous = *item;
			}
			if (lookup)
			{
				bool found = false;
				if (ordered)
				{
					while (index < lookup->Count() && lookup->Get(index) < *item) index++;
					if (index == lookup->Count() && intersect) co_return;
					found = index < lookup->Count() && (lookup->Get(index) <=> *item) == 0;
				}
				else if (lookup->Count() > 0)
				{
					found = BinarySearchLambda(&lookup->Get(0), lookup->Count(), *item, index) != -1;
				}
				if (found != intersect) continue;
			}
			if (!ordered)
			{
				if (seen.Contains(KeyType<T>::GetKeyValue(*item))) continue;
				seen.Add(*item);
			}
			co_yield *item;
		}
	}

	template<typename T>
	Stream<T> Union(LazyList<T> first, LazyList<T> second)
	{
		CollectionView<T> left(first);
		CollectionView<T> right(second);
		auto leftOrdered = left.Ordered();
		auto rightOrdered = right.Ordered();
		auto merge = leftOrdered && rightOrdered;
		SortedList<T> seen;
		{
			auto reader = left.Read();
			Nullable<T> previous;
			while (auto item = reader.Next())
			{
				if (leftOrdered)
				{
					if (previous && (previous.Value() <=> *item) == 0) continue;
					previous = *item;
				}
				else if (seen.Contains(KeyType<T>::GetKeyValue(*item))) continue;
				if (!merge) seen.Add(*item);
				co_yield *item;
			}
		}

		auto reader = right.Read();
		if (merge)
		{
			// Both inputs are ordered and indexed. Read the left prefix again
			// to discard duplicates without keeping a separate set.
			auto prefix = left.Read();
			auto match = prefix.Next();
			Nullable<T> previous;
			while (auto item = reader.Next())
			{
				if (previous && (previous.Value() <=> *item) == 0) continue;
				previous = *item;
				while (match && *match < *item) match = prefix.Next();
				if (match && (*match <=> *item) == 0) continue;
				co_yield *item;
			}
		}
		else
		{
			Nullable<T> previous;
			while (auto item = reader.Next())
			{
				if (rightOrdered)
				{
					if (previous && (previous.Value() <=> *item) == 0) continue;
					previous = *item;
				}
				if (seen.Contains(KeyType<T>::GetKeyValue(*item))) continue;
				if (!rightOrdered) seen.Add(*item);
				co_yield *item;
			}
		}
	}
}

/***********************************************************************
LazyList
***********************************************************************/

namespace vl::collections
{
	template<typename T>
	template<typename C>
		requires std::is_convertible_v<C*, const IEnumerable<T>*>
	LazyList<T>::LazyList(Ptr<C> container)
	{
		source = container->GetEnumerableSource();
		source.factory = [container = std::move(container)]()
		{
			return operation_internal::OwnedValues<T, C>(container);
		};
	}

	template<typename T>
	IEnumerator<T>* LazyList<T>::CreateEnumerator() const
	{
		if (source.factory) return new operation_internal::StreamEnumerator<T>(source.factory(), source.evaluated);
		if (source.collection) return source.collection->CreateEnumerator();
		return new EmptyEnumerator<T>;
	}

	template<typename T>
	template<typename F>
	auto LazyList<T>::Select(F&& f) const -> LazyList<decltype(f(std::declval<TInput>()))>
	{
		using U = decltype(f(std::declval<TInput>()));
		return operation_internal::Generate(false, operation_internal::Select<T, U, std::decay_t<F>>, *this, std::forward<F>(f));
	}

	template<typename T>
	template<typename F>
	LazyList<T> LazyList<T>::Where(F&& f) const
	{
		return operation_internal::Generate(false, operation_internal::Where<T, std::decay_t<F>>, *this, std::forward<F>(f));
	}

	template<typename T>
	template<typename U>
	LazyList<Ptr<U>> LazyList<T>::Cast() const
	{
		return Select([](const T& item) { return item.template Cast<U>(); });
	}

	template<typename T>
	template<typename U>
	LazyList<Ptr<U>> LazyList<T>::FindType() const
	{
		return Cast<U>().Where([](const Ptr<U>& item) { return item; });
	}

	template<typename T>
	template<typename F>
	LazyList<T> LazyList<T>::OrderBy(F&& f) const
	{
		auto sorted = Ptr(new List<T>);
		CopyFrom(*sorted.Obj(), *this);
		if (sorted->Count() > 1)
		{
			SortLambda(&(*sorted.Obj())[0], sorted->Count(), f);
		}
		return sorted;
	}

	template<typename T>
	template<typename F>
	LazyList<T> LazyList<T>::OrderByKey(F&& f) const
	{
		return OrderBy([&f](const T& a, const T& b) { return f(a) <=> f(b); });
	}

	template<typename T>
	LazyList<T> LazyList<T>::OrderBySelf() const
	{
		return operation_internal::Snapshot(randomaccess_internal::CollectionView<T>(*this));
	}

	template<typename T>
	template<typename F>
	T LazyList<T>::Aggregate(F&& f) const
	{
		return randomaccess_internal::CollectionView<T>(*this).Aggregate(f);
	}

	template<typename T>
	template<typename I, typename F>
	I LazyList<T>::Aggregate(I init, F&& f) const
	{
		randomaccess_internal::CollectionView<T> view(*this);
		auto reader = view.Read();
		while (auto item = reader.Next())
		{
			init = f(init, *item);
		}
		return init;
	}

	template<typename T>
	template<typename F>
	bool LazyList<T>::All(F&& f) const
	{
		randomaccess_internal::CollectionView<T> view(*this);
		auto reader = view.Read();
		while (auto item = reader.Next())
		{
			if (!f(*item)) return false;
		}
		return true;
	}

	template<typename T>
	template<typename F>
	bool LazyList<T>::Any(F&& f) const
	{
		randomaccess_internal::CollectionView<T> view(*this);
		auto reader = view.Read();
		while (auto item = reader.Next())
		{
			if (f(*item)) return true;
		}
		return false;
	}

	template<typename T>
	T LazyList<T>::Max() const
	{
		randomaccess_internal::CollectionView<T> view(*this);
		if (view.Ordered()) return view.Endpoint(true).Value();
		return view.Aggregate([](const T& a, const T& b) { return a > b ? a : b; });
	}

	template<typename T>
	T LazyList<T>::Min() const
	{
		randomaccess_internal::CollectionView<T> view(*this);
		if (view.Ordered()) return view.Endpoint(false).Value();
		return view.Aggregate([](const T& a, const T& b) { return a < b ? a : b; });
	}

	template<typename T>
	T LazyList<T>::First() const
	{
		auto value = randomaccess_internal::CollectionView<T>(*this).Endpoint(false);
		CHECK_ERROR(value, L"LazyList<T>::First()#First failed to calculate from an empty container.");
		return value.Value();
	}

	template<typename T>
	T LazyList<T>::First(T defaultValue) const
	{
		auto value = randomaccess_internal::CollectionView<T>(*this).Endpoint(false);
		return value ? value.Value() : defaultValue;
	}

	template<typename T>
	T LazyList<T>::Last() const
	{
		auto value = randomaccess_internal::CollectionView<T>(*this).Endpoint(true);
		CHECK_ERROR(value, L"LazyList<T>::Last()#Last failed to calculate from an empty container.");
		return value.Value();
	}

	template<typename T>
	T LazyList<T>::Last(T defaultValue) const
	{
		auto value = randomaccess_internal::CollectionView<T>(*this).Endpoint(true);
		return value ? value.Value() : defaultValue;
	}

	template<typename T>
	vint LazyList<T>::Count() const
	{
		randomaccess_internal::CollectionView<T> view(*this);
		auto count = view.Count();
		if (count >= 0) return count;
		auto reader = view.Read();
		count = 0;
		while (reader.Next()) count++;
		return count;
	}

	template<typename T>
	bool LazyList<T>::IsEmpty() const
	{
		randomaccess_internal::CollectionView<T> view(*this);
		if constexpr (randomaccess_internal::AssociativeAccess<T>::Enabled)
		{
			if (view.group) return view.group->Count() == 0;
		}
		auto count = view.Count();
		if (count >= 0) return count == 0;
		return !view.Read().Next();
	}

	template<typename T>
	LazyList<T> LazyList<T>::Concat(const IEnumerable<T>& remains) const
	{
		LazyList<T> other(remains);
		return operation_internal::Generate(source.evaluated && other.source.evaluated, operation_internal::Concat<T>, *this, other);
	}

	template<typename T>
	LazyList<T> LazyList<T>::Take(vint count) const
	{
		return operation_internal::Generate(source.evaluated, operation_internal::Take<T>, *this, count);
	}

	template<typename T>
	LazyList<T> LazyList<T>::Skip(vint count) const
	{
		return operation_internal::Generate(source.evaluated, operation_internal::Skip<T>, *this, count);
	}

	template<typename T>
	LazyList<T> LazyList<T>::Repeat(vint count) const
	{
		if (count <= 0) return {};
		if (count == 1) return *this;
		return operation_internal::Generate(source.evaluated, operation_internal::Repeat<T>, *this, count);
	}

	template<typename T>
	LazyList<T> LazyList<T>::Distinct() const
	{
		return operation_internal::Generate(false, operation_internal::FilterSet<T>, *this, nullptr, false);
	}

	template<typename T>
	LazyList<T> LazyList<T>::Reverse() const
	{
		auto snapshot = Ptr(new List<T>);
		CopyFrom(*snapshot.Obj(), *this);
		return operation_internal::Generate(true, operation_internal::Reverse<T>, std::move(snapshot));
	}

	template<typename T>
	template<typename U>
	LazyList<Pair<T, U>> LazyList<T>::Pairwise(const IEnumerable<U>& remains) const
	{
		LazyList<U> other(remains);
		auto evaluated = source.evaluated && other.GetEnumerableSource().evaluated;
		return operation_internal::Generate(evaluated, operation_internal::Pairwise<T, U>, *this, std::move(other));
	}

	template<typename T>
	LazyList<T> LazyList<T>::Intersect(const IEnumerable<T>& remains) const
	{
		auto lookup = operation_internal::Snapshot(randomaccess_internal::CollectionView<T>(remains));
		return operation_internal::Generate(false, operation_internal::FilterSet<T>, *this, std::move(lookup), true);
	}

	template<typename T>
	LazyList<T> LazyList<T>::Except(const IEnumerable<T>& remains) const
	{
		auto lookup = operation_internal::Snapshot(randomaccess_internal::CollectionView<T>(remains));
		return operation_internal::Generate(false, operation_internal::FilterSet<T>, *this, std::move(lookup), false);
	}

	template<typename T>
	LazyList<T> LazyList<T>::Union(const IEnumerable<T>& remains) const
	{
		return operation_internal::Generate(false, operation_internal::Union<T>, *this, remains);
	}

	template<typename T>
	LazyList<T> LazyList<T>::Evaluate(bool forceCopy) const
	{
		if (!forceCopy && source.evaluated) return *this;
		auto items = Ptr(new List<T>);
		if (!forceCopy && source.collection && !source.factory)
		{
			// A user-defined enumerable can report evaluation on the reader alone.
			auto reader = Ptr(CreateEnumerator());
			if (reader->Evaluated()) return *this;
			while (reader->Next()) items->Add(reader->Current());
		}
		else
		{
			CopyFrom(*items.Obj(), *this);
		}
		return items;
	}

	template<typename T>
	template<typename F>
	auto LazyList<T>::SelectMany(F&& f) const -> LazyList<typename std::remove_cvref_t<decltype(f(std::declval<TInput>()))>::ElementType>
	{
		using U = typename std::remove_cvref_t<decltype(f(std::declval<TInput>()))>::ElementType;
		return operation_internal::Generate(false, operation_internal::SelectMany<T, U, std::decay_t<F>>, *this, std::forward<F>(f));
	}

	template<typename T>
	template<typename F>
	auto LazyList<T>::GroupBy(F&& f) const -> LazyList<Pair<decltype(f(std::declval<TInput>())), LazyList<T>>>
	{
		using K = decltype(f(std::declval<TInput>()));
		return operation_internal::Generate(false, operation_internal::GroupBy<T, K, std::decay_t<F>>, *this, std::forward<F>(f));
	}
}

/***********************************************************************
Enumerable entry points
***********************************************************************/

namespace vl
{
	namespace collections
	{
		template<typename T>
		class FromIterator
		{
		public:
			template<typename I>
			static LazyList<T> Wrap(I begin, I end)
			{
				return operation_internal::Generate(true, operation_internal::IteratorValues<T, I>, begin, end);
			}
		};

		template<typename T>
		LazyList<T> FromPointer(const T* begin, const T* end)
		{
			return FromIterator<T>::Wrap(begin, end);
		}

		template<typename T, int size>
		LazyList<std::remove_const_t<T>> FromArray(T (&items)[size])
		{
			return FromPointer(items, items + size);
		}

		/// <summary>Create a lazy list with a series of increasing number.</summary>
		/// <typeparam name="T">Type of elements.</typeparam>
		/// <returns>A lazy list of increasing numbers.</returns>
		/// <param name="start">The first number.</param>
		/// <param name="count">Total amount of increasing numbers.</param>
		template<typename T>
		LazyList<T> Range(T start, T count)
		{
			return operation_internal::Generate(true, operation_internal::RangeValues<T>, start, count);
		}

		/// <summary>Create a lazy list from an enumerable.</summary>
		/// <typeparam name="T">Type of elements.</typeparam>
		/// <returns>The created lazy list.</returns>
		/// <param name="enumerable">The enumerable.</param>
		template<typename T>
		LazyList<T> From(const IEnumerable<T>& enumerable)
		{
			return enumerable;
		}

		/// <summary>Create a lazy list from another lazy list.</summary>
		/// <typeparam name="T">Type of elements.</typeparam>
		/// <returns>The created lazy list.</returns>
		/// <param name="enumerable">The lazy list to copy.</param>
		template<typename T>
		LazyList<T> From(const LazyList<T>& enumerable)
		{
			return enumerable;
		}

		/// <summary>Create a lazy list from an array.</summary>
		/// <typeparam name="T">Type of elements.</typeparam>
		/// <returns>The created lazy list.</returns>
		/// <param name="begin">Pointer to the first element in the array.</param>
		/// <param name="end">Pointer to the element after the last element in the array.</param>
		template<typename T>
		LazyList<T> From(const T* begin, const T* end)
		{
			return FromPointer(begin, end);
		}

		/// <summary>Create a lazy list from an array.</summary>
		/// <typeparam name="T">Type of elements.</typeparam>
		/// <typeparam name="size">Size of the array.</typeparam>
		/// <returns>The created lazy list.</returns>
		/// <param name="items">The array.</param>
		template<typename T, int size>
		LazyList<T> From(T (&items)[size])
		{
			return FromArray(items);
		}

		/// <summary>Create a lazy list from an array.</summary>
		/// <typeparam name="T">Type of elements.</typeparam>
		/// <typeparam name="size">Size of the array.</typeparam>
		/// <returns>The created lazy list.</returns>
		/// <param name="items">The array.</param>
		template<typename T, int size>
		LazyList<T> From(const T (&items)[size])
		{
			return FromArray(items);
		}

/***********************************************************************
Range-Based For-Loop Iterator with Index for LazyList<T>
***********************************************************************/

		template<typename T>
		struct LazyListWithIndex
		{
			LazyList<T>				lazyList;

			LazyListWithIndex(const LazyList<T>& _lazyList)
				: lazyList(_lazyList)
			{
			}
		};

		template<typename T>
		LazyListWithIndex<T> indexed(const LazyList<T>& lazyList)
		{
			return { lazyList };
		}

		template<typename T>
		RangeBasedForLoopIteratorWithIndex<T> begin(const LazyListWithIndex<T>& enumerable)
		{
			return { enumerable.lazyList };
		}

		template<typename T>
		RangeBasedForLoopEnding end(const LazyListWithIndex<T>& enumerable)
		{
			return {};
		}
	}
}

#endif
