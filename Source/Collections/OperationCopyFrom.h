/***********************************************************************
Author: Zihan Chen (vczh)
Licensed under https://github.com/vczh-libraries/License
***********************************************************************/

#ifndef VCZH_COLLECTIONS_OPERATIONCOPYFROM
#define VCZH_COLLECTIONS_OPERATIONCOPYFROM

#include "OperationEnumerable.h"

namespace vl
{
	namespace collections
	{

/***********************************************************************
Copy Functions for Containers
***********************************************************************/

		namespace copyfrom_internal
		{
			template<typename Ds, typename Ss>
			void CopyIndexed(Ds& ds, const Ss& ss, bool append)
			{
				using D = randomaccess_internal::RandomAccess<Ds>;
				using S = randomaccess_internal::RandomAccess<Ss>;
				auto count = S::GetCount(ss);
				if constexpr (randomaccess_internal::RandomAccessable<Ds>::CanResize)
				{
					auto index = append ? D::GetCount(ds) : 0;
					D::SetCount(ds, index + count);
					for (vint i = 0; i < count; i++)
					{
						D::SetValue(ds, index + i, S::GetValue(ss, i));
					}
				}
				else
				{
					if (!append) ds.Clear();
					for (vint i = 0; i < count; i++)
					{
						D::AppendValue(ds, S::GetValue(ss, i));
					}
				}
			}

			template<typename T>
			struct Slice
			{
				const T*	items;
				vint		count;
			};
		}

		namespace randomaccess_internal
		{
			template<typename T>
			struct RandomAccessable<copyfrom_internal::Slice<T>>
			{
				static const bool							CanRead = true;
				static const bool							CanResize = true;
			};
		
			template<typename T>
			struct RandomAccess<copyfrom_internal::Slice<T>>
			{
				static vint GetCount(const copyfrom_internal::Slice<T>& t)
				{
					return t.count;
				}

				static const T& GetValue(const copyfrom_internal::Slice<T>& t, vint index)
				{
					return t.items[index];
				}
			};
		}

		/// <summary>Copy containers.</summary>
		/// <typeparam name="Ds">Type of the target container.</typeparam>
		/// <typeparam name="Ss">Type of the source container.</typeparam>
		/// <param name="ds">The target container.</param>
		/// <param name="ss">The source container.</param>
		/// <param name="append">Set to true to perform appending instead of replacing.</param>
		template<typename Ds, typename Ss>
		void CopyFrom(Ds& ds, const Ss& ss, bool append = false)
		{
			if constexpr (randomaccess_internal::RandomAccessable<Ss>::CanRead)
			{
				copyfrom_internal::CopyIndexed(ds, ss, append);
			}
			else
			{
				using T = typename Ss::ElementType;
				randomaccess_internal::CollectionView<T> view(ss);
				if (view.array)
				{
					return copyfrom_internal::CopyIndexed(ds, *view.array, append);
				}
				if constexpr (randomaccess_internal::AssociativeAccess<T>::Enabled)
				{
					if (view.dictionary)
					{
						return copyfrom_internal::CopyIndexed(ds, *view.dictionary, append);
					}
				}

				auto reader = view.Read();
				if constexpr (randomaccess_internal::RandomAccessable<Ds>::CanResize)
				{
					// The query may still be reading ds. Replace its storage only after the last item.
					List<typename Ds::ElementType> items;
					if (append) copyfrom_internal::CopyIndexed(items, ds, false);
					while (auto item = reader.Next())
					{
						items.Add(*item);
					}
					ds = std::move(items);
				}
				else
				{
					if (!append) ds.Clear();
					while (auto item = reader.Next())
					{
						randomaccess_internal::RandomAccess<Ds>::AppendValue(ds, *item);
					}
				}
			}
		}
		
		/// <summary>Copy containers.</summary>
		/// <typeparam name="Ds">Type of the target container.</typeparam>
		/// <typeparam name="S">Type of values in the source container.</typeparam>
		/// <param name="ds">The target container.</param>
		/// <param name="buffer">Pointer to source values.</param>
		/// <param name="count">The number of values to copy.</param>
		/// <param name="append">Set to true to perform appending instead of replacing.</param>
		template<typename Ds, typename S>
		void CopyFrom(Ds& ds, const S* buffer, vint count, bool append = false)
		{
			copyfrom_internal::Slice<S> slice = { buffer, count };
			CopyFrom(ds, slice, append);
		}

		/// <summary>Copy containers.</summary>
		/// <typeparam name="Ds">Type of the target container.</typeparam>
		/// <typeparam name="S">Type of values in the source container.</typeparam>
		/// <param name="ds">The target container.</param>
		/// <param name="begin">Pointer to the first source value.</param>
		/// <param name="end">Pointer to the value after the last source value.</param>
		/// <param name="append">Set to true to perform appending instead of replacing.</param>
		template<typename Ds, typename S>
		void CopyFrom(Ds& ds, const S* begin, const S* end, bool append = false)
		{
			copyfrom_internal::Slice<S> slice = { begin, end - begin };
			CopyFrom(ds, slice, append);
		}
	}
}

#endif