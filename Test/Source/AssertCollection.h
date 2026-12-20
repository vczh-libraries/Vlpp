#include "../../Source/UnitTest/UnitTest.h"
#include "../../Source/Collections/List.h"
#include "../../Source/Collections/Dictionary.h"
#include "../../Source/Collections/Operation.h"
#include "PrimitiveTypesForTest.h"

using namespace vl::collections;

#define _ ,

#define CHECK_EMPTY_LIST(CONTAINER)\
	TestReadonlyList(CONTAINER, 0, 0)\

#define CHECK_LIST_ITEMS(CONTAINER,ITEMS)\
	do{\
		vint __items__[]=ITEMS;\
		TestReadonlyList(CONTAINER,__items__, sizeof(__items__)/sizeof(*__items__));\
	}while(0)\

#define CHECK_LIST_COPYFROM_ITEMS(CONTAINER, LINQ, ITEMS)\
	do{\
		vint __items__[]=ITEMS;\
		CopyFrom(CONTAINER, LINQ);\
		TestLazyList(LINQ,__items__, sizeof(__items__)/sizeof(*__items__));\
		TestReadonlyList(CONTAINER,__items__, sizeof(__items__)/sizeof(*__items__));\
	}while(0)\

#define CHECK_EMPTY_DICTIONARY(CONTAINER)\
	TestReadonlyDictionary(\
		CONTAINER,\
		nullptr,\
		nullptr,\
		0);\

#define CHECK_DICTIONARY_ITEMS(CONTAINER,KEYS,VALUES)\
	do{\
		vint __keys__[]=KEYS;\
		vint __values__[]=VALUES;\
		TestReadonlyDictionary(CONTAINER, __keys__, __values__, sizeof(__keys__)/sizeof(*__keys__));\
	}while(0)\

#define CHECK_EMPTY_GROUP(CONTAINER)\
	TestReadonlyGroup(\
		CONTAINER,\
		nullptr,\
		nullptr,\
		nullptr,\
		0);\

#define CHECK_GROUP_ITEMS(CONTAINER,KEYS,VALUES,COUNTS)\
	do{\
		vint __keys__[]=KEYS;\
		vint __values__[]=VALUES;\
		vint __counts__[]=COUNTS;\
		TestReadonlyGroup(CONTAINER, __keys__, __values__, __counts__, sizeof(__keys__)/sizeof(*__keys__));\
	}while(0)\

template<typename T>
void TestFreshEnumerators(const IEnumerable<T>& list, vint* items, vint count)
{
	if (count == 0)
	{
		auto reader = Ptr(list.CreateEnumerator());
		TEST_ASSERT(reader->Next() == false);
		return;
	}

	auto readFirst = [&]()
	{
		auto reader = Ptr(list.CreateEnumerator());
		TEST_ASSERT(reader->Next());
		TEST_ASSERT(reader->Current() == items[0]);
		TEST_ASSERT(reader->Index() == 0);
		return reader;
	};

	for (vint i = 0; i < 2; i++)
	{
		readFirst();
		auto reader = readFirst();
		auto other = readFirst();
		TEST_ASSERT(other->Next() == (count >= 2));
		if (count >= 2)
		{
			TEST_ASSERT(other->Current() == items[1]);
			TEST_ASSERT(other->Index() == 1);
		}
		readFirst();
	}
}

template<typename TList>
void TestLazyList(const TList& list, vint* items, vint count)
{
	TestFreshEnumerators(list, items, count);
	auto enumerator = list.CreateEnumerator();
	for (vint i = 0; i < count; i++)
	{
		TEST_ASSERT(enumerator->Next());
		TEST_ASSERT(enumerator->Current() == items[i]);
		TEST_ASSERT(enumerator->Index() == i);
	}
	TEST_ASSERT(enumerator->Next() == false);
	delete enumerator;
}

template<typename TList>
void TestReadonlyList(const TList& list, vint* items, vint count)
{
	TEST_ASSERT(list.Count() == count);
	TestFreshEnumerators(list, items, count);
	auto enumerator = list.CreateEnumerator();
	for (vint i = 0; i < count; i++)
	{
		TEST_ASSERT(list.Contains(items[i]));
		TEST_ASSERT(list.Get(i) == items[i]);
		TEST_ASSERT(enumerator->Next());
		TEST_ASSERT(enumerator->Current() == items[i]);
		TEST_ASSERT(enumerator->Index() == i);
	}
	TEST_ASSERT(enumerator->Next() == false);
	delete enumerator;
}

template<typename T>
void CompareEnumerable(const IEnumerable<T>& dst, const IEnumerable<T>& src)
{
	auto dstEnum = dst.CreateEnumerator();
	auto srcEnum = src.CreateEnumerator();
	while (dstEnum->Next())
	{
		TEST_ASSERT(srcEnum->Next());
		TEST_ASSERT(dstEnum->Current() == srcEnum->Current());
		TEST_ASSERT(dstEnum->Index() == srcEnum->Index());
	}
	TEST_ASSERT(dstEnum->Next() == false);
	TEST_ASSERT(srcEnum->Next() == false);
	delete dstEnum;
	delete srcEnum;
}

template<typename K, typename V>
void TestReadonlyDictionary(const Dictionary<K, V>& dictionary, vint* keys, vint* values, vint count)
{
	TEST_ASSERT(dictionary.Count() == count);
	TestReadonlyList(dictionary.Keys(), keys, count);
	TestReadonlyList(dictionary.Values(), values, count);
	for (vint i = 0; i < count; i++)
	{
		TEST_ASSERT(dictionary.Get(keys[i]) == values[i]);
	}

	if constexpr (std::is_move_assignable_v<K> && std::is_move_assignable_v<V>)
	{
		auto enumerator = dictionary.CreateEnumerator();
		for (vint i = 0; i < count; i++)
		{
			Pair<const K&, const V&> pair(keys[i], values[i]);
			TEST_ASSERT(enumerator->Next());
			TEST_ASSERT(enumerator->Current() == pair);
			TEST_ASSERT(enumerator->Index() == i);
		}
		TEST_ASSERT(enumerator->Next() == false);
		delete enumerator;
	}
}

template<typename K, typename V>
void TestReadonlyGroup(const Group<K, V>& group, vint* keys, vint* values, vint* counts, vint count)
{
	TEST_ASSERT(group.Count() == count);
	TestReadonlyList(group.Keys(), keys, count);
	vint offset = 0;
	for (vint i = 0; i < count; i++)
	{
		TEST_ASSERT(group.Contains(keys[i]) == true);
		TestReadonlyList(group.Get(keys[i]), values + offset, counts[i]);
		TestReadonlyList(group[keys[i]], values + offset, counts[i]);
		TestReadonlyList(group.GetByIndex(i), values + offset, counts[i]);
		for (vint j = 0; j < counts[i]; j++)
		{
			TEST_ASSERT(group.Contains(keys[i], values[offset + j]));
		}
		offset += counts[i];
	}

	if constexpr (std::is_move_assignable_v<K> && std::is_move_assignable_v<V>)
	{
		auto enumerator = group.CreateEnumerator();
		vint keyIndex = 0;
		vint valueIndex = 0;
		vint index = 0;
		while (keyIndex < count)
		{
			Pair<const K&, const V&> pair(keys[keyIndex], values[index]);
			TEST_ASSERT(enumerator->Next());
			TEST_ASSERT(enumerator->Current() == pair);
			TEST_ASSERT(enumerator->Index() == index);

			valueIndex++;
			index++;
			if (valueIndex == counts[keyIndex])
			{
				keyIndex++;
				valueIndex = 0;
			}
		}
		TEST_ASSERT(enumerator->Next() == false);
		delete enumerator;
	}
}

// Hide the collection type and count all reader activity, including probes for the end.
template<typename T>
class PlainEnumerable : public EnumerableBase<T>
{
	class Reader : public Object, public virtual IEnumerator<T>
	{
	private:
		const PlainEnumerable&			owner;
		Ptr<IEnumerator<T>>				reader;

	public:
		Reader(const PlainEnumerable& _owner)
			: owner(_owner)
			, reader(owner.source.CreateEnumerator())
		{
		}

		const T& Current() const override
		{
			return reader->Current();
		}

		vint Index() const override
		{
			return reader->Index();
		}

		bool Next() override
		{
			TEST_ASSERT(owner.maxNext == -1 || owner.nextCalls < owner.maxNext);
			owner.nextCalls++;
			if (!reader->Next()) return false;
			owner.values++;
			return true;
		}
	};

	const IEnumerable<T>&				source;

public:
	mutable vint						readers = 0;
	mutable vint						nextCalls = 0;
	mutable vint						values = 0;
	vint								maxReaders = -1;
	vint								maxNext = -1;

	PlainEnumerable(const IEnumerable<T>& _source)
		: source(_source)
	{
	}

	IEnumerator<T>* CreateEnumerator() const override
	{
		TEST_ASSERT(maxReaders == -1 || readers < maxReaders);
		readers++;
		return new Reader(*this);
	}
};

// The fast path can read the inherited slots without requesting a general reader.
template<typename C>
class CountedContainer : public C
{
public:
	mutable vint						readers = 0;

	IEnumerator<typename C::ElementType>* CreateEnumerator() const override
	{
		readers++;
		return C::CreateEnumerator();
	}
};
