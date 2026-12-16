// Updated By the ROX_ENGINE
// Copyright © 2024 Torox Project
// Portions Copyright © 2013 nyan.developer@gmail.com (nya-engine)
//
// This file was modified by the Torox Project.
// 
// This file incorporates code from the nya-engine project, which is licensed under the MIT License.
// See the LICENSE-MIT file in the root directory for more information.
//
// This file is also part of the Rox-engine, which is licensed under a dual-license system:
// 1. Free Use License (for non-commercial and commercial use under specific conditions)
// 2. Commercial License (for use on proprietary platforms)
// See the LICENSE file in the root directory for the full Rox-engine license terms.

#include "RoxMemoryResourcesProvider.h"
#include "RoxMemory/RoxAlignAlloc.h"
#include <cstring>

namespace RoxResources
{
	namespace
	{
		struct Resource : public IRoxResourceData
		{

			const char* data;
			size_t size;

			Resource(const char* data, size_t size) : data(data), size(size)
			{
			}

			size_t getSize() override { return size; }

			bool readAll(void* out_data) override
			{
				if (!out_data)
					return false;

				if (size == 0)
					return true;

				if (!data)
					return false;

				memcpy(out_data, data, size);
				return true;
			}

			bool readChunk(void* out_data, size_t out_size, size_t offset) override
			{
				if (!out_data)
					return false;

				if (offset > size || out_size > size - offset)
					return false;

				if (out_size == 0)
					return true;

				if (!data)
					return false;

				memcpy(out_data, data + offset, out_size);
				return true;
			}

			void release() override { delete this; }
		};
	}

	IRoxResourceData* RoxMemoryResourcesProvider::access(const char* name)
	{
		if (!name)
			return 0;

		RoxMemory::RoxLockGuardRead lock(m_mutex);

		for (int i = 0; i < (int)m_entries.size(); ++i)
		{
			if (m_entries[i].name != name)
				continue;

			return new Resource(m_entries[i].data, m_entries[i].size);
		}

		return 0;
	}

	bool RoxMemoryResourcesProvider::has(const char* name)
	{
		if (!name)
			return false;

		RoxMemory::RoxLockGuardRead lock(m_mutex);

		for (int i = 0; i < (int)m_entries.size(); ++i)
		{
			if (m_entries[i].name == name)
				return true;
		}

		return false;
	}

	int RoxMemoryResourcesProvider::getResourcesCount() { return (int)m_entries.size(); }

	const char* RoxMemoryResourcesProvider::getResourceName(int idx)
	{
		if (idx < 0 || idx >= (int)m_entries.size())
			return 0;

		return m_entries[idx].name.c_str();
	}

	bool RoxMemoryResourcesProvider::add(const char* name, const void* data, size_t size)
	{
		if (!name)
			return false;

		if (!data && size > 0)
			return false;

		RoxMemory::RoxLockGuardWrite lock(m_mutex);

		for (size_t i = 0; i < m_entries.size(); ++i)
		{
			if (m_entries[i].name == name)
				return false;
		}

		void* new_data = nullptr;
		if (size > 0)
		{
			new_data = RoxMemory::alignAlloc(size, 16);
			if (!new_data)
				return false;

			memcpy(new_data, data, size);
		}

		Entry e;
		e.name = name;
		e.data = (char*)new_data;
		e.size = size;

		m_entries.push_back(e);
		return true;
	}

	bool RoxMemoryResourcesProvider::remove(const char* name)
	{
		if (!name)
			return false;

		RoxMemory::RoxLockGuardWrite lock(m_mutex);

		for (int i = 0; i < (int)m_entries.size(); ++i)
		{
			if (m_entries[i].name != name)
				continue;

			if (m_entries[i].data)
				RoxMemory::alignFree(m_entries[i].data);

			m_entries.erase(m_entries.begin() + i);
			return true;
		}

		return false;
	}

	RoxMemoryResourcesProvider::~RoxMemoryResourcesProvider()
	{
		RoxMemory::RoxLockGuardWrite lock(m_mutex);

		for (size_t i = 0; i < m_entries.size(); ++i)
		{
			if (m_entries[i].data)
				RoxMemory::alignFree(m_entries[i].data);
		}

		m_entries.clear();
	}

}
