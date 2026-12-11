// Updated By the ROX_ENGINE
// Copyright (C) 2024 Torox Project
// Portions Copyright (C) 2013 nyan.developer@gmail.com (nya-engine)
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

#pragma once

#include "RoxResources/RoxSharedResources.h"
#include "RoxMemory/RoxTmpBuffers.h"

#include <string>
#include <utility>
#include <vector>

namespace RoxScene
{

    typedef RoxMemory::RoxTmpBufferRef ResourceData;

    template<typename T>
    class RoxSceneShared
    {
    public:
        bool load(const char* name)
        {
            if (!name || !name[0])
            {
                unload();
                return false;
            }

            const std::string final_name = getResourcesPrefixStr() + name;
            if (m_shared.isValid())
            {
                const char* res_name = m_shared.getName();
                if (res_name && final_name == res_name)
                    return true;
            }

            unload();

            m_shared = getSharedResources().access(final_name.c_str());

            return m_shared.isValid();
        }

        void create(const T& res)
        {
            typename SharedResources::RoxSharedResourceMutableRef ref = getSharedResources().create();
            if (!ref.isValid())
            {
                unload();
                return;
            }

            *ref.get() = res;
            m_shared = ref;
        }

        void unload()
        {
            if (m_shared.isValid())
                m_shared.free();
        }

        const char* getName() const { return m_shared.getName(); }

    public:
        static void setResourcesPrefix(const char* prefix) { getResourcesPrefixStr().assign(prefix ? prefix : ""); }
        static const char* getResourcesPrefix() { return getResourcesPrefixStr().c_str(); }

    public:
        static int reloadAllResources() { return getSharedResources().reloadResources(); }

        static bool reloadResource(const char* name)
        {
            if (!name)
                return false;

            if (getResourcesPrefixStr().empty())
                return getSharedResources().reloadResource(name);

            return getSharedResources().reloadResource((getResourcesPrefixStr() + name).c_str());
        }

    public:
        typedef bool (*LoadFunction)(T& res, ResourceData& data, const char* name);

        static void registerLoadFunction(LoadFunction function, bool clear_default)
        {
            if (!function)
                return;

            if (clear_default)
            {
                getLoadFunctions().clear_default = true;
                for (int i = 0; i < (int)getLoadFunctions().f.size();)
                {
                    if (getLoadFunctions().f[i].second)
                        getLoadFunctions().f.erase(getLoadFunctions().f.begin() + i);
                    else
                        ++i;
                }
            }

            getLoadFunctions().add(function, false);
        }

        static void defaultLoadFunction(LoadFunction function)
        {
            if (!function)
                return;

            if (getLoadFunctions().clear_default)
                return;

            getLoadFunctions().add(function, true);
        }

    public:
        virtual ~RoxSceneShared() {}

    protected:
        typedef RoxResources::RoxSharedResources<T, 8> SharedResources;
        typedef typename SharedResources::RoxSharedResourceRef SharedResourceRef;

        class SharedResourcesManager : public SharedResources
        {
            bool fillResource(const char* name, T& res) override
            {
                if (!name)
                {
                    RoxResources::log() << "unable to load scene resource: invalid name\n";
                    return false;
                }

                RoxResources::IRoxResourceData* file_data = RoxResources::getResourcesProvider().access(name);
                if (!file_data)
                {
                    RoxResources::log() << "unable to load scene resource: unable to access resource " << name << "\n";
                    return false;
                }

                const size_t data_size = file_data->getSize();
                RoxMemory::RoxTmpBufferRef res_data(data_size);
                file_data->readAll(res_data.getData());
                file_data->release();

                for (size_t i = 0; i < RoxSceneShared::getLoadFunctions().f.size(); ++i)
                {
                    if (RoxSceneShared::getLoadFunctions().f[i].first(res, res_data, name))
                    {
                        res_data.free();
                        return true;
                    }
                }

                res_data.free();
                RoxResources::log() << "unable to load scene resource: unknown format or invalid data in " << name << "\n";
                return false;
            }

            bool releaseResource(T& res) override
            {
                return res.release();
            }
        };

    public:
        static SharedResourcesManager& getSharedResources()
        {
            static SharedResourcesManager manager;
            return manager;
        }

    public:
        const SharedResourceRef& getSharedData() const { return m_shared; }

    private:
        struct LoadFunctions
        {
            std::vector<std::pair<LoadFunction, bool> > f;
            bool clear_default;

            void add(LoadFunction function, bool is_default)
            {
                if (!function)
                    return;

                for (size_t i = 0; i < f.size(); ++i)
                    if (f[i].first == function)
                        return;

                f.resize(f.size() + 1);
                f.back().first = function;
                f.back().second = is_default;
            }

            LoadFunctions() : clear_default(false) {}
        };

        static LoadFunctions& getLoadFunctions()
        {
            static LoadFunctions functions;
            return functions;
        }

    private:
        static std::string& getResourcesPrefixStr()
        {
            static std::string prefix;
            return prefix;
        }

    protected:
        SharedResourceRef m_shared;
    };

}