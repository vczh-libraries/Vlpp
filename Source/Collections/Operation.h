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

/***********************************************************************
Coroutine factories
***********************************************************************/

namespace vl::collections::operation_internal
{
	// Copy the arguments into each coroutine frame before the first suspension.
	template<typename T, typename ...TArgs>
	LazyList<T> Generate(bool evaluated, CoroutineEnumerator<T>(*operation)(TArgs...), std::type_identity_t<TArgs>... args)
	{
		auto factory = [operation, ...args = std::move(args)]()
		{
			return operation(args...);
		};
		return Ptr(new CoroutineEnumerable<T>(std::move(factory), evaluated));
	}
}

/***********************************************************************
Streaming operators
***********************************************************************/

namespace vl::collections::operation_internal
{
	using randomaccess_internal::CollectionView;

	template<typename T>
	CoroutineEnumerator<T> RangeValues(T start, T count)
	{
		for (T i = 0; i < count; i++)
		{
			co_yield T(start + i);
		}
	}

	template<typename T, typename I>
	CoroutineEnumerator<T> IteratorValues(I first, I last)
	{
		for (; first != last; ++first)
		{
			co_yield *first;
		}
	}

	template<typename T, typename C>
	CoroutineEnumerator<T> OwnedValues(Ptr<C> container)
	{
		CollectionView<T> view(*container.Obj());
		auto reader = view.Read();
		while (auto item = reader.Next())
		{
			co_yield *item;
		}
	}

	template<typename T, typename U, typename F>
	CoroutineEnumerator<U> Select(LazyList<T> input, F selector)
	{
		CollectionView<T> view(input);
		auto reader = view.Read();
		while (auto item = reader.Next())
		{
			co_yield selector(*item);
		}
	}

	template<typename T, typename F>
	CoroutineEnumerator<T> Where(LazyList<T> input, F predicate)
	{
		CollectionView<T> view(input);
		auto reader = view.Read();
		while (auto item = reader.Next())
		{
			if (predicate(*item)) co_yield *item;
		}
	}

	template<typename T>
	CoroutineEnumerator<T> Concat(LazyList<T> first, LazyList<T> second)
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
	CoroutineEnumerator<T> Take(LazyList<T> input, vint count)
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
	CoroutineEnumerator<T> Skip(LazyList<T> input, vint count)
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
	CoroutineEnumerator<T> Repeat(LazyList<T> input, vint count)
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
	CoroutineEnumerator<T> Reverse(Ptr<List<T>> snapshot)
	{
		for (vint i = snapshot->Count(); i > 0; i--)
		{
			co_yield snapshot->Get(i - 1);
		}
	}

	template<typename T, typename U>
	CoroutineEnumerator<Pair<T, U>> Pairwise(LazyList<T> first, LazyList<U> second)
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
	CoroutineEnumerator<U> SelectMany(LazyList<T> input, F selector)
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
	CoroutineEnumerator<Pair<K, LazyList<T>>> GroupBy(LazyList<T> input, F selector)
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
	CoroutineEnumerator<T> FilterSet(LazyList<T> input, Ptr<List<T>> lookup, bool intersect)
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
	CoroutineEnumerator<T> Union(LazyList<T> first, LazyList<T> second)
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
	LazyList<T>::LazyList(const IEnumerable<T>& enumerable)
	{
		// Erasing a temporary query to IEnumerable must preserve its definition.
		if (auto query = dynamic_cast<const LazyList<T>*>(&enumerable))
		{
			*this = *query;
		}
		else if (auto values = dynamic_cast<const CoroutineEnumerable<T>*>(&enumerable))
		{
			coroutine = Ptr(new CoroutineEnumerable<T>(*values));
		}
		else
		{
			collection = &enumerable;
		}
	}

	template<typename T>
	LazyList<T>::LazyList(CoroutineEnumerable<T>&& enumerable)
		: coroutine(Ptr(new CoroutineEnumerable<T>(std::move(enumerable))))
	{
	}

	template<typename T>
	template<typename C>
		requires std::is_convertible_v<C*, const IEnumerable<T>*>
	LazyList<T>::LazyList(Ptr<C> container)
	{
		if constexpr (std::is_convertible_v<C*, const CoroutineEnumerable<T>*>)
		{
			coroutine = std::move(container);
		}
		else
		{
			if constexpr (std::is_convertible_v<CoroutineEnumerable<T>*, C*>)
			{
				if (auto values = container.template Cast<const CoroutineEnumerable<T>>())
				{
					coroutine = std::move(values);
					return;
				}
			}
			collection = container.Obj();
			auto evaluated = randomaccess_internal::CollectionView<T>(*container.Obj()).Evaluated();
			auto factory = [container = std::move(container)]()
			{
				return operation_internal::OwnedValues<T, C>(container);
			};
			coroutine = Ptr(new CoroutineEnumerable<T>(std::move(factory), evaluated));
		}
	}

	template<typename T>
	bool LazyList<T>::Evaluated() const
	{
		if (coroutine) return coroutine->Evaluated();
		return !collection || randomaccess_internal::CollectionView<T>(*this).Evaluated();
	}

	template<typename T>
	IEnumerator<T>* LazyList<T>::CreateEnumerator() const
	{
		if (coroutine) return coroutine->CreateEnumerator();
		if (collection) return collection->CreateEnumerator();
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
		return operation_internal::Generate(Evaluated() && other.Evaluated(), operation_internal::Concat<T>, *this, other);
	}

	template<typename T>
	LazyList<T> LazyList<T>::Take(vint count) const
	{
		return operation_internal::Generate(Evaluated(), operation_internal::Take<T>, *this, count);
	}

	template<typename T>
	LazyList<T> LazyList<T>::Skip(vint count) const
	{
		return operation_internal::Generate(Evaluated(), operation_internal::Skip<T>, *this, count);
	}

	template<typename T>
	LazyList<T> LazyList<T>::Repeat(vint count) const
	{
		if (count <= 0) return {};
		if (count == 1) return *this;
		return operation_internal::Generate(Evaluated(), operation_internal::Repeat<T>, *this, count);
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
		auto evaluated = Evaluated() && other.Evaluated();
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
		if (!forceCopy && Evaluated()) return *this;
		auto items = Ptr(new List<T>);
		if (!forceCopy && collection && !coroutine)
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
