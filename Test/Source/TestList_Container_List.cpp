#include "TestList_Container_ListCommon.h"

namespace TestList_TestObjects
{
	template<typename TList>
	void TestNormalList(TList& list)
	{
		list.Clear();
		for (vint i = 0; i < 10; i++)
		{
			list.Insert(i / 2, i);
		}
		CHECK_LIST_ITEMS(list, { 1 _ 3 _ 5 _ 7 _ 9 _ 8 _ 6 _ 4 _ 2 _ 0 });

		for (vint i = 0; i < 10; i++)
		{
			list.Set(i, 9 - i);
		}
		CHECK_LIST_ITEMS(list, { 9 _ 8 _ 7 _ 6 _ 5 _ 4 _ 3 _ 2 _ 1 _ 0 });

		for (vint i = 0; i < 10; i++)
		{
			list.Set(i, i * 2);
		}
		CHECK_LIST_ITEMS(list, { 0 _ 2 _ 4 _ 6 _ 8 _ 10 _ 12 _ 14 _ 16 _ 18 });
	}

	struct Resource
	{
		vint&							destroyed;

		Resource(vint& created, vint& _destroyed)
			: destroyed(_destroyed)
		{
			created++;
		}

		~Resource()
		{
			destroyed++;
		}
	};

	struct ResourceOwner
	{
		vint							value = 0;
		Ptr<Resource>					resource;

		ResourceOwner() = default;
		ResourceOwner(vint x, vint& created, vint& destroyed)
			: value(x)
			, resource(new Resource(created, destroyed))
		{
		}

		ResourceOwner(ResourceOwner&&) = default;
		ResourceOwner& operator=(ResourceOwner&&) = default;

		auto operator<=>(const ResourceOwner& other) const
		{
			return value <=> other.value;
		}

		bool operator==(const ResourceOwner& other) const
		{
			return value == other.value;
		}
	};

	template<typename S, typename D>
	void CheckStorageTransfer()
	{
		using T = typename S::ElementType;
		static_assert(std::is_constructible_v<D, S&&> && std::is_assignable_v<D&, S&&>);
		static_assert(!std::is_constructible_v<D, S&> && !std::is_assignable_v<D&, S&>);
		static_assert(!std::is_constructible_v<D, const S&&> && !std::is_assignable_v<D&, const S&&>);
		constexpr bool tracked = std::is_same_v<T, ResourceOwner>;
		constexpr bool sortedSource = std::is_same_v<S, SortedList<T>>;
		constexpr bool sortedDestination = std::is_same_v<D, SortedList<T>>;
		for (bool empty : { false, true })
		{
			for (bool assign : { false, true })
			{
				vint created = 0, destroyed = 0;
				auto make = [&](vint x)
				{
					if constexpr (tracked) return T(x, created, destroyed);
					else return T(x);
				};
				auto append = [&]<typename C>(C& container, vint x)
				{
					if constexpr (std::is_same_v<C, Array<T>>)
					{
						container.Resize(container.Count() + 1);
						container.Set(container.Count() - 1, make(x));
					}
					else
					{
						container.Add(make(x));
					}
				};
				{
					S source;
					vint original[] = { 4, 1, 3, 1 };
					vint sorted[] = { 1, 1, 3, 4 };
					if (!empty)
					{
						for (auto x : original) append(source, x);
					}
					auto buffer = empty ? nullptr : &source.Get(0);
					auto check = [&](D& destination)
					{
						if constexpr (tracked)
						{
							TEST_ASSERT(destroyed == (assign ? 2 : 0));
							TEST_ASSERT(created - destroyed == destination.Count());
						}
						TEST_ASSERT(source.Count() == 0);
						TEST_ASSERT(destination.Count() == (empty ? 0 : 4));
						if (!empty)
						{
							TEST_ASSERT(&destination.Get(0) == buffer);
							for (vint i = 0; i < 4; i++)
							{
								auto expected = sortedSource || sortedDestination ? sorted[i] : original[i];
								TEST_ASSERT(destination.Get(i).value == expected);
								if constexpr (tracked) TEST_ASSERT(destination.Get(i).resource);
							}
						}
						append(source, 7);
						TEST_ASSERT(source.Count() == 1 && source.Get(0).value == 7);
						append(destination, 2);
						TEST_ASSERT(destination.Count() == (empty ? 1 : 5));
						if constexpr (sortedDestination)
						{
							TEST_ASSERT(destination.IndexOf(make(2)) == (empty ? 0 : 2));
							if (!empty) TEST_ASSERT(destination.Contains(make(1)) && destination.Contains(make(4)));
						}
						else
						{
							TEST_ASSERT(destination.Get(destination.Count() - 1).value == 2);
						}
						if constexpr (tracked) TEST_ASSERT(created - destroyed == source.Count() + destination.Count());
					};

					if (assign)
					{
						D destination;
						append(destination, 9);
						append(destination, 8);
						destination = std::move(source);
						check(destination);
					}
					else
					{
						D destination(std::move(source));
						check(destination);
					}
				}
				if constexpr (tracked) TEST_ASSERT(created == destroyed);
			}
		}
	}

	template<typename T>
	void CheckMoveDirections()
	{
		CheckStorageTransfer<Array<T>, List<T>>();
		CheckStorageTransfer<Array<T>, SortedList<T>>();
		CheckStorageTransfer<List<T>, Array<T>>();
		CheckStorageTransfer<List<T>, SortedList<T>>();
		CheckStorageTransfer<SortedList<T>, Array<T>>();
		CheckStorageTransfer<SortedList<T>, List<T>>();
	}
}

using namespace TestList_TestObjects;

TEST_FILE
{
	TEST_CASE(L"Test List<vint>")
	{
		List<vint> list;
		TestCollectionWithIncreasingItems(list);
		TestNormalList(list);
	});

	TEST_CASE(L"Test List<Copyable<vint>>")
	{
		List<Copyable<vint>> list;
		TestCollectionWithIncreasingItems(list);
		TestNormalList(list);
	});

	TEST_CASE(L"Test List<Moveonly<vint>>")
	{
		List<Moveonly<vint>> list;
		TestCollectionWithIncreasingItems(list);
		TestNormalList(list);
	});

	TEST_CASE(L"Ensure container move constructor and assignment")
	{
		{
			List<vint> a;
			List<vint> b(std::move(a));
			List<vint> c;
			c = std::move(b);
		}
		{
			List<Copyable<vint>> a;
			List<Copyable<vint>> b(std::move(a));
			List<Copyable<vint>> c;
			c = std::move(b);
		}
		{
			List<Moveonly<vint>> a;
			List<Moveonly<vint>> b(std::move(a));
			List<Moveonly<vint>> c;
			c = std::move(b);
		}
	});

	TEST_CASE(L"Move-only values transfer storage between Array, List and SortedList in all directions")
	{
		CheckMoveDirections<Moveonly<vint>>();
		static_assert(!std::is_constructible_v<List<vint>, Array<vint8_t>&&>);
		static_assert(!std::is_assignable_v<SortedList<vint>&, List<vint8_t>&&>);
	});

	TEST_CASE(L"Cross-container moves release old resources and destroy each transferred resource once")
	{
		CheckMoveDirections<ResourceOwner>();
	});
}
