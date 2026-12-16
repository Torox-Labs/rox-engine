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

#include "RoxVBO.h"
#include "IRoxRenderAPI.h"
#include "RoxStatistics.h"
#include "RoxMemory/RoxTmpBuffers.h"

#include <limits>

using uint = unsigned int;

namespace RoxRender
{
	namespace
	{
		uint active_vert_count = 0;
		uint active_ind_count = 0;
		RoxVBO::ELEMENT_TYPE active_element_type = RoxVBO::TRIANGLES;
	}

	void RoxVBO::bindVerts() const
	{
		getAPIState().vertex_buffer = m_verts;
		active_element_type = m_element_type;
		active_vert_count = m_vert_count;
	}

	void RoxVBO::bindIndices() const
	{
		getAPIState().index_buffer = m_indices;
		active_ind_count = m_ind_count;
	}

	void RoxVBO::unbind() { getAPIState().vertex_buffer = getAPIState().index_buffer = -1; }

	void RoxVBO::draw()
	{
		draw(0, getAPIState().index_buffer < 0 ? active_vert_count : active_ind_count, active_element_type);
	}

	void RoxVBO::draw(uint count) { draw(0, count, active_element_type); }

	void RoxVBO::draw(uint offset, uint count, ELEMENT_TYPE el_type, uint instances)
	{
		IRoxRenderAPI::State& s = getAPIState();

		const uint total = s.index_buffer < 0 ? active_vert_count : active_ind_count;
		if (!count || offset > total || count > total - offset)
			return;

		s.primitive = el_type;
		s.index_offset = offset;
		s.index_count = count;
		s.instances_count = instances;

		getAPIInterface().draw(s);

		if (Statistics::enabled())
		{
			++Statistics::get().draw_count;
			Statistics::get().verts_count += count * instances;

			const uint tri_count = (el_type == RoxVBO::TRIANGLES
				                        ? count / 3
				                        : (el_type == RoxVBO::TRIANGLE_STRIP
					                           ? (count >= 2 ? count - 2 : 0)
					                           : 0)) * instances;
			if (getState().blend)
				Statistics::get().transparent_poly_count += tri_count;
			else
				Statistics::get().opaque_poly_count += tri_count;
		}
	}

	void RoxVBO::transformFeedback(RoxVBO& target)
	{
		IRoxRenderAPI::TfState s;
		(IRoxRenderAPI::RenderState&)s = (IRoxRenderAPI::RenderState&)getAPIState();
		s.vertex_buffer_out = target.m_verts;
		s.primitive = active_element_type;
		s.index_offset = s.out_offset = 0;
		s.index_count = getAPIState().index_buffer < 0 ? active_vert_count : active_ind_count;
		s.instances_count = 1;
		getAPIInterface().transformFeedback(s);
	}

	void RoxVBO::transformFeedback(RoxVBO& target, uint src_offset, uint dst_offset, uint count, ELEMENT_TYPE type)
	{
		IRoxRenderAPI::TfState s;
		(IRoxRenderAPI::RenderState&)s = (IRoxRenderAPI::RenderState&)getAPIState();

		const uint total = s.index_buffer < 0 ? active_vert_count : active_ind_count;
		if (!count || src_offset > total || count > total - src_offset)
			return;

		s.vertex_buffer_out = target.m_verts;
		s.primitive = type;
		s.index_offset = src_offset;
		s.out_offset = dst_offset;
		s.index_count = count;
		s.instances_count = 1;
		getAPIInterface().transformFeedback(s);
	}

	bool RoxVBO::setVertexData(const void* data, uint vert_stride, uint vert_count, USAGE_HINT usage)
	{
		IRoxRenderAPI& api = getAPIInterface();

		if (!vert_count || !vert_stride ||
			vert_stride > static_cast<uint>(std::numeric_limits<int>::max()) ||
			vert_count > static_cast<uint>(std::numeric_limits<int>::max()))
		{
			if (m_verts >= 0)
				releaseVerts();
			return false;
		}

		if (m_verts >= 0)
		{
			if (vert_stride == static_cast<uint>(m_stride) && vert_count == static_cast<uint>(m_vert_count))
			{
				api.updateVertexBuffer(m_verts, data);
				return true;
			}

			releaseVerts();
		}

		m_verts = api.createVertexBuffer(data, vert_stride, vert_count, usage);
		if (m_verts < 0)
			return false;

		m_vert_count = static_cast<int>(vert_count);
		m_stride = static_cast<int>(vert_stride);
		getAPIInterface().setVertexLayout(m_verts, m_layout);
		return true;
	}

	bool RoxVBO::setIndexData(const void* data, INDEX_SIZE size, uint indices_count, USAGE_HINT usage)
	{
		IRoxRenderAPI& api = getAPIInterface();

		if (m_indices >= 0)
			releaseIndices();

		if (!indices_count || indices_count > static_cast<uint>(std::numeric_limits<int>::max()))
			return false;

		m_indices = api.createIndexBuffer(data, size, indices_count, usage);
		if (m_indices < 0)
			return false;

		m_ind_count = static_cast<int>(indices_count);
		m_ind_size = size;
		return true;
	}

	void RoxVBO::setVertices(uint offset, uint dimension, VERTEX_ATRIB_TYPE type)
	{
		if (dimension > 4)
			return;

		m_layout.pos.offset = offset;
		m_layout.pos.dimension = dimension;
		m_layout.pos.type = type;
		setLayout(m_layout);
	}

	void RoxVBO::setNormals(uint offset, VERTEX_ATRIB_TYPE type)
	{
		m_layout.normal.offset = offset;
		m_layout.normal.dimension = 3;
		m_layout.normal.type = type;
		setLayout(m_layout);
	}

	void RoxVBO::setTexCoord(uint tex_coord_idx, uint offset, uint dimension, VERTEX_ATRIB_TYPE type)
	{
		if (tex_coord_idx >= max_tex_coord || dimension > 4)
			return;

		m_layout.tex_coord[tex_coord_idx].offset = offset;
		m_layout.tex_coord[tex_coord_idx].dimension = dimension;
		m_layout.tex_coord[tex_coord_idx].type = type;
		setLayout(m_layout);
	}

	void RoxVBO::setColors(uint offset, uint dimension, VERTEX_ATRIB_TYPE type)
	{
		if (dimension > 4)
			return;

		m_layout.color.offset = offset;
		m_layout.color.dimension = dimension;
		m_layout.color.type = type;
		setLayout(m_layout);
	}

	void RoxVBO::setLayout(const Layout& l)
	{
		m_layout = l;
		if (m_verts >= 0)
			getAPIInterface().setVertexLayout(m_verts, m_layout);
	}

	void RoxVBO::setElementType(ELEMENT_TYPE type)
	{
		if (m_verts >= 0 && getAPIState().vertex_buffer == m_verts)
			active_element_type = type;
		m_element_type = type;
	}

	bool RoxVBO::getVertexData(RoxMemory::RoxTmpBufferRef& data) const
	{
		if (m_verts < 0 || m_stride <= 0 || m_vert_count <= 0)
		{
			data.free();
			return false;
		}

		const size_t stride = static_cast<size_t>(m_stride);
		const size_t count = static_cast<size_t>(m_vert_count);
		if (stride > std::numeric_limits<size_t>::max() / count)
		{
			data.free();
			return false;
		}

		data.allocate(stride * count);
		if (!data.getData() || !getAPIInterface().getVertexData(m_verts, data.getData()))
		{
			data.free();
			return false;
		}

		return true;
	}

	bool RoxVBO::getIndexData(RoxMemory::RoxTmpBufferRef& data) const
	{
		if (m_indices < 0 || m_ind_count <= 0 || m_ind_size <= 0)
		{
			data.free();
			return false;
		}

		const size_t count = static_cast<size_t>(m_ind_count);
		const size_t ind_size = static_cast<size_t>(m_ind_size);
		if (count > std::numeric_limits<size_t>::max() / ind_size)
		{
			data.free();
			return false;
		}

		data.allocate(count * ind_size);
		if (!data.getData() || !getAPIInterface().getIndexData(m_indices, data.getData()))
		{
			data.free();
			return false;
		}

		return true;
	}

	const RoxVBO::Layout& RoxVBO::getLayout() const { return m_layout; }
	RoxVBO::INDEX_SIZE RoxVBO::getIndexSize() const { return m_ind_size; }
	RoxVBO::ELEMENT_TYPE RoxVBO::getElementType() const { return m_element_type; }
	uint RoxVBO::getVertStride() const { return m_stride; }
	uint RoxVBO::getVertOffset() const { return m_layout.pos.offset; }
	uint RoxVBO::getVertDimension() const { return m_layout.pos.dimension; }
	uint RoxVBO::getNormalsOffset() const { return m_layout.normal.offset; }
	uint RoxVBO::getTexCoordOffset(uint idx) const { return idx < max_tex_coord ? m_layout.tex_coord[idx].offset : 0; }
	uint RoxVBO::getTexCoordDimension(uint idx) const { return idx < max_tex_coord ? m_layout.tex_coord[idx].dimension : 0; }
	uint RoxVBO::getColorsOffset() const { return m_layout.color.offset; }
	uint RoxVBO::getColorsDimension() const { return m_layout.color.dimension; }
	uint RoxVBO::getVertsCount() const { return m_vert_count; }
	uint RoxVBO::getIndicesCount() const { return m_ind_count; }

	uint RoxVBO::getUsedVmemSize()
	{
		//ToDo

		return 0;
	}

	void RoxVBO::release()
	{
		releaseVerts();
		releaseIndices();
		m_layout = Layout();
	}

	void RoxVBO::releaseVerts()
	{
		if (m_verts < 0)
			return;

		IRoxRenderAPI::State& s = getAPIState();
		getAPIInterface().removeVertexBuffer(m_verts);
		if (s.vertex_buffer == m_verts)
			s.vertex_buffer = -1;
		m_verts = -1;
		m_vert_count = 0;
		m_stride = 0;
	}

	void RoxVBO::releaseIndices()
	{
		if (m_indices < 0)
			return;

		IRoxRenderAPI::State& s = getAPIState();
		getAPIInterface().removeIndexBuffer(m_indices);
		if (s.index_buffer == m_indices)
			s.index_buffer = -1;
		m_indices = -1;
		m_ind_size = INDEX_2D;
		m_ind_count = 0;
	}

	bool RoxVBO::isTransformFeedbackSupported() { return getAPIInterface().isTransformFeedbackSupported(); }
}
