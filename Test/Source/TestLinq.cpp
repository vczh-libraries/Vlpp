#include "AssertCollection.h"

namespace TestLinq_TestObjects
{
	vint Minus(vint a)
	{
		return -a;
	}

	vint Square(vint a)
	{
		return a * a;
	}

	vint Double(vint a)
	{
		return a * 2;
	}

	bool Odd(vint a)
	{
		return a % 2 == 1;
	}

	vint Add(vint a, vint b)
	{
		return a + b;
	}

	bool And(bool a, bool b)
	{
		return a && b;
	}

	bool Or(bool a, bool b)
	{
		return a || b;
	}

	bool dividable(vint a, vint b)
	{
		return b % a == 0;
	}

	auto dividableConverter(vint a)
	{
		return Func([=](vint b) {return dividable(a, b); });
	}

	auto dividableCombiner(Func<bool(vint)> a, Func<bool(vint)> b)
	{
		return Func([=](vint c) { return And(a(c), b(c)); });
	}

	std::strong_ordering Compare(vint a, vint b)
	{
		return a <=> b;
	}

	std::strong_ordering ReverseCompare(vint a, vint b)
	{
		return b <=> a;
	}
}

using namespace TestLinq_TestObjects;

TEST_FILE
{
	TEST_CASE(L"Test Select()")
	{
		List<vint> src;
		List<vint> dst;
		for (vint i = 1; i <= 10; i++)
		{
			src.Add(i);
		}
		CopyFrom(dst, From(src).Select(Square).Select(Double));
		CHECK_LIST_ITEMS(dst, {2 _ 8 _ 18 _ 32 _ 50 _ 72 _ 98 _ 128 _ 162 _ 200});
		CompareEnumerable(dst, From(src).Select(Square).Select(Double));
	});

	TEST_CASE(L"Test SelectMany()")
	{
		vint src[] = {1,2,3};
		List<vint> dst;

		CopyFrom(dst, From(src).SelectMany([](vint i)
		{
			auto xs = Ptr(new List<vint>());
			xs->Add(i);
			xs->Add(i * 2);
			xs->Add(i * 3);
			return LazyList<vint>(xs);
		}));
		CHECK_LIST_ITEMS(dst, {1 _ 2 _ 3 _ 2 _ 4 _ 6 _ 3 _ 6 _ 9});
	});

	TEST_CASE(L"Test Where()")
	{
		List<vint> src;
		List<vint> dst;
		for (vint i = 1; i <= 10; i++)
		{
			src.Add(i);
		}
		CopyFrom(dst, From(src).Where(Odd).Select(Square));
		CHECK_LIST_ITEMS(dst, {1 _ 9 _ 25 _ 49 _ 81});
		CopyFrom(dst, From(src).Where(Odd));
		CHECK_LIST_ITEMS(dst, {1 _ 3 _ 5 _ 7 _ 9});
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
		CopyFrom(dst, From(src)
			.Select([](Nullable<vint> i) {return i ? i.Value() : -1; })
			);
		CHECK_LIST_ITEMS(dst, {1 _ - 1 _ 2 _ - 1 _ 3});

		CopyFrom(dst, From(src)
			.Where([](Nullable<vint> i) {return i; })
			.Select([](Nullable<vint> i) {return i.Value(); })
			);
		CHECK_LIST_ITEMS(dst, {1 _ 2 _ 3});
	});

	TEST_CASE(L"Test Linq with List<Tuple<T, U>>")
	{
		List<Tuple<vint, WString>> src;
		src.Add({1, WString::Unmanaged(L"c")});
		src.Add({2, WString::Unmanaged(L"b")});
		src.Add({3, WString::Unmanaged(L"a")});

		List<vint> dst;
		CopyFrom(dst, From(src)
			.OrderByKey([](Tuple<vint, WString> t) { return t.template get<1>(); })
			.Select([](Tuple<vint, WString> t) { auto&& [x, y] = t; return x; })
		);
		CHECK_LIST_ITEMS(dst, { 3 _ 2 _ 1 });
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
		CopyFrom(dst, From(src).Where(selector));
		CHECK_LIST_ITEMS(dst, {30 _ 60 _ 90});
	});

	TEST_CASE(L"Test OrderBy(Compare)")
	{
		vint numbers[] = { 7, 1, 12, 2, 8, 3, 11, 4, 9, 5, 13, 6, 10 };
		List<vint> list;
		CopyFrom(list, From(numbers).OrderBy(Compare));
		CHECK_LIST_ITEMS(list, { 1 _ 2 _ 3 _ 4 _ 5 _ 6 _ 7 _ 8 _ 9 _ 10 _ 11 _ 12 _ 13 });
	});

	TEST_CASE(L"Test OrderBy(ReverseCompare)")
	{
		vint numbers[] = { 7, 1, 12, 2, 8, 3, 11, 4, 9, 5, 13, 6, 10 };
		List<vint> list;
		CopyFrom(list, From(numbers).OrderBy(ReverseCompare));
		CHECK_LIST_ITEMS(list, { 13 _ 12 _ 11 _ 10 _ 9 _ 8 _ 7 _ 6 _ 5 _ 4 _ 3 _ 2 _ 1 });
	});

	TEST_CASE(L"Test OrderBySelf()")
	{
		vint numbers[] = { 7, 1, 12, 2, 8, 3, 11, 4, 9, 5, 13, 6, 10 };
		List<vint> list;
		CopyFrom(list, From(numbers).OrderBySelf());
		CHECK_LIST_ITEMS(list, { 1 _ 2 _ 3 _ 4 _ 5 _ 6 _ 7 _ 8 _ 9 _ 10 _ 11 _ 12 _ 13 });
	});

	TEST_CASE(L"Test OrderByKey()")
	{
		vint numbers[] = { 7, 1, 12, 2, 8, 3, 11, 4, 9, 5, 13, 6, 10 };
		List<vint> list;
		CopyFrom(list, From(numbers).OrderByKey(Minus));
		CHECK_LIST_ITEMS(list, { 13 _ 12 _ 11 _ 10 _ 9 _ 8 _ 7 _ 6 _ 5 _ 4 _ 3 _ 2 _ 1 });
	});

	TEST_CASE(L"Test GroupBy()")
	{
		Dictionary<WString, LazyList<vint>> groups;
		List<vint> keys;
		CopyFrom(groups, Range<vint>(1, 10).GroupBy([](vint i) {return itow(i % 3); }));

		CopyFrom(keys, From(groups.Keys()).Select(wtoi));
		CHECK_LIST_ITEMS(keys, {0 _ 1 _ 2});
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
			auto dst = From(src).Where([](vint i) { return false; });
			TEST_ASSERT(dst.Count() == 0);
			TEST_ASSERT(dst.IsEmpty() == true);
		}
	});

	TEST_CASE(L"Any and All stop at early and late decisions and handle empty sources")
	{
		for (vint count : { 0, 4 })
		{
			auto input = Range<vint>(1, count);
			for (vint answer : { 1, 4, 5 })
			{
				vint calls = 0;
				PlainEnumerable<vint> any(input), all(input);
				any.maxNext = all.maxNext = answer > count ? count + 1 : answer;
				TEST_ASSERT(From(any).Any([&](vint x) { calls++; return x == answer; }) == (answer <= count));
				TEST_ASSERT(calls == any.values && any.nextCalls == any.maxNext);
				calls = 0;
				TEST_ASSERT(From(all).All([&](vint x) { calls++; return x != answer; }) == (answer > count));
				TEST_ASSERT(calls == all.values && all.nextCalls == all.maxNext);
			}
		}
	});

	TEST_CASE(L"Prefix operations do not read past the answer")
	{
		auto input = Range<vint>(1, 4);
		PlainEnumerable<vint> source(input), unused(input);
		unused.maxReaders = 0;
		source.maxNext = 0;
		auto query = From(source).Concat(unused);
		TEST_ASSERT(query.Take(0).Count() == 0 && source.readers == 0);
		source.maxNext++;
		TEST_ASSERT(query.Take(1).Count() == 1 && source.nextCalls == 1);
		source.maxNext++;
		TEST_ASSERT(query.First() == 1 && source.nextCalls == 2);
		source.maxNext++;
		TEST_ASSERT(!query.IsEmpty() && source.nextCalls == 3);
		source.maxNext += 3;
		TEST_ASSERT(query.Skip(2).First() == 3 && source.nextCalls == 6);
		TEST_ASSERT(unused.readers == 0);
	});

	TEST_CASE(L"SelectMany opens one inner source at a time and skips empty sequences")
	{
		auto input = Range<vint>(0, 4);
		PlainEnumerable<vint> outer(input), inner(input);
		outer.maxNext = 2;
		inner.maxNext = 1;
		vint calls = 0;
		auto query = From(outer).SelectMany([&](vint x)
		{
			calls++;
			return x == 0 ? LazyList<vint>() : From(inner);
		});
		TEST_ASSERT(calls == 0 && outer.readers == 0 && inner.readers == 0);
		TEST_ASSERT(query.Take(1).First() == 0);
		TEST_ASSERT(calls == 2 && outer.values == 2 && inner.values == 1);
		auto many = Range<vint>(0, 5).SelectMany([](vint x) { return Range<vint>(x * 10, x % 2 == 0 ? 0 : 2); });
		List<vint> values;
		CopyFrom(values, many);
		CHECK_LIST_ITEMS(values, {10 _ 11 _ 30 _ 31});
	});

	TEST_CASE(L"Pairwise checks both indexed limits before advancing the opposite reader")
	{
		auto input = Range<vint>(10, 4);
		for (vint count : { 0, 2 })
		{
			CountedContainer<Array<vint>> shorter;
			shorter.Resize(count);
			for (vint i = 0; i < count; i++) shorter[i] = i;
			PlainEnumerable<vint> left(input), right(input);
			left.maxNext = right.maxNext = count;
			TEST_ASSERT(From(left).Pairwise(shorter).Count() == count);
			TEST_ASSERT(From(shorter).Pairwise(right).Count() == count);
			TEST_ASSERT(left.values == count && right.values == count && shorter.readers == 0);
			vint calls = 0;
			auto projected = input.Select([&](vint x) { calls++; return x; });
			TEST_ASSERT(projected.Pairwise(From(shorter)).Count() == count && calls == count);
			TEST_ASSERT(From(shorter).Pairwise(projected).Count() == count && calls == count * 2);
		}
	});

	TEST_CASE(L"GroupBy defers the selector and saved groups own their values")
	{
		vint calls = 0;
		List<Pair<vint, LazyList<vint>>> saved;
		{
			List<vint> source;
			CopyFrom(source, Range<vint>(1, 7));
			auto groups = From(source).GroupBy([&](vint x) { calls++; return x % 3; });
			TEST_ASSERT(calls == 0);
			CopyFrom(saved, groups);
			TEST_ASSERT(calls == 7);
		}
		TEST_ASSERT(saved.Count() == 3 && saved[0].key == 1 && saved[1].key == 2 && saved[2].key == 0);
		List<vint> items;
		CopyFrom(items, saved[2].value);
		CHECK_LIST_ITEMS(items, {3 _ 6});
		CopyFrom(items, saved[0].value);
		CHECK_LIST_ITEMS(items, {1 _ 4 _ 7});
		CopyFrom(items, saved[1].value);
		CHECK_LIST_ITEMS(items, {2 _ 5});
		TEST_ASSERT(saved[0].value.Count() == 3 && calls == 7);
	});

	TEST_CASE(L"Repeat reruns ordinary selectors until explicitly evaluated")
	{
		List<vint> source, result;
		source.Add(0);
		vint calls = 0;
		auto query = From(source).Select([&](vint) { return ++calls; });
		CopyFrom(result, query.Repeat(3));
		CHECK_LIST_ITEMS(result, {1 _ 2 _ 3});
		TEST_ASSERT(calls == 3);
		calls = 0;
		CopyFrom(result, query.Evaluate(true).Repeat(3));
		CHECK_LIST_ITEMS(result, {1 _ 1 _ 1});
		TEST_ASSERT(calls == 1);
		calls = 0;
		TEST_ASSERT(query.Repeat(0).IsEmpty() && calls == 0);
		source.Add(1);
		source.Add(2);
		CopyFrom(result, query.Repeat(3).Take(1));
		CHECK_LIST_ITEMS(result, {1});
		TEST_ASSERT(calls == 1);
		calls = 0;
		auto failure = Range<vint>(0, 1).Select([&](vint)
		{
			if (++calls == 2) throw Error(L"Second pass.");
			return calls;
		});
		TEST_ERROR(failure.Repeat(3).Count());
		TEST_ASSERT(calls == 2);
	});

	TEST_CASE(L"Evaluate reuses evaluated inputs and stores computed or explicitly copied values")
	{
		vint calls = 0;
		LazyList<vint> cached, copied;
		{
			List<vint> source;
			CopyFrom(source, Range<vint>(1, 3));
			auto values = From(source);
			auto query = values.Select([&](vint x) { calls++; return x * 10; });
			TEST_ASSERT(!Ptr(query.CreateEnumerator())->Evaluated());
			cached = query.Evaluate(false);
			copied = values.Evaluate(true);
			TEST_ASSERT(calls == 3 && Ptr(cached.CreateEnumerator())->Evaluated());
			auto same = values.Skip(1).Take(1).Repeat(2).Concat(values).Evaluate(false);
			auto pairs = values.Pairwise(values).Evaluate(false);
			TEST_ASSERT(Ptr(same.CreateEnumerator())->Evaluated());
			TEST_ASSERT(Ptr(pairs.CreateEnumerator())->Evaluated());
			source[0] = 8;
			source[1] = 9;
			TEST_ASSERT(same.First() == 9 && pairs.First().key == 8);
		}
		List<vint> items;
		CopyFrom(items, cached);
		CHECK_LIST_ITEMS(items, {10 _ 20 _ 30});
		TEST_ASSERT(cached.Last() == 30 && calls == 3);
		CopyFrom(items, copied);
		CHECK_LIST_ITEMS(items, {1 _ 2 _ 3});
	});

	TEST_CASE(L"Reverse, ordering and set lookup take a single shared snapshot")
	{
		List<vint> source, result;
		source.Add(3);
		source.Add(1);
		source.Add(2);
		vint calls = 0;
		auto query = From(source).Select([&](vint x) { calls++; return x; });
		auto reversed = query.Reverse();
		auto sorted = query.OrderBySelf();
		auto descending = query.OrderBy(ReverseCompare);
		auto byKey = query.OrderByKey(Minus);
		auto common = Range<vint>(2, 3).Intersect(query);
		auto others = Range<vint>(2, 3).Except(query);
		TEST_ASSERT(calls == 18);
		source[0] = 4;
		for (vint i = 0; i < 2; i++)
		{
			CopyFrom(result, reversed);
			CHECK_LIST_ITEMS(result, {2 _ 1 _ 3});
			CopyFrom(result, sorted);
			CHECK_LIST_ITEMS(result, {1 _ 2 _ 3});
			CopyFrom(result, descending);
			CHECK_LIST_ITEMS(result, {3 _ 2 _ 1});
			CopyFrom(result, byKey);
			CHECK_LIST_ITEMS(result, {3 _ 2 _ 1});
			CopyFrom(result, common);
			CHECK_LIST_ITEMS(result, {2 _ 3});
			CopyFrom(result, others);
			CHECK_LIST_ITEMS(result, {4});
			TEST_ASSERT(calls == 18);
		}
	});

	TEST_CASE(L"OrderBy keeps the original positions of two equivalent keys")
	{
		auto transitions = Range<vint>(3, 2);
		List<vint> result;
		CopyFrom(result, transitions.OrderByKey([](vint) { return 0; }));
		CHECK_LIST_ITEMS(result, {3 _ 4});
	});
}
