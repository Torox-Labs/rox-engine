//nya-engine (C) nyan.developer@gmail.com released under the MIT license (see LICENSE)

#include "RoxTmpBuffers.h"
#include "RoxAlignAlloc.h"
#include "RoxMutex.h"
#include "RoxMemory.h"

#include <cstring>
#include <list>

namespace RoxMemory
{

class RoxTmpBuffers
{
private:
    bool allocate(size_t size)
    {
        if(size>m_alloc_size)
        {
            if(m_allocate_log_enabled)
                RoxLogger::log()<<"tmp buf resized from "<<m_alloc_size<<" to "<<size<<", ";

            if(m_data)
            {
                alignFree(m_data);
                m_data=0;
                m_alloc_size=0;
            }

            m_data=(char *)alignAlloc(size,16);
            if(!m_data)
            {
                m_size=0;
                m_ref_count=0;
                return false;
            }
            m_alloc_size=size;

            if(m_allocate_log_enabled)
                RoxLogger::log()<<getTotalSizeUnlocked()<<" in "<<m_buffers.size()<<" buffers total\n";
        }

        m_size=size;
        m_ref_count=1;
        return true;
    }

    bool isUsed() const { return m_ref_count>0; }
    size_t getActualSize() const { return m_alloc_size; }

    static size_t getTotalSizeUnlocked()
    {
        size_t size=0;
        for(buffers_list::iterator it=m_buffers.begin();it!=m_buffers.end();++it)
        {
            RoxTmpBuffers &buffer = *it;
            size+=buffer.m_alloc_size;
        }

        return size;
    }

public:
    size_t getSize() const { return m_size; }

    void addRef()
    {
        RoxLockGuard guard(m_mutex);
        ++m_ref_count;
    }

    void free()
    {
        RoxLockGuard guard(m_mutex);

        if(m_ref_count>0 && --m_ref_count==0)
            m_size=0;
    }

    void *getData(size_t offset)
    {
        if(!m_data || offset>=m_size)
            return 0;

        return m_data+offset;
    }

    const void *getData(size_t offset) const
    {
        if(!m_data || offset>=m_size)
            return 0;

        return m_data+offset;
    }

    bool copyTo(void *data,size_t size,size_t offset) const
    {
        if(offset>m_size || size>m_size-offset)
            return false;

        if(size==0)
            return true;

        if(!data || !m_data)
            return false;

        memcpy(data,m_data+offset,size);
        return true;
    }

    bool copyFrom(const void *data,size_t size,size_t offset)
    {
        if(offset>m_size || size>m_size-offset)
            return false;

        if(size==0)
            return true;

        if(!data || !m_data)
            return false;

        memcpy(m_data+offset,data,size);
        return true;
    }

    static RoxTmpBuffers *allocate_new(size_t size)
    {
        if(!size)
            return 0;

        RoxLockGuard guard(m_mutex);

        RoxTmpBuffers* min_suit_buf=0;
        RoxTmpBuffers* max_buf=0;

        for(buffers_list::iterator it=m_buffers.begin();it!=m_buffers.end();++it)
        {
            RoxTmpBuffers &buffer = *it;
            if(buffer.isUsed())
                continue;

            if(buffer.getActualSize()>=size && (!min_suit_buf  || buffer.getActualSize()< min_suit_buf->getActualSize()))
                min_suit_buf=&buffer;

            if(max_buf)
            {
                if(buffer.getActualSize() > max_buf->getActualSize())
                    max_buf=&buffer;
            }
            else
                max_buf=&buffer;
        }

        if(min_suit_buf)
            return min_suit_buf->allocate(size) ? min_suit_buf : 0;

        if(max_buf)
            return max_buf->allocate(size) ? max_buf : 0;

        m_buffers.emplace_back();
        RoxTmpBuffers* result=&m_buffers.back();
        if(!result->allocate(size))
        {
            m_buffers.pop_back();
            return 0;
        }

        if(m_allocate_log_enabled) RoxLogger::log()<<"new tmp buf allocated ("<<m_buffers.size()<<" total)\n";

        return result;
    }

    static void forceFree()
    {
        RoxLockGuard guard(m_mutex);

        for(buffers_list::iterator it=m_buffers.begin();it!=m_buffers.end();++it)
        {
            RoxTmpBuffers &buffer = *it;
            if(buffer.isUsed())
                continue;

            if(!buffer.m_data)
                continue;

            alignFree(buffer.m_data);
            buffer.m_data=0;
            buffer.m_alloc_size=buffer.m_size=0;
        }
    }

    static size_t getTotalSize()
    {
        RoxLockGuard guard(m_mutex);
        return getTotalSizeUnlocked();
    }

    static void enableAllocLog(bool enable)
    {
        RoxLockGuard guard(m_mutex);
        m_allocate_log_enabled=enable;
    }

    RoxTmpBuffers(): m_ref_count(0),m_data(0),m_size(0),m_alloc_size(0) {}
    RoxTmpBuffers(const RoxTmpBuffers &) = delete;
    RoxTmpBuffers &operator=(const RoxTmpBuffers &) = delete;
    ~RoxTmpBuffers()
    {
        if(m_data)
        {
            alignFree(m_data);
            m_data=0;
        }
    }

private:
    size_t m_ref_count;
    char *m_data;
    size_t m_size;
    size_t m_alloc_size;

private:
    typedef std::list<RoxTmpBuffers> buffers_list;
    static RoxMutex m_mutex;
    static bool m_allocate_log_enabled;
    static buffers_list m_buffers;
};

RoxMutex RoxTmpBuffers::m_mutex;
bool RoxTmpBuffers::m_allocate_log_enabled=false;
RoxTmpBuffers::buffers_list RoxTmpBuffers::m_buffers;

RoxTmpBufferRef::RoxTmpBufferRef(const RoxTmpBufferRef &other): m_buf(other.m_buf)
{
    if(m_buf)
        m_buf->addRef();
}

RoxTmpBufferRef &RoxTmpBufferRef::operator=(const RoxTmpBufferRef &other)
{
    if(this==&other || m_buf==other.m_buf)
        return *this;

    free();
    m_buf=other.m_buf;
    if(m_buf)
        m_buf->addRef();

    return *this;
}

RoxTmpBufferRef::RoxTmpBufferRef(RoxTmpBufferRef &&other) noexcept: m_buf(other.m_buf)
{
    other.m_buf=0;
}

RoxTmpBufferRef &RoxTmpBufferRef::operator=(RoxTmpBufferRef &&other) noexcept
{
    if(this==&other)
        return *this;

    free();
    m_buf=other.m_buf;
    other.m_buf=0;
    return *this;
}

RoxTmpBufferRef::~RoxTmpBufferRef()
{
    free();
}

void *RoxTmpBufferRef::getData(size_t offset) const
{
    if(!m_buf)
        return 0;

    return m_buf->getData(offset);
}

size_t RoxTmpBufferRef::getSize() const
{
    if(!m_buf)
        return 0;

    return m_buf->getSize();
}

bool RoxTmpBufferRef::copyFrom(const void*data,size_t size,size_t offset)
{
    if(!m_buf)
        return false;

    return m_buf->copyFrom(data,size,offset);
}

bool RoxTmpBufferRef::copyTo(void*data,size_t size,size_t offset) const
{
    if(!m_buf)
        return false;

    return m_buf->copyTo(data,size,offset);
}

void RoxTmpBufferRef::allocate(size_t size)
{
    free();

    if(!size)
        return;

    m_buf=RoxTmpBuffers::allocate_new(size);
}

void RoxTmpBufferRef::free()
{
    if(!m_buf)
        return;

    m_buf->free();
    m_buf=0;
}

void *RoxTmpBufferScoped::getData(size_t offset) const { return m_buf?m_buf->getData(offset):0; }
size_t RoxTmpBufferScoped::getSize() const { return m_buf?m_buf->getSize():0;}
bool RoxTmpBufferScoped::copyFrom(const void*data,size_t size,size_t offset) { return m_buf?m_buf->copyFrom(data,size,offset):false; }
bool RoxTmpBufferScoped::copyTo(void*data,size_t size,size_t offset) const { return m_buf?m_buf->copyTo(data,size,offset):false; }

RoxTmpBufferScoped::RoxTmpBufferScoped(size_t size): m_buf(size ? RoxTmpBuffers::allocate_new(size) : 0) {}
RoxTmpBufferScoped::RoxTmpBufferScoped(const RoxTmpBufferRef &buf): m_buf(buf.m_buf) { if(m_buf) m_buf->addRef(); }
RoxTmpBufferScoped::RoxTmpBufferScoped(RoxTmpBufferRef &&buf) noexcept: m_buf(buf.m_buf) { buf.m_buf=0; }
void RoxTmpBufferScoped::free() { if(m_buf) m_buf->free(); m_buf=0; }
RoxTmpBufferScoped::~RoxTmpBufferScoped() { if(m_buf) m_buf->free(); }

void TmpBuffers::forceFree() { RoxTmpBuffers::forceFree(); }
size_t TmpBuffers::getTotalSize() { return RoxTmpBuffers::getTotalSize(); }
void TmpBuffers::enableAllocLog(bool enable) { RoxTmpBuffers::enableAllocLog(enable); }

}
