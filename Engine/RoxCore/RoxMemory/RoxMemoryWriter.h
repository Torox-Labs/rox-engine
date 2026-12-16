//nya-engine (C) nyan.developer@gmail.com released under the MIT license (see LICENSE)

#pragma once

#include <cstddef>
#include <cstring>
#include <limits>
#include <string>

namespace RoxMemory
{

class RoxMemoryWriter
{
public:
    template<typename t> bool write(const t&v) { return write(&v,sizeof(t)); }
    bool writeShort(short v) { return write(&v,sizeof(v)); }
    bool writeInt(int v) { return write(&v,sizeof(v)); }
    bool writeUint(unsigned int v) { return write(&v,sizeof(v)); }
    bool writeUshort(unsigned short v) { return write(&v,sizeof(v)); }
    bool writeUbyte(unsigned char v) { return write(&v,sizeof(v)); }
    bool writeFloat(float v) { return write(&v,sizeof(v)); }

    bool writeString(const std::string &s) { return writeString<unsigned short>(s); }
    template<typename t> bool writeString(const std::string &s)
    {
        if(s.length()>static_cast<size_t>(std::numeric_limits<t>::max()))
            return false;

        if(m_data)
        {
            if(m_offset>m_size || sizeof(t)>m_size-m_offset || s.length()>m_size-m_offset-sizeof(t))
                return false;
        }

        t len=(t)s.length();
        if(!write(&len,sizeof(t)))
            return false;

        if(len==0)
            return true;

        return write(s.c_str(),len);
    }

    bool write(const void *data,size_t size)
    {
        if(!data || !size)
            return false;

        if(m_offset>std::numeric_limits<size_t>::max()-size)
            return false;

        if(m_offset>m_size || size>m_size-m_offset)
        {
            if(m_data)
                return false;

            m_size=m_offset+size;
        }

        if(m_data)
            memcpy(m_data+m_offset,data,size);

        m_offset+=size;
        return true;
    }

    bool seek(size_t offset)
    {
        if(m_data && offset>=m_size)
        {
            m_offset=m_size;
            return false;
        }

        m_offset=offset;
        return true;
    }

    size_t getOffset() const { return m_offset; }
    size_t getSize() const { return m_size; }

public:
    RoxMemoryWriter(void *data,size_t size) //only counts size if data==0
    {
        m_data=(char*)data;
        m_size=size;
        m_offset=0;
    }

private:
    char *m_data;
    size_t m_size;
    size_t m_offset;
};

}
