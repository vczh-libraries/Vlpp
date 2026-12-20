/***********************************************************************
Author: Zihan Chen (vczh)
Licensed under https://github.com/vczh-libraries/License
***********************************************************************/

#ifndef VCZH_COLLECTIONS_OPERATIONENUMERABLE
#define VCZH_COLLECTIONS_OPERATIONENUMERABLE

#include "Dictionary.h"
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

	// An operator gets a fresh frame per traversal. The yielded expression lives
	// until the next resume, so a filter can forward even a non-copyable value.
	template<typename T>
	struct Stream
	{
		struct promise_type : Promise
		{
			const T*						current = nullptr;

			Stream get_return_object()
			{
				return { std::coroutine_handle<promise_type>::from_promise(*this) };
			}

			std::suspend_always yield_value(const T& value) noexcept
			{
				current = &value;
				return {};
			}
		};

		Frame<promise_type>					frame;

		const T* Next()
		{
			return frame.Next() ? frame.State().current : nullptr;
		}
	};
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
				const Func<operation_internal::Stream<T>()>* factory = nullptr;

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
					else
					{
						const IEnumerable<T>* object;
						if constexpr (std::same_as<C, LazyList<T>>)
						{
							object = collection.source.collection;
							if (!object && collection.source.factory)
							{
								factory = &collection.source.factory;
							}
						}
						else
						{
							object = collection.GetEnumerableSource().collection;
						}
						if (!object) return;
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
					operation_internal::Stream<T>		stream;
					vint								index = 0;
					vint								keyIndex = 0;
					struct NoCurrent {};
					std::conditional_t<Access::Enabled, Nullable<T>, NoCurrent> current;

				public:
					NOT_COPYABLE(Reader);

					Reader(const CollectionView& _view)
						: view(_view)
						, stream(view.factory ? (*view.factory)() : operation_internal::Stream<T>{})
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
						if (view.factory) return stream.Next();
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
