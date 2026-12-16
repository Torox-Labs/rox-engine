//nya-engine (C) nyan.developer@gmail.com released under the MIT license (see LICENSE)

#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <limits>
#include <new>
#include <vector>

namespace RoxMemory
{

template <class index=int,int invalid=-1>
class RoxTileMap
{
public:
    index get(int x,int y) const
    {
        const int64_t lx=static_cast<int64_t>(x)-m_x;
        const int64_t ly=static_cast<int64_t>(y)-m_y;
        if(lx<0 || ly<0 || lx>=m_w || ly>=m_h)
            return index(invalid);

        const size_t idx=static_cast<size_t>(ly)*static_cast<size_t>(m_w)+static_cast<size_t>(lx);
        if(idx>=m_tiles.size())
            return index(invalid);

        return m_tiles[idx];
    }

    void set(index i,int x,int y)
    {
        const int64_t lx0=static_cast<int64_t>(x)-m_x;
        const int64_t ly0=static_cast<int64_t>(y)-m_y;
        if(lx0<0 || ly0<0 || lx0>=m_w || ly0>=m_h)
        {
            const int new_x=x<m_x?x:m_x;
            const int new_y=y<m_y?y:m_y;

            const int64_t max_x=static_cast<int64_t>(m_x)+m_w;
            const int64_t max_y=static_cast<int64_t>(m_y)+m_h;

            int64_t new_w64=static_cast<int64_t>(x)-new_x+1;
            if(new_w64<max_x-new_x)
                new_w64=max_x-new_x;

            int64_t new_h64=static_cast<int64_t>(y)-new_y+1;
            if(new_h64<max_y-new_y)
                new_h64=max_y-new_y;

            if(new_w64<=0 || new_h64<=0 ||
               new_w64>(std::numeric_limits<int>::max)() ||
               new_h64>(std::numeric_limits<int>::max)())
                return;

            resize(new_x,new_y,static_cast<int>(new_w64),static_cast<int>(new_h64));
        }

        const int64_t lx=static_cast<int64_t>(x)-m_x;
        const int64_t ly=static_cast<int64_t>(y)-m_y;
        if(lx<0 || ly<0 || lx>=m_w || ly>=m_h)
            return;

        const size_t idx=static_cast<size_t>(ly)*static_cast<size_t>(m_w)+static_cast<size_t>(lx);
        if(idx<m_tiles.size())
            m_tiles[idx]=i;
    }

    void set(int x,int y,int w,int h,const index *indices)
    {
        if(!indices || w<0 || h<0)
            return;

        const size_t uw=static_cast<size_t>(w);
        const size_t uh=static_cast<size_t>(h);
        if(uw>0 && uh>(std::numeric_limits<size_t>::max)()/uw)
            return;

        const size_t count=uw*uh;
        const size_t max_bytes=static_cast<size_t>((std::numeric_limits<std::ptrdiff_t>::max)());
        if(count>(std::numeric_limits<size_t>::max)()/sizeof(index) ||
           count>max_bytes/sizeof(index) ||
           count>m_tiles.max_size())
            return;

        resize(x,y,w,h);
        if(m_w!=w || m_h!=h || m_tiles.size()!=count)
            return;

        if(count>0)
            std::memcpy(m_tiles.data(),indices,count*sizeof(index));
    }

    void resize(int x,int y,int w,int h)
    {
        if(w<0 || h<0)
            return;

        if(x==m_x && y==m_y && w==m_w && m_h==h)
            return;

        const size_t uw=static_cast<size_t>(w);
        const size_t uh=static_cast<size_t>(h);
        if(uw>0 && uh>(std::numeric_limits<size_t>::max)()/uw)
            return;

        const size_t count=uw*uh;
        const size_t max_bytes=static_cast<size_t>((std::numeric_limits<std::ptrdiff_t>::max)());
        if(count>(std::numeric_limits<size_t>::max)()/sizeof(index) ||
           count>max_bytes/sizeof(index) ||
           count>m_tiles.max_size())
            return;

        std::vector<index> new_tiles;
        try
        {
            new_tiles.assign(count,index(invalid));
        }
        catch(const std::bad_alloc &)
        {
            return;
        }

        if(!m_tiles.empty())
        {
            int64_t y0=0,y1=static_cast<int64_t>(m_y)-y;
            if(y1<0)
                y0-=y1,y1=0;

            for(;y0<m_h && y1<h;++y0,++y1)
            {
                int64_t x0=0,x1=static_cast<int64_t>(m_x)-x;
                if(x1<0)
                    x0-=x1,x1=0;

                for(;x0<m_w && x1<w;++x0,++x1)
                    new_tiles[uw*static_cast<size_t>(y1)+static_cast<size_t>(x1)]=
                        m_tiles[static_cast<size_t>(m_w)*static_cast<size_t>(y0)+static_cast<size_t>(x0)];
            }
        }

        m_tiles.swap(new_tiles);
        m_x=x,m_y=y;
        m_w=w,m_h=h;
    }

    void clear() { *this=RoxTileMap(); }

    int getX() const { return m_x; }
    int getY() const { return m_y; }
    int getW() const { return m_w; }
    int getH() const { return m_h; }

    const index *getTiles() const { return m_tiles.data(); }

public:
    RoxTileMap(): m_x(0),m_y(0),m_h(0),m_w(0) {}

private:
    int m_x,m_y,m_h,m_w;
    std::vector<index> m_tiles;
};

}
