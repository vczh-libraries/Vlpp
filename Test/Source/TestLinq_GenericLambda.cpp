#include "AssertCollection.h"
#include "../../Source/Primitives/Tuple.h"
#include <tuple>

namespace TestLinq_GenericLambda_TestObjects
{
	template<typename T>
	vint NumericValue(const T& item)
	{
		if constexpr (std::is_same_v<T, vint>)
		{
			return item;
		}
		else
		{
			return item.key * 100 + item.value;
		}
	}

	template<typename C>
	void CheckUnaryOperators(const CountedContainer<C>& container, const typename C::ElementType& fallback)
	{
		using T = typename C::ElementType;
		const IEnumerable<T>& hidden = container;
		PlainEnumerable<T> plain(hidden);
		auto fast = From(hidden);
		auto slow = From(plain);
		auto opened = container.readers;
		auto count = slow.Count();
		TEST_ASSERT(plain.values == count && plain.nextCalls == count + 1);
		TEST_ASSERT(fast.Count() == count && fast.IsEmpty() == slow.IsEmpty());
		TEST_ASSERT(fast.First(fallback) == slow.First(fallback));
		TEST_ASSERT(fast.Last(fallback) == slow.Last(fallback));
		if (count == 0)
		{
			TEST_ERROR(fast.First());
			TEST_ERROR(fast.Last());
			TEST_ERROR(slow.First());
			TEST_ERROR(slow.Last());
			TEST_ERROR(fast.Min());
			TEST_ERROR(fast.Max());
		}
		else
		{
			TEST_ASSERT(fast.First() == slow.First() && fast.Last() == slow.Last());
			TEST_ASSERT(fast.Min() == slow.Min() && fast.Max() == slow.Max());
			auto minimum = [](const T& a, const T& b) { return a < b ? a : b; };
			TEST_ASSERT(fast.Aggregate(minimum) == slow.Aggregate(minimum));
		}

		auto sum = [](vint total, const T& item) { return total + NumericValue(item); };
		auto negate = [](const T& item) { return -NumericValue(item); };
		auto odd = [](const T& item) { return NumericValue(item) % 2 == 1; };
		auto expand = [](const T& item) { return Range<vint>(NumericValue(item), 2); };
		auto reverse = [](const T& a, const T& b) { return b <=> a; };
		TEST_ASSERT(fast.Aggregate(vint(0), sum) == slow.Aggregate(vint(0), sum));
		TEST_ASSERT(fast.Any(odd) == slow.Any(odd) && fast.All(odd) == slow.All(odd));
		::CompareEnumerable(fast.Where(odd), slow.Where(odd));
		::CompareEnumerable(fast.Select(negate), slow.Select(negate));
		::CompareEnumerable(fast.SelectMany(expand), slow.SelectMany(expand));
		::CompareEnumerable(fast.Repeat(3), slow.Repeat(3));
		::CompareEnumerable(fast.Reverse(), slow.Reverse());
		::CompareEnumerable(fast.OrderBy(reverse), slow.OrderBy(reverse));
		::CompareEnumerable(fast.OrderBySelf(), slow.OrderBySelf());
		::CompareEnumerable(fast.OrderByKey(negate), slow.OrderByKey(negate));
		::CompareEnumerable(fast.Distinct(), slow.Distinct());
		::CompareEnumerable(fast.Evaluate(true), slow.Evaluate(true));
		auto flatten = [](const Pair<bool, LazyList<T>>& group) { return group.value; };
		::CompareEnumerable(fast.GroupBy(odd).SelectMany(flatten), slow.GroupBy(odd).SelectMany(flatten));
		for (vint length = 0; length <= count + 1; length++)
		{
			::CompareEnumerable(fast.Take(length), slow.Take(length));
			::CompareEnumerable(fast.Skip(length), slow.Skip(length));
		}
		TEST_ASSERT(container.readers == opened + plain.readers);
	}

	template<typename A, typename B>
	void CheckBinaryOperators(const CountedContainer<A>& first, const CountedContainer<B>& second)
	{
		using T = typename A::ElementType;
		auto beforeFirst = first.readers;
		auto beforeSecond = second.readers;
		PlainEnumerable<T> plainFirst(first), plainSecond(second);
		auto expectedLeft = From(plainFirst);
		auto expectedRight = From(plainSecond);
		auto comparison = vl::collections::CompareEnumerable(plainFirst, plainSecond);
		for (bool indexedLeft : { false, true })
		{
			for (bool indexedRight : { false, true })
			{
				const IEnumerable<T>& a = indexedLeft ? static_cast<const IEnumerable<T>&>(first) : plainFirst;
				const IEnumerable<T>& b = indexedRight ? static_cast<const IEnumerable<T>&>(second) : plainSecond;
				auto left = From(a);
				TEST_ASSERT(vl::collections::CompareEnumerable(a, b) == comparison);
				::CompareEnumerable(left.Concat(b), expectedLeft.Concat(expectedRight));
				::CompareEnumerable(left.Pairwise(b), expectedLeft.Pairwise(expectedRight));
				::CompareEnumerable(left.Intersect(b), expectedLeft.Intersect(expectedRight));
				::CompareEnumerable(left.Except(b), expectedLeft.Except(expectedRight));
				::CompareEnumerable(left.Union(b), expectedLeft.Union(expectedRight));
				TEST_ASSERT(first.readers == beforeFirst + plainFirst.readers);
				TEST_ASSERT(second.readers == beforeSecond + plainSecond.readers);
			}
		}
	}
}

using namespace TestLinq_GenericLambda_TestObjects;

TEST_FILE
{
	auto Minus = [](auto x) { return -x; };
	auto Square = [](auto x) { return x * x; };
	auto Double = [](auto x) { return x * 2; };
	auto Odd = [](auto x) { return x % 2 == 1; };
	auto Add = [](auto x, auto y) { return x + y; };
	auto And = [](auto x, auto y) { return x && y; };
	auto Or = [](auto x, auto y) { return x || y; };
	auto dividable = [](auto x, auto y) { return y % x == 0; };
	auto dividableConverter = [](auto x)->Func<bool(vint)> { return [=](auto y) { return y % x == 0; }; };
	auto dividableCombiner = [=](auto x, auto y) { return [=](auto z) { return And(x(z), y(z)); }; };
	auto Compare = [](auto x, auto y) { return x <=> y; };
	auto ReverseCompare = [](auto x, auto y) { return y <=> x; };
	
	TEST_CASE(L"Test Select()")
	{
		List<vint> src;
		List<vint> dst;
		for (vint i = 1; i <= 10; i++)
		{
			src.Add(i);
		}
		CHECK_LIST_COPYFROM_ITEMS(
			dst,
			(From(src).Select(Square).Select(Double)),
			{2 _ 8 _ 18 _ 32 _ 50 _ 72 _ 98 _ 128 _ 162 _ 200}
			);
		CompareEnumerable(dst, From(src).Select(Square).Select(Double));
	});

	TEST_CASE(L"Test SelectMany()")
	{
		vint src[] = {1,2,3};
		List<vint> dst;

		CHECK_LIST_COPYFROM_ITEMS(
			dst,
			(From(src).SelectMany([](auto i)
			{
				auto xs = Ptr(new List<decltype(i)>);
				xs->Add(i);
				xs->Add(i * 2);
				xs->Add(i * 3);
				return LazyList<decltype(i)>(xs);
			})),
			{1 _ 2 _ 3 _ 2 _ 4 _ 6 _ 3 _ 6 _ 9}
			);
	});

	TEST_CASE(L"Test Where()")
	{
		List<vint> src;
		List<vint> dst;
		for (vint i = 1; i <= 10; i++)
		{
			src.Add(i);
		}
		CHECK_LIST_COPYFROM_ITEMS(
			dst,
			(From(src).Where(Odd).Select(Square)),
			{1 _ 9 _ 25 _ 49 _ 81}
			);
		CHECK_LIST_COPYFROM_ITEMS(
			dst,
			(From(src).Where(Odd)),
			{1 _ 3 _ 5 _ 7 _ 9}
			);
		CompareEnumerable(dst, From(src).Where(Odd));
	});

	TEST_CASE(L"Test Aggregate()")
	{
		List<vint> src;
		for (vint i = 1; i <= 10; i++)
		{
			src.Add(i);
		}
		TEST_ASSERT(From(src).Aggregate((vint)45, Add) == 100);
		TEST_ASSERT(From(src).Aggregate(Add) == 55);
		TEST_ASSERT(From(src).All(Odd) == false);
		TEST_ASSERT(From(src).Any(Odd) == true);
		TEST_ASSERT(From(src).Max() == 10);
		TEST_ASSERT(From(src).Min() == 1);
	});

	TEST_CASE(L"Test Pairwise()")
	{
		List<vint> src;
		Group<bool, vint> dst;
		List<Pair<bool, vint>> pair;
		for (vint i = 1; i <= 10; i++)
		{
			src.Add(i);
		}
		CopyFrom(dst, From(src).Select(Odd).Pairwise(From(src).Select(Square)));
		TEST_ASSERT(dst.Count() == 2);
		TEST_ASSERT(dst.Keys()[0] == false);
		TEST_ASSERT(dst.Keys()[1] == true);
		CHECK_LIST_ITEMS(dst.Get(true), {1 _ 9 _ 25 _ 49 _ 81});
		CHECK_LIST_ITEMS(dst.Get(false), {4 _ 16 _ 36 _ 64 _ 100});
		CopyFrom(pair, From(src).Select(Odd).Pairwise(From(src).Select(Square)));
		CompareEnumerable(pair, From(src).Select(Odd).Pairwise(From(src).Select(Square)));
	});

	TEST_CASE(L"Test Linq with List<Nullable<T>>")
	{
		List<Nullable<vint>> src;
		src.Add(1);
		src.Add(Nullable<vint>());
		src.Add(2);
		src.Add(Nullable<vint>());
		src.Add(3);

		List<vint> dst;
		CHECK_LIST_COPYFROM_ITEMS(
			dst,
			(From(src)
				.Select([](auto&& i) {return i ? i.Value() : -1; })
				),
			{1 _ - 1 _ 2 _ - 1 _ 3}
			);
		CHECK_LIST_COPYFROM_ITEMS(
			dst,
			(From(src)
				.Where([](auto&& i) {return i; })
				.Select([](auto&& i) {return i.Value(); })
				),
			{1 _ 2 _ 3}
			);
	});

	TEST_CASE(L"Test Linq with List<Tuple<T, U>>")
	{
		List<Tuple<vint, WString>> src;
		src.Add({1, WString::Unmanaged(L"c")});
		src.Add({2, WString::Unmanaged(L"b")});
		src.Add({3, WString::Unmanaged(L"a")});

		List<vint> dst;
		CHECK_LIST_COPYFROM_ITEMS(
			dst,
			(From(src)
				.OrderByKey([](auto&& t)->decltype(auto) { return t.template get<1>(); })
				.Select([](auto&& t) { auto&& [x, y] = t; return x; })
				),
			{ 3 _ 2 _ 1 }
			);
	});

	TEST_CASE(L"Test Linq with functions")
	{
		vint divider[] = {2,3,5};
		Func<bool(vint)> selector =
			From(divider)
			.Select(dividableConverter)
			.Aggregate(dividableCombiner);

		List<vint> src;
		List<vint> dst;
		for (vint i = 1; i <= 100; i++)
		{
			src.Add(i);
		}
		CHECK_LIST_COPYFROM_ITEMS(
			dst,
			(From(src).Where(selector)),
			{30 _ 60 _ 90}
			);
	});

	TEST_CASE(L"Test OrderBy(Compare)")
	{
		vint numbers[] = {7, 1, 12, 2, 8, 3, 11, 4, 9, 5, 13, 6, 10};
		List<vint> list;
		CHECK_LIST_COPYFROM_ITEMS(
			list,
			(From(numbers).OrderBy(Compare)),
			{1 _ 2 _ 3 _ 4 _ 5 _ 6 _ 7 _ 8 _ 9 _ 10 _ 11 _ 12 _ 13}
			);
	});

	TEST_CASE(L"Test OrderBy(ReverseCompare)")
	{
		vint numbers[] = { 7, 1, 12, 2, 8, 3, 11, 4, 9, 5, 13, 6, 10 };
		List<vint> list;
		CHECK_LIST_COPYFROM_ITEMS(
			list,
			(From(numbers).OrderBy(ReverseCompare)),
			{ 13 _ 12 _ 11 _ 10 _ 9 _ 8 _ 7 _ 6 _ 5 _ 4 _ 3 _ 2 _ 1 }
			);
	});

	TEST_CASE(L"Test OrderBySelf()")
	{
		vint numbers[] = { 7, 1, 12, 2, 8, 3, 11, 4, 9, 5, 13, 6, 10 };
		List<vint> list;
		CHECK_LIST_COPYFROM_ITEMS(
			list,
			(From(numbers).OrderBySelf()),
			{ 1 _ 2 _ 3 _ 4 _ 5 _ 6 _ 7 _ 8 _ 9 _ 10 _ 11 _ 12 _ 13 }
			);
	});

	TEST_CASE(L"Test OrderByKey()")
	{
		vint numbers[] = { 7, 1, 12, 2, 8, 3, 11, 4, 9, 5, 13, 6, 10 };
		List<vint> list;
		CHECK_LIST_COPYFROM_ITEMS(
			list,
			(From(numbers).OrderByKey(Minus)),
			{ 13 _ 12 _ 11 _ 10 _ 9 _ 8 _ 7 _ 6 _ 5 _ 4 _ 3 _ 2 _ 1 }
			);
	});

	TEST_CASE(L"Test GroupBy()")
	{
		Dictionary<WString, LazyList<vint>> groups;
		List<vint> keys;
		CopyFrom(groups, Range<vint>(1, 10).GroupBy([](auto i) {return itow(i % 3); }));

		CHECK_LIST_COPYFROM_ITEMS(
			keys,
			(From(groups.Keys()).Select(wtoi)),
			{0 _ 1 _ 2}
			);
		CopyFrom(keys, groups[L"0"]);
		CHECK_LIST_ITEMS(keys, {3 _ 6 _ 9});
		CopyFrom(keys, groups[L"1"]);
		CHECK_LIST_ITEMS(keys, {1 _ 4 _ 7 _ 10});
		CopyFrom(keys, groups[L"2"]);
		CHECK_LIST_ITEMS(keys, {2 _ 5 _ 8});
	});

	TEST_CASE(L"Test First() / Last() / Count() / IsEmpty()")
	{
		{
			List<vint> src;
			for (vint i = 1; i <= 10; i++)
			{
				src.Add(i);
			}
			auto dst = From(src).Select(Square).Select(Double);
			TEST_ASSERT(dst.First() == 2);
			TEST_ASSERT(dst.Last() == 200);
			TEST_ASSERT(dst.Count() == 10);
			TEST_ASSERT(dst.IsEmpty() == false);
		}
		{
			List<vint> src;
			for (vint i = 1; i <= 10; i++)
			{
				src.Add(i);
			}
			auto dst = From(src).Where([](auto) { return false; });
			TEST_ASSERT(dst.Count() == 0);
			TEST_ASSERT(dst.IsEmpty() == true);
		}
	});

	TEST_CASE(L"Linear operators agree with plain enumeration for empty and populated containers")
	{
		CountedContainer<Array<vint>> array;
		CountedContainer<List<vint>> list;
		CountedContainer<SortedList<vint>> sorted;
		CheckUnaryOperators(array, -1);
		CheckUnaryOperators(list, -1);
		CheckUnaryOperators(sorted, -1);
		vint input[] = {3, 1, 3, 2, 1};
		CopyFrom(static_cast<Array<vint>&>(array), input, input + 5, false);
		CopyFrom(static_cast<List<vint>&>(list), input, input + 5, false);
		CopyFrom(static_cast<SortedList<vint>&>(sorted), input, input + 5, false);
		CheckUnaryOperators(array, -1);
		CheckUnaryOperators(list, -1);
		CheckUnaryOperators(sorted, -1);
	});

	TEST_CASE(L"Binary operators use linear and sorted operands independently in either order")
	{
		CountedContainer<Array<vint>> array;
		CountedContainer<List<vint>> list;
		CountedContainer<SortedList<vint>> first, second;
		for (vint x : { 3, 1, 3, 2, 1 })
		{
			list.Add(x);
			first.Add(x);
		}
		CheckBinaryOperators(array, first);
		CheckBinaryOperators(first, array);
		array.Resize(3);
		array[0] = 4;
		array[1] = 2;
		array[2] = 4;
		for (vint x : { 2, 0, 2, 4 }) second.Add(x);
		CheckBinaryOperators(array, list);
		CheckBinaryOperators(list, array);
		CheckBinaryOperators(list, second);
		CheckBinaryOperators(second, list);
		CheckBinaryOperators(first, array);
		CheckBinaryOperators(array, first);
		CheckBinaryOperators(first, second);
		CheckBinaryOperators(second, first);
		List<vint> result;
		CopyFrom(result, From(first).Union(second));
		CHECK_LIST_ITEMS(result, {1 _ 2 _ 3 _ 0 _ 4});
		CopyFrom(result, From(list).Union(second));
		CHECK_LIST_ITEMS(result, {3 _ 1 _ 2 _ 0 _ 4});
		CopyFrom(result, From(second).Except(first));
		CHECK_LIST_ITEMS(result, {0 _ 4});
		CopyFrom(result, From(first).Intersect(second));
		CHECK_LIST_ITEMS(result, {2});
	});

	TEST_CASE(L"Dictionary and Group keep reference pairs, key order and per-key insertion order")
	{
		CountedContainer<Dictionary<vint, vint>> dictionary, other;
		CountedContainer<Group<vint, vint>> group, another;
		vint key = -1, value = -2;
		Pair<const vint&, const vint&> fallback(key, value);
		CheckUnaryOperators(dictionary, fallback);
		CheckUnaryOperators(group, fallback);
		dictionary.Add(3, 30);
		dictionary.Add(2, 24);
		dictionary.Add(1, 10);
		other.Add(3, 31);
		other.Add(2, 24);
		group.Add(3, 30);
		group.Add(1, 12);
		group.Add(2, 24);
		group.Add(1, 10);
		group.Add(1, 12);
		another.Add(1, 12);
		another.Add(1, 11);
		another.Add(2, 24);
		TEST_ASSERT(group.Count() == 3 && From(group).Count() == 5);
		TEST_ASSERT(&From(dictionary).First().key == &dictionary.Keys()[0]);
		TEST_ASSERT(&From(group).Last().value == &group.Get(3)[0]);
		auto encode = [](auto pair) { return pair.key * 100 + pair.value; };
		List<vint> result;
		CopyFrom(result, From(group).Select(encode));
		CHECK_LIST_ITEMS(result, {112 _ 110 _ 112 _ 224 _ 330});
		CopyFrom(result, From(group).Distinct().Select(encode));
		CHECK_LIST_ITEMS(result, {112 _ 110 _ 224 _ 330});
		CopyFrom(result, From(dictionary).Intersect(group).Select(encode));
		CHECK_LIST_ITEMS(result, {110 _ 224 _ 330});
		CopyFrom(result, From(group).Except(dictionary).Select(encode));
		CHECK_LIST_ITEMS(result, {112});
		CheckUnaryOperators(dictionary, fallback);
		CheckUnaryOperators(group, fallback);
		CheckBinaryOperators(dictionary, group);
		CheckBinaryOperators(group, dictionary);
		CheckBinaryOperators(dictionary, other);
		CheckBinaryOperators(other, dictionary);
		CheckBinaryOperators(group, another);
		CheckBinaryOperators(another, group);
	});

	TEST_CASE(L"Filters and projections prevent invalid shortcuts on the original sorted storage")
	{
		CountedContainer<SortedList<vint>> source;
		for (vint i = 0; i < 6; i++) source.Add(i);
		vint filters = 0, projections = 0;
		auto query = From(source)
			.Where([&](vint x) { filters++; return x != 0; })
			.Select([&](vint x) { projections++; return x % 3; });
		TEST_ASSERT(query.Count() == 5 && filters == 6 && projections == 5);
		TEST_ASSERT(query.Skip(2).First() == 0 && filters == 10 && projections == 8);
		List<vint> result;
		CopyFrom(result, query.Distinct());
		CHECK_LIST_ITEMS(result, {1 _ 2 _ 0});
		TEST_ASSERT(filters == 16 && projections == 13);
		CopyFrom(result, From(source).Intersect(query));
		CHECK_LIST_ITEMS(result, {0 _ 1 _ 2});
		TEST_ASSERT(filters == 22 && projections == 18);
		CopyFrom(result, query.Except(Range<vint>(1, 1)));
		CHECK_LIST_ITEMS(result, {2 _ 0});
		TEST_ASSERT(filters == 28 && projections == 23 && source.readers == 0);
	});
}
