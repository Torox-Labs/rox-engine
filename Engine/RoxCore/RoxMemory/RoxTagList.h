//nya-engine (C) nyan.developer@gmail.com released under the MIT license (see LICENSE)

#pragma once

#include "RoxInvalidObject.h"

#include <algorithm>
#include <vector>
#include <string>
#include <map>

namespace RoxMemory
{

template<class t> class RoxTagList
{
public:
    t &add() { return add(0,0); }
    t &add(const char *tag) { return tag?add(&tag,1):add(0,0); }

    t &add(const char **tags,size_t tags_count)
    {
        const int idx=(int)m_elements.size();
        if(tags)
        {
            for(size_t i=0;i<tags_count;++i)
                m_tags[tags[i]].push_back(idx);
        }

        m_elements.resize(idx+1);
        return m_elements.back();
    }

public:
    int getCount(const char *tag) const
    {
        if(!tag)
            return (int)m_elements.size();

        map::const_iterator it=m_tags.find(tag);
        if(it==m_tags.end())
            return 0;

        return (int)it->second.size();
    }

    int getIdx(const char *tag,int idx) const
    {
        if(!tag || idx<0)
            return -1;

        map::const_iterator it=m_tags.find(tag);
        if(it==m_tags.end())
            return -1;

        if(idx>=(int)it->second.size())
            return -1;

        return it->second[idx];
    }

    const t &get(const char *tag,int idx) const { return get(getIdx(tag,idx)); }
    t &get(const char *tag,int idx) { return get(getIdx(tag,idx)); }

public:
    int getCount() const { return (int)m_elements.size(); }

    const t &get(int idx) const
    {
        if(idx<0 || idx>=(int)m_elements.size())
            return invalidObject<t>();

        return m_elements[idx];
    }

    t &get(int idx)
    {
        if(idx<0 || idx>=(int)m_elements.size())
            return invalidObject<t>();

        return m_elements[idx];
    }

    void remove(int idx)
    {
        if(idx<0 || idx>=(int)m_elements.size())
            return;

        for(map::iterator it=m_tags.begin();it!=m_tags.end();++it)
        {
            std::vector<int> &indices = it->second;
            indices.erase(std::remove(indices.begin(),indices.end(),idx),indices.end());
            for(size_t i=0;i<indices.size();++i)
            {
                if(indices[i]>idx)
                    --indices[i];
            }
        }

        m_elements.erase(m_elements.begin()+idx);
    }

    void clear() { m_elements.clear(),m_tags.clear(); }

private:
    std::vector<t> m_elements;
    typedef std::map<std::string,std::vector<int> > map;
    map m_tags;
};

}
