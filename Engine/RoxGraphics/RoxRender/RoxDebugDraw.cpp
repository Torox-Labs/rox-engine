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

#include "RoxDebugDraw.h"

#include <algorithm>
#include <limits>

namespace RoxRender
{

void RoxDebugDraw::addPoint(const RoxMath::Vector3 &pos,const RoxMath::Vector4 &color)
{
    Vertex v; v.pos=pos; v.color=color; m_point_vertices.push_back(v);
}

void RoxDebugDraw::addLine(const RoxMath::Vector3 &pos,const RoxMath::Vector3 &pos2,const RoxMath::Vector4 &color)
{
    addLine(pos,pos2,color,color);
}

void RoxDebugDraw::addLine(const RoxMath::Vector3 &pos,const RoxMath::Vector3 &pos2,
                          const RoxMath::Vector4 &color,const RoxMath::Vector4 &color2)
{
    Vertex v;
    v.pos=pos, v.color=color; m_line_vertices.push_back(v);
    v.pos=pos2, v.color=color2; m_line_vertices.push_back(v);
}

void RoxDebugDraw::addTri(const RoxMath::Vector3 &pos,const RoxMath::Vector3 &pos2,
                         const RoxMath::Vector3 &pos3,const RoxMath::Vector4 &color)
{
    Vertex v;
    v.color=color;
    v.pos=pos; m_tri_vertices.push_back(v);
    v.pos=pos2; m_tri_vertices.push_back(v);
    v.pos=pos3; m_tri_vertices.push_back(v);
}

void RoxDebugDraw::addQuad(const RoxMath::Vector3 &pos,const RoxMath::Vector3 &pos2,const RoxMath::Vector3 &pos3,
                          const RoxMath::Vector3 &pos4,const RoxMath::Vector4 &color)
{
    addTri(pos,pos2,pos3,color);
    addTri(pos,pos3,pos4,color);
}

void RoxDebugDraw::addSkeleton(const RoxSkeleton &sk,const RoxMath::Vector4 &color)
{
    for(int i=0;i<sk.getBonesCount();++i)
    {
        const RoxMath::Vector3 pos=sk.getBonePos(i);
        addPoint(pos,color);

        const int parent=sk.getBoneParentIdx(i);
        if(parent<0)
            continue;

        addLine(pos,sk.getBonePos(parent),color);
    }
}

void RoxDebugDraw::addAabb(const RoxMath::Aabb &box,const RoxMath::Vector4 &color)
{
    const RoxMath::Vector3 &o=box.origin;
    const RoxMath::Vector3 &d=box.delta;

    RoxMath::Vector3 p[8]={o,o,o,o,o,o,o,o};
    p[0]+=d;
    p[1].x-=d.x; p[1].y+=d.y; p[1].z+=d.z;
    p[2].x-=d.x; p[2].y+=d.y; p[2].z-=d.z;
    p[3].x+=d.x; p[3].y+=d.y; p[3].z-=d.z;

    p[4].x-=d.x; p[4].y-=d.y; p[4].z+=d.z;
    p[5].x+=d.x; p[5].y-=d.y; p[5].z+=d.z;
    p[6].x+=d.x; p[6].y-=d.y; p[6].z-=d.z;
    p[7]-=d;
    
    addLine(p[0],p[1],color);
    addLine(p[1],p[2],color);
    addLine(p[2],p[3],color);
    addLine(p[3],p[0],color);
       
    addLine(p[4],p[5],color);
    addLine(p[5],p[6],color);
    addLine(p[6],p[7],color);
    addLine(p[7],p[4],color);
       
    addLine(p[0],p[5],color);
    addLine(p[1],p[4],color);
    addLine(p[2],p[7],color);
    addLine(p[3],p[6],color);
}

void RoxDebugDraw::draw() const
{
    const size_t point_count = m_point_vertices.size();
    const size_t line_count = m_line_vertices.size();
    const size_t tri_count = m_tri_vertices.size();
    if (point_count > std::numeric_limits<size_t>::max() - line_count)
        return;
    const size_t pt_plus_line = point_count + line_count;
    if (pt_plus_line > std::numeric_limits<size_t>::max() - tri_count)
        return;
    const size_t total = pt_plus_line + tri_count;
    if (!total || total > static_cast<size_t>(std::numeric_limits<int>::max()))
        return;

    if(!m_initialised)
    {
        m_vbo.setColors(sizeof(float)*3,4);
        m_shader.addProgram(RoxShader::VERTEX,"varying vec4 color; void main() { color=gl_Color;"
                                           "gl_Position=gl_ModelViewProjectionMatrix*gl_Vertex; }");
        m_shader.addProgram(RoxShader::PIXEL,"varying vec4 color; void main() { gl_FragColor=color; }");

        m_initialised=true;
    }

    if (total > static_cast<size_t>(m_vbo_capacity))
    {
        const size_t doubled = static_cast<size_t>(m_vbo_capacity) * 2u;
        const size_t max_cap = static_cast<size_t>(std::numeric_limits<int>::max());
        const size_t new_cap = std::min(std::max(total, doubled), max_cap);
        m_vbo_capacity = static_cast<unsigned int>(new_cap);
        m_upload_buf.resize(m_vbo_capacity);
    }

    size_t write_pos = 0;
    if (point_count > 0)
    {
        std::copy(m_point_vertices.begin(), m_point_vertices.end(), m_upload_buf.begin() + write_pos);
        write_pos += point_count;
    }
    if (line_count > 0)
    {
        std::copy(m_line_vertices.begin(), m_line_vertices.end(), m_upload_buf.begin() + write_pos);
        write_pos += line_count;
    }
    if (tri_count > 0)
    {
        std::copy(m_tri_vertices.begin(), m_tri_vertices.end(), m_upload_buf.begin() + write_pos);
    }

    if (!m_vbo.setVertexData(m_upload_buf.data(), sizeof(Vertex), m_vbo_capacity, RoxVBO::DYNAMIC_DRAW))
    {
        m_vbo_capacity = 0;
        return;
    }

    m_shader.bind();
    m_vbo.bind();

    if (point_count > 0)
        RoxVBO::draw(0, static_cast<unsigned int>(point_count), RoxVBO::POINTS);

    if (line_count > 0)
        RoxVBO::draw(static_cast<unsigned int>(point_count), static_cast<unsigned int>(line_count), RoxVBO::LINES);

    if (tri_count > 0)
        RoxVBO::draw(static_cast<unsigned int>(pt_plus_line), static_cast<unsigned int>(tri_count), RoxVBO::TRIANGLES);

    m_vbo.unbind();
    m_shader.unbind();
}

void RoxDebugDraw::release()
{
    m_vbo.release();
    m_shader.release();
    m_upload_buf.clear();
    m_vbo_capacity = 0;
    m_initialised=false;
}

}
