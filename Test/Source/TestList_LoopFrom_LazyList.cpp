#include "AssertCollection.h"

namespace TestList_LoopFrom_LazyList_TestObjects
{
	struct FrameCounter
	{
		vint&							destructions;

		FrameCounter(vint& counter)
			: destructions(counter)
		{
		}

		~FrameCounter()
		{
			destructions++;
		}
	};

	LazyList<vint> YieldValues(Ptr<FrameCounter> lifetime, vint& resumes, vint count, bool fail = false)
	{
		for (vint i = 1; i <= count; i++)
		{
			resumes++;
			co_yield i;
		}
		resumes++;
		if (fail) throw Error(L"Producer failed.");
	}

	using YieldedOwner = Moveonly<Ptr<FrameCounter>>;

	LazyList<YieldedOwner> YieldOwners(vint& destructions)
	{
		co_yield YieldedOwner(Ptr(new FrameCounter(destructions)));
		co_yield YieldedOwner(Ptr(new FrameCounter(destructions)));
	}

	LazyList<vint> EmptyValues()
	{
		co_return;
	}

	LazyList<vint> TemporaryQuery(vint offset)
	{
		auto fromReference = [](const IEnumerable<vint>& input) { return From(input); };
		return fromReference(Range<vint>(1, 4).Where([](vint i) { return i % 2 == 0; }))
			.Select([offset](vint i) { return offset + i; })
			.Concat(Range<vint>(1, 3));
	}

	void CheckReader(IEnumerator<vint>& reader, vint index, vint value)
	{
		TEST_ASSERT(reader.Next());
		TEST_ASSERT(reader.Index() == index);
		TEST_ASSERT(reader.Current() == value);
	}
}

using namespace TestList_LoopFrom_LazyList_TestObjects;

TEST_FILE
{
	TEST_CASE(L"Test for loop on Linq")
	{
		List<vint> a, b;
		for (vint i = 0; i < 10; i++) a.Add(i);
		for (auto i : From(a).Where([](vint x) {return x % 2 == 0; }))
		{
			b.Add(i);
		}
		CHECK_LIST_ITEMS(b, { 0 _ 2 _ 4 _ 6 _ 8 });
	});

	TEST_CASE(L"Test indexed for loop on Linq")
	{
		List<vint> a, b;
		for (vint i = 0; i < 10; i++) a.Add(i);
		for (auto [i, j] : indexed(From(a).Where([](vint x) {return x % 2 == 0; })))
		{
			b.Add(i * 10 + j);
		}
		CHECK_LIST_ITEMS(b, { 0 _ 21 _ 42 _ 63 _ 84 });
	});

	TEST_CASE(L"Test Range<T>()")
	{
		List<vint> list;
		CopyFrom(list, Range<vint>(1, 10));
		CHECK_LIST_ITEMS(list, {1 _ 2 _ 3 _ 4 _ 5 _ 6 _ 7 _ 8 _ 9 _ 10});
	});

	TEST_CASE(L"Test FromIterator<T>() / FromPointer() / FromArray()")
	{
		vint numbers[] = {1, 2, 3, 4, 5};
		List<vint> list;

		CopyFrom(list, FromIterator<vint>::Wrap(&numbers[0], &numbers[5]));
		CHECK_LIST_ITEMS(list, {1 _ 2 _ 3 _ 4 _ 5});

		CopyFrom(list, FromPointer(&numbers[0], &numbers[5]));
		CHECK_LIST_ITEMS(list, {1 _ 2 _ 3 _ 4 _ 5});

		CopyFrom(list, FromArray(numbers));
		CHECK_LIST_ITEMS(list, {1 _ 2 _ 3 _ 4 _ 5});
	});

	TEST_CASE(L"Ordinary queries copy the definition and keep independent reader positions")
	{
		vint filters = 0, projections = 0;
		auto original = Range<vint>(1, 6)
			.Where([&](vint i) { filters++; return i % 2 == 0; })
			.Select([&projections, n = 0](vint i) mutable { projections++; return i + n++; });
		auto copy = original;
		auto moved = std::move(copy);
		auto a = Ptr(original.CreateEnumerator());
		auto b = Ptr(moved.CreateEnumerator());
		TEST_ASSERT(filters == 0 && projections == 0);
		CheckReader(*a.Obj(), 0, 2);
		const auto& first = a->Current();
		CheckReader(*b.Obj(), 0, 2);
		CheckReader(*b.Obj(), 1, 5);
		TEST_ASSERT(first == 2 && a->Index() == 0);
		CheckReader(*a.Obj(), 1, 5);
		CheckReader(*a.Obj(), 2, 8);
		TEST_ASSERT(b->Current() == 5 && b->Index() == 1);
		CheckReader(*b.Obj(), 2, 8);
		TEST_ASSERT(!a->Next() && !a->Next() && !b->Next() && !b->Next());
		TEST_ASSERT(filters == 12 && projections == 6);

		copy = moved;
		original = std::move(copy);
		vint visits = 0;
		for (auto [x, i] : indexed(original))
		{
			for (auto [y, j] : indexed(original))
			{
				TEST_ASSERT(x == 2 + 3 * i && y == 2 + 3 * j);
				TEST_ASSERT(visits++ == 3 * i + j);
			}
		}
		TEST_ASSERT(visits == 9);
		TEST_ASSERT(filters == 36 && projections == 18);
	});

	TEST_CASE(L"Deferred operations preserve temporary queries, lambdas, iterator bounds and owning pointers")
	{
		auto saved = TemporaryQuery(10);
		List<vint> result;
		CopyFrom(result, saved);
		CHECK_LIST_ITEMS(result, {12 _ 14 _ 1 _ 2 _ 3});
		auto pairs = TemporaryQuery(20).Pairwise(Range<vint>(1, 2));
		CopyFrom(result, pairs.Select([](auto pair) { return pair.key + pair.value; }));
		CHECK_LIST_ITEMS(result, {23 _ 26});
		auto combined = Range<vint>(1, 2).Union(Range<vint>(2, 2));
		CopyFrom(result, combined);
		CHECK_LIST_ITEMS(result, {1 _ 2 _ 3});

		vint buffer[] = { 1, 2, 3, 4 };
		auto begin = buffer + 1;
		auto end = begin + 2;
		auto bounds = FromIterator<vint>::Wrap(begin, end);
		begin = end = nullptr;
		buffer[1] = 5;
		CopyFrom(result, bounds);
		CHECK_LIST_ITEMS(result, {5 _ 3});

		Ptr<IEnumerator<vint>> reader;
		{
			auto owned = Ptr(new List<vint>);
			owned->Add(42);
			auto query = LazyList<vint>(owned);
			reader = Ptr(query.CreateEnumerator());
		}
		CheckReader(*reader.Obj(), 0, 42);
		TEST_ASSERT(!reader->Next());
	});

	TEST_CASE(L"Direct coroutine shares one producer across First, Pairwise, CopyFrom and Repeat")
	{
		vint resumes = 0, destructions = 0;
		auto xs = YieldValues(Ptr(new FrameCounter(destructions)), resumes, 3);
		TEST_ASSERT(resumes == 0 && destructions == 0);
		TEST_ASSERT(xs.First() == 1);
		TEST_ASSERT(resumes == 1 && destructions == 0);
		vint expected = 1;
		for (auto [a, b] : xs.Pairwise(xs))
		{
			TEST_ASSERT(a == expected && b == expected);
			expected++;
		}
		TEST_ASSERT(expected == 4 && resumes == 4 && destructions == 1);
		Array<vint> result;
		CopyFrom(result, xs);
		CHECK_LIST_ITEMS(result, {1 _ 2 _ 3});
		CopyFrom(result, xs.Repeat(2));
		CHECK_LIST_ITEMS(result, {1 _ 2 _ 3 _ 1 _ 2 _ 3});
		TEST_ASSERT(resumes == 4 && destructions == 1);
		auto empty = EmptyValues();
		TEST_ASSERT(empty.IsEmpty() && empty.Count() == 0);
		auto reader = Ptr(empty.CreateEnumerator());
		TEST_ASSERT(!reader->Next() && !reader->Next());
	});

	TEST_CASE(L"Direct coroutine keeps references stable across blocks and outlives its query")
	{
		vint resumes = 0, destructions = 0;
		Ptr<IEnumerator<vint>> slow, fast;
		{
			auto xs = YieldValues(Ptr(new FrameCounter(destructions)), resumes, 100);
			slow = Ptr(xs.CreateEnumerator());
			fast = Ptr(xs.CreateEnumerator());
		}
		CheckReader(*slow.Obj(), 0, 1);
		const auto& first = slow->Current();
		for (vint i = 0; i < 100; i++) CheckReader(*fast.Obj(), i, i + 1);
		TEST_ASSERT(resumes == 100 && destructions == 0);
		TEST_ASSERT(!fast->Next() && !fast->Next());
		TEST_ASSERT(first == 1 && &first == &slow->Current() && slow->Index() == 0);
		TEST_ASSERT(resumes == 101 && destructions == 1);
		for (vint i = 1; i < 100; i++) CheckReader(*slow.Obj(), i, i + 1);
		TEST_ASSERT(!slow->Next() && !slow->Next());
		TEST_ASSERT(resumes == 101 && destructions == 1);
	});

	TEST_CASE(L"Filtered replay shares move-only values until the last reader releases them")
	{
		vint destructions = 0;
		Ptr<IEnumerator<YieldedOwner>> slow, fast;
		{
			auto items = YieldOwners(destructions);
			slow = Ptr(items.CreateEnumerator());
			auto filtered = items.Where([](const YieldedOwner& item) { return item.value != nullptr; });
			fast = Ptr(filtered.Repeat(2).Take(3).CreateEnumerator());
		}
		TEST_ASSERT(slow->Next());
		const auto& first = slow->Current();
		TEST_ASSERT(fast->Next() && fast->Current().value == first.value);
		TEST_ASSERT(fast->Next());
		auto second = fast->Current().value.Obj();
		TEST_ASSERT(second != first.value.Obj());
		TEST_ASSERT(fast->Next() && fast->Current().value == first.value);
		TEST_ASSERT(!fast->Next());
		fast = nullptr;
		TEST_ASSERT(destructions == 0);
		TEST_ASSERT(slow->Next() && slow->Current().value.Obj() == second);
		slow = nullptr;
		TEST_ASSERT(destructions == 2);
	});

	TEST_CASE(L"Direct coroutine releases an unstarted or partially consumed frame exactly once")
	{
		vint resumes = 0, destructions = 0;
		{
			auto xs = YieldValues(Ptr(new FrameCounter(destructions)), resumes, 3);
			auto reader = Ptr(xs.CreateEnumerator());
			TEST_ASSERT(resumes == 0 && destructions == 0);
		}
		TEST_ASSERT(resumes == 0 && destructions == 1);
		for (auto value : YieldValues(Ptr(new FrameCounter(destructions)), resumes, 3))
		{
			TEST_ASSERT(value == 1 && destructions == 1);
			break;
		}
		TEST_ASSERT(resumes == 1 && destructions == 2);
	});

	TEST_CASE(L"Direct coroutine replays the same failure at the same position without resuming again")
	{
		for (vint count = 0; count <= 1; count++)
		{
			vint resumes = 0, destructions = 0;
			auto xs = YieldValues(Ptr(new FrameCounter(destructions)), resumes, count, true);
			auto a = Ptr(xs.CreateEnumerator());
			auto b = Ptr(xs.CreateEnumerator());
			TEST_ASSERT(resumes == 0);
			if (count) CheckReader(*a.Obj(), 0, 1);
			TEST_ERROR(a->Next());
			TEST_ASSERT(resumes == count + 1 && destructions == 1);
			if (count) CheckReader(*b.Obj(), 0, 1);
			TEST_ERROR(b->Next());
			TEST_ERROR(a->Next());
			TEST_ERROR(xs.Count());
			TEST_ASSERT(resumes == count + 1 && destructions == 1);
		}
	});

	TEST_CASE(L"Projection exceptions reach Next and clean up range loops on the first read")
	{
		vint calls = 0;
		auto xs = Range<vint>(1, 2).Select([&](vint i) -> vint
		{
			calls++;
			throw Error(L"Projection failed.");
		});
		auto reader = Ptr(xs.CreateEnumerator());
		TEST_ASSERT(calls == 0);
		TEST_ERROR(reader->Next());
		TEST_ERROR(reader->Next());
		TEST_ASSERT(calls == 1);
		TEST_ERROR(for (auto item : xs) { TEST_ASSERT(false); });
		TEST_ERROR(for (auto item : indexed(xs)) { TEST_ASSERT(false); });
		TEST_ASSERT(calls == 3);
	});
}
