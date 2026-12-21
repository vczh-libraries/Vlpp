/***********************************************************************
Author: Zihan Chen (vczh)
Licensed under https://github.com/vczh-libraries/License
***********************************************************************/

#ifndef VCZH_COLLECTIONS_OPERATIONENUMERABLE
#define VCZH_COLLECTIONS_OPERATIONENUMERABLE

#include "Dictionary.h"
#include "../Primitives/Function.h"
#include <coroutine>
#include <exception>

/***********************************************************************
Operator frames
***********************************************************************/

namespace vl::collections::operation_internal
{
	struct Promise
	{
		std::exception_ptr					failure;

		std::suspend_always initial_suspend() const noexcept { return {}; }
		std::suspend_always final_suspend() const noexcept { return {}; }
		void return_void() const noexcept {}
		void unhandled_exception() noexcept { failure = std::current_exception(); }
		void await_transform() = delete;
	};

	template<typename P>
	class Frame
	{
	private:
		std::coroutine_handle<P>			handle;
		std::exception_ptr					failure;

	public:
		Frame(std::coroutine_handle<P> _handle = {})
			: handle(_handle)
		{
		}

		Frame(Frame&& other) noexcept
			: handle(std::exchange(other.handle, {}))
			, failure(std::move(other.failure))
		{
		}

		Frame& operator=(Frame&& other) noexcept
		{
			std::swap(handle, other.handle);
			std::swap(failure, other.failure);
			return *this;
		}

		~Frame()
		{
			if (handle) handle.destroy();
		}

		P& State() const
		{
			return handle.promise();
		}

		bool Next()
		{
			if (handle)
			{
				handle.resume();
				if (!handle.done()) return true;
				failure = std::move(handle.promise().failure);
				std::exchange(handle, {}).destroy();
			}
			if (failure) std::rethrow_exception(failure);
			return false;
		}
	};
}

namespace vl::collections
{
	template<typename T>
	class CoroutineEnumerable;

	namespace randomaccess_internal
	{
		template<typename T>
		struct CollectionView;
	}

/***********************************************************************
CoroutineEnumerator
***********************************************************************/

	/// <summary>A single coroutine traversal. The first Next() enters the coroutine body.</summary>
	/// <typeparam name="T">Type of the yielded values.</typeparam>
	/// <remarks>Yielded references must remain valid until the reader advances. The frame owns its by-value parameters.</remarks>
	template<typename T>
	class CoroutineEnumerator final : public Object, public virtual IEnumerator<T>
	{
	public:
		struct promise_type : operation_internal::Promise
		{
			const T*						current = nullptr;

			CoroutineEnumerator get_return_object()
			{
				return CoroutineEnumerator(std::coroutine_handle<promise_type>::from_promise(*this));
			}

			// A temporary in a yield expression lives until the next resume. A filter
			// can also forward a reference to a non-copyable value from its input.
			std::suspend_always yield_value(const T& value) noexcept
			{
				current = &value;
				return {};
			}
		};

	private:
		friend class CoroutineEnumerable<T>;

		// A coroutine lambda may access its closure until the frame is destroyed.
		Func<CoroutineEnumerator<T>()>				owner;
		operation_internal::Frame<promise_type>		frame;
		vint										index = -1;
		bool										evaluated = false;

		explicit CoroutineEnumerator(std::coroutine_handle<promise_type> handle)
			: frame(handle)
		{
		}

	public:
		CoroutineEnumerator() = default;

		CoroutineEnumerator(CoroutineEnumerator<T>&& other)
			: owner(std::move(other.owner))
			, frame(std::move(other.frame))
			, index(other.index)
			, evaluated(other.evaluated)
		{
		}

		const T& Current() const override
		{
			return *frame.State().current;
		}

		vint Index() const override
		{
			return index;
		}

		bool Next() override
		{
			if (!frame.Next()) return false;
			index++;
			return true;
		}

		bool Evaluated() const override
		{
			return evaluated;
		}
	};

/***********************************************************************
CoroutineEnumerable
***********************************************************************/

	namespace operation_internal
	{
		template<typename T, typename TResult>
		struct ReplayPromise;
	}

	/// <summary>An enumerable that creates an independent coroutine reader for each traversal.</summary>
	/// <typeparam name="T">Type of the yielded values.</typeparam>
	/// <remarks>
	/// A factory returning CoroutineEnumerator&lt;T&gt; starts a new computation for each reader.
	/// A function returning CoroutineEnumerable&lt;T&gt; directly with co_yield has a single producer.
	/// Its readers share the longest requested prefix and any terminal exception.
	/// </remarks>
	/// <example><![CDATA[
	/// CoroutineEnumerator<vint> ReadNumbers()
	/// {
	///     co_yield 1;
	///     co_yield 2;
	/// }
	///
	/// void Example()
	/// {
	///     CoroutineEnumerable<vint> numbers(ReadNumbers);
	///     auto query = From(numbers).Repeat(2);
	/// }
	/// ]]></example>
	template<typename T>
	class CoroutineEnumerable final : public EnumerableBase<T>
	{
	private:
		friend struct randomaccess_internal::CollectionView<T>;

		Func<CoroutineEnumerator<T>()>			factory;
		bool									evaluated;

		// Operators can use the same reader by value without a heap allocation.
		CoroutineEnumerator<T> CreateReader() const
		{
			auto reader = factory();
			reader.owner = factory;
			reader.evaluated = evaluated;
			return reader;
		}

	public:
		using promise_type = operation_internal::ReplayPromise<T, CoroutineEnumerable<T>>;

		/// <summary>Store a factory for suspended readers. Pass true for an already evaluated source.</summary>
		explicit CoroutineEnumerable(Func<CoroutineEnumerator<T>()> _factory, bool _evaluated = false)
			: factory(std::move(_factory))
			, evaluated(_evaluated)
		{
		}

		CoroutineEnumerable(const CoroutineEnumerable<T>& other)
			: factory(other.factory)
			, evaluated(other.evaluated)
		{
		}

		CoroutineEnumerable(CoroutineEnumerable<T>&& other)
			: factory(std::move(other.factory))
			, evaluated(other.evaluated)
		{
		}

		bool Evaluated() const
		{
			return evaluated;
		}

		IEnumerator<T>* CreateEnumerator() const override
		{
			return new CoroutineEnumerator<T>(CreateReader());
		}
	};
}

/***********************************************************************
Replay of a directly returned coroutine
***********************************************************************/

namespace vl::collections::operation_internal
{
	template<typename T, typename TResult>
	struct ReplayPromise : Promise
	{
		// Each reader has its own index. Blocks keep references stable when
		// another reader requests more values from the single producer.
		struct Replay
		{
			PushOnlyAllocator<Nullable<T>>		values{ 32 };
			vint								count = 0;
			Frame<ReplayPromise>				frame;
		};

		Replay*									replay = nullptr;

		static CoroutineEnumerator<T> Read(Ptr<Replay> state)
		{
			vint index = 0;
			while (index < state->count || state->frame.Next())
			{
				co_yield state->values.Get(index++)->Value();
			}
		}

		TResult get_return_object()
		{
			auto state = Ptr(new Replay);
			replay = state.Obj();
			TResult result = CoroutineEnumerable<T>([state = std::move(state)]()
			{
				return Read(state);
			});
			// Transfer the handle only after constructing the result succeeds.
			replay->frame = std::coroutine_handle<ReplayPromise>::from_promise(*this);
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
			template<typename U>
			friend class LazyList;
			friend struct randomaccess_internal::CollectionView<T>;
			using TInput = const T&;

			// When a collection is owned, the factory keeps it alive and this
			// pointer still gives indexed operations access to the original storage.
			const IEnumerable<T>*					collection = nullptr;
			Ptr<const CoroutineEnumerable<T>>		coroutine;

			bool Evaluated() const;

		public:
			using promise_type = operation_internal::ReplayPromise<T, LazyList<T>>;

			/// <summary>Create an empty lazy list.</summary>
			LazyList() = default;

			/// <summary>Borrow a collection or retain a query's definition.</summary>
			LazyList(const IEnumerable<T>& enumerable);

			/// <summary>Take ownership of a coroutine enumerable.</summary>
			LazyList(CoroutineEnumerable<T>&& enumerable);

			/// <summary>Share the definition of another query.</summary>
			LazyList(const LazyList<T>& other)
				: collection(other.collection)
				, coroutine(other.coroutine)
			{
			}

			LazyList(LazyList<T>&& other)
				: collection(std::exchange(other.collection, nullptr))
				, coroutine(std::move(other.coroutine))
			{
			}

			/// <summary>Keep the container alive for the query and each of its readers.</summary>
			template<typename C>
				requires std::is_convertible_v<C*, const IEnumerable<T>*>
			LazyList(Ptr<C> container);

			LazyList<T>& operator=(const LazyList<T>& other)
			{
				collection = other.collection;
				coroutine = other.coroutine;
				return *this;
			}

			LazyList<T>& operator=(LazyList<T>&& other)
			{
				if (this != &other)
				{
					collection = std::exchange(other.collection, nullptr);
					coroutine = std::move(other.coroutine);
				}
				return *this;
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

namespace vl
{
	namespace collections
	{

/***********************************************************************
EmptyEnumerable
***********************************************************************/

		template<typename T>
		class EmptyEnumerator : public Object, public virtual IEnumerator<T>
		{
			const T& Current()const override
			{
				CHECK_FAIL(L"EmptyEnumerable<T>::Enumerator::Current()#This collection is empty.");
			}

			vint Index()const override
			{
				return -1;
			}

			bool Next()override
			{
				return false;
			}

			bool Evaluated()const override
			{
				return true;
			}
		};

/***********************************************************************
Collection access
***********************************************************************/

		namespace randomaccess_internal
		{
			template<typename T>
			struct AssociativeAccess
			{
				static constexpr bool					Enabled = false;
			};

			template<typename K, typename V>
			struct AssociativeAccess<Pair<const K&, const V&>>
			{
				static constexpr bool					Enabled = true;
				const Dictionary<K, V>*					dictionary = nullptr;
				const Group<K, V>*						group = nullptr;
			};

			// Inspect a source once. Only the original collection can supply these shortcuts.
			template<typename T>
			struct CollectionView : AssociativeAccess<T>
			{
				using Access = AssociativeAccess<T>;

				const IEnumerable<T>&					source;
				const ArrayBase<T>*						array = nullptr;
				const CoroutineEnumerable<T>*			coroutine = nullptr;

				template<typename C>
				CollectionView(const C& collection)
					: source(collection)
				{
					if constexpr (std::is_base_of_v<ArrayBase<T>, C>)
					{
						array = &collection;
					}
					else if constexpr (requires(Access& access) { access.dictionary = &collection; })
					{
						this->dictionary = &collection;
					}
					else if constexpr (requires(Access& access) { access.group = &collection; })
					{
						this->group = &collection;
					}
					else if constexpr (std::same_as<C, CoroutineEnumerable<T>>)
					{
						coroutine = &collection;
					}
					else
					{
						const IEnumerable<T>* object = &collection;
						const LazyList<T>* query;
						if constexpr (std::same_as<C, LazyList<T>>)
						{
							query = &collection;
						}
						else
						{
							query = dynamic_cast<const LazyList<T>*>(object);
						}
						while (query)
						{
							object = query->collection;
							if (!object)
							{
								coroutine = query->coroutine.Obj();
								return;
							}
							// Only an owning pointer can wrap another query here.
							if (!query->coroutine) break;
							query = dynamic_cast<const LazyList<T>*>(object);
						}
						array = dynamic_cast<const ArrayBase<T>*>(object);
						if constexpr (Access::Enabled)
						{
							if (!array)
							{
								this->dictionary = dynamic_cast<decltype(this->dictionary)>(object);
								if (!this->dictionary)
								{
									this->group = dynamic_cast<decltype(this->group)>(object);
								}
							}
						}
					}
				}

				bool Evaluated() const
				{
					if (coroutine) return coroutine->Evaluated();
					if constexpr (Access::Enabled)
					{
						if (this->dictionary || this->group) return true;
					}
					return array != nullptr;
				}

				bool Ordered() const
				{
					if constexpr (Access::Enabled)
					{
						if (this->dictionary) return true;
					}
					return array && dynamic_cast<const SortedList<T>*>(array);
				}

				vint Count() const
				{
					if (array) return array->Count();
					if constexpr (Access::Enabled)
					{
						if (this->dictionary) return this->dictionary->Count();
						if (this->group)
						{
							vint count = 0;
							for (vint i = 0; i < this->group->Count(); i++)
							{
								count += this->group->GetByIndex(i).Count();
							}
							return count;
						}
					}
					return -1;
				}

				class Reader
				{
				private:
					const CollectionView&				view;
					IEnumerator<T>*						enumerator = nullptr;
					CoroutineEnumerator<T>					stream;
					vint								index = 0;
					vint								keyIndex = 0;
					struct NoCurrent {};
					std::conditional_t<Access::Enabled, Nullable<T>, NoCurrent> current;

				public:
					NOT_COPYABLE(Reader);

					Reader(const CollectionView& _view)
						: view(_view)
						, stream(view.coroutine ? view.coroutine->CreateReader() : CoroutineEnumerator<T>{})
					{
					}

					~Reader()
					{
						delete enumerator;
					}

					bool Skip(vint count)
					{
						if (count <= 0) return true;
						if (view.array)
						{
							index = count;
							return true;
						}
						if constexpr (Access::Enabled)
						{
							if (view.dictionary)
							{
								index = count;
								return true;
							}
							if (auto group = view.group)
							{
								while (keyIndex < group->Count())
								{
									auto size = group->GetByIndex(keyIndex).Count();
									if (count < size) break;
									count -= size;
									keyIndex++;
								}
								index = count;
								return true;
							}
						}
						for (vint i = 0; i < count; i++)
						{
							if (!Next()) return false;
						}
						return true;
					}

					// Pairwise checks both known limits before it advances either input.
					bool AtEnd() const
					{
						if (view.array) return index >= view.array->Count();
						if constexpr (Access::Enabled)
						{
							if (view.dictionary) return index >= view.dictionary->Count();
							if (view.group) return keyIndex >= view.group->Count();
						}
						return false;
					}

					const T* Next()
					{
						if (view.array)
						{
							return index < view.array->Count() ? &view.array->Get(index++) : nullptr;
						}
						if constexpr (Access::Enabled)
						{
							if (auto dictionary = view.dictionary)
							{
								if (index >= dictionary->Count()) return nullptr;
								current = { dictionary->Keys()[index], dictionary->Values()[index] };
								index++;
								return &current.Value();
							}
							if (auto group = view.group)
							{
								if (keyIndex >= group->Count()) return nullptr;
								auto&& values = group->GetByIndex(keyIndex);
								current = { group->Keys()[keyIndex], values[index] };
								if (++index == values.Count())
								{
									keyIndex++;
									index = 0;
								}
								return &current.Value();
							}
						}
						if (view.coroutine) return stream.Next() ? &stream.Current() : nullptr;
						if (!enumerator) enumerator = view.source.CreateEnumerator();
						return enumerator->Next() ? &enumerator->Current() : nullptr;
					}
				};

				Reader Read() const
				{
					return Reader(*this);
				}

				template<typename F>
				T Aggregate(F&& f) const
				{
					auto reader = Read();
					auto first = reader.Next();
					CHECK_ERROR(first, L"LazyList<T>::Aggregate(F)#Aggregate failed to calculate from an empty container.");
					T result = *first;
					while (auto item = reader.Next())
					{
						if constexpr (std::is_move_assignable_v<T>)
						{
							result = f(result, *item);
						}
						else
						{
							T next = f(result, *item);
							memory_management::MoveAssign(result, next);
						}
					}
					return result;
				}

				Nullable<T> Endpoint(bool last) const
				{
					if (array)
					{
						if (array->Count() == 0) return {};
						return array->Get(last ? array->Count() - 1 : 0);
					}
					if constexpr (Access::Enabled)
					{
						if (auto dictionary = this->dictionary)
						{
							if (dictionary->Count() == 0) return {};
							auto i = last ? dictionary->Count() - 1 : 0;
							return T(dictionary->Keys()[i], dictionary->Values()[i]);
						}
						if (auto group = this->group)
						{
							if (group->Count() == 0) return {};
							auto i = last ? group->Count() - 1 : 0;
							auto&& values = group->GetByIndex(i);
							return T(group->Keys()[i], values[last ? values.Count() - 1 : 0]);
						}
					}
					auto reader = Read();
					Nullable<T> result;
					while (auto item = reader.Next())
					{
						result = *item;
						if (!last) break;
					}
					return result;
				}
			};
		}

/***********************************************************************
CompareEnumerable
***********************************************************************/

		/// <summary>Compare two enumerables.</summary>
		/// <typeparam name="T">Type of elements in the first enumerable.</typeparam>
		/// <typeparam name="U">Type of elements in the second enumerable.</typeparam>
		/// <returns>
		/// Returns a positive value when the first enumerable is greater than the second enumerable.
		/// Returns a negative value when the first enumerable is lesser than the second enumerable.
		/// Returns zero when the two enumerables equal.
		/// </returns>
		/// <param name="a">The first enumerable to compare.</param>
		/// <param name="b">The second enumerable to compare.</param>
		/// <remarks>
		/// The comparison result is similar to comparing two strings.
		/// When an enumerable contains no value but another one does, the empty one is lesser.
		/// When an enumerable is the prefix of another one, the prefix is lesser.
		/// When two enumerable contain the same values in the same order, they equals.
		/// In other cases, the results represents the comparison result of the first pair of inequal values in enumerables.
		/// </remarks>
		template<typename T, typename U>
		auto CompareEnumerable(const IEnumerable<T>& a, const IEnumerable<U>& b) -> decltype(std::declval<T>() <=> std::declval<U>())
		{
			randomaccess_internal::CollectionView<T> left(a);
			randomaccess_internal::CollectionView<U> right(b);
			auto first = left.Read();
			auto second = right.Read();
			while (true)
			{
				auto x = first.Next();
				auto y = second.Next();
				if (!x && !y) return std::strong_ordering::equal;
				if (!x) return std::strong_ordering::less;
				if (!y) return std::strong_ordering::greater;
				auto ordering = *x <=> *y;
				if (ordering != 0) return ordering;
			}
		}

	}
}

#endif
