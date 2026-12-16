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

#include "RoxShader.h"
#include "RoxShaderCodeParser.h"
#include "RoxRender.h"
#include "IRoxRenderAPI.h"

#include <limits>


namespace RoxRender
{
	bool RoxShader::is_binary_shader_caching_enabled = false;
	
	bool RoxShader::addProgram(PROGRAM_TYPE type, const char* code)
	{
		if (type >= PROGRAM_TYPES_COUNT)
		{
			log() << "Unable to add shader program: invalid shader type\n";
			return false;
		}

		if (!code || !code[0])
		{
			log() << "Unable to add shader program: invalid code\n";
			return false;
		}

		m_code[type] = code;

		if (!m_code[VERTEX].empty() && !m_code[PIXEL].empty())
		{
			release();
			m_shdr = getAPIInterface().createShader(m_code[VERTEX].c_str(), m_code[PIXEL].c_str());
			if (m_shdr < 0)
				return false;

			m_buf = getAPIInterface().createUniformBuffer(m_shdr);

			m_uniforms.resize(getAPIInterface().getUniformsCount(m_shdr));
			for (int i = 0; i < (int)m_uniforms.size(); ++i)
				m_uniforms[i] = getAPIInterface().getUniform(m_shdr, i);
			return true;
		}

		return true;
	}

	void RoxShader::bind() const
	{
		getAPIState().shader = m_shdr;
		getAPIState().uniform_buffer = m_buf;
	}

	void RoxShader::unbind()
	{
		getAPIState().shader = -1;
		getAPIState().uniform_buffer = -1;
	}

	int RoxShader::getSamplerLayer(const char* name) const
	{
		if (!name || !name[0])
			return -1;

		for (int i = 0, layer = 0; i < (int)m_uniforms.size(); ++i)
		{
			const Uniform& Uniform = m_uniforms[i];
			if (Uniform.type != UNIFORM_SAMPLER2D && Uniform.type != UNIFORM_SAMPLER_CUBE)
				continue;

			if (Uniform.name == name)
				return layer;

			++layer;
		}

		return -1;
	}

	int RoxShader::findUniform(const char* name) const
	{
		if (!name || !name[0])
			return -1;

		for (int i = 0; i < (int)m_uniforms.size(); ++i)
		{
			if (m_uniforms[i].name == name)
				return i;
		}

		return -1;
	}

	void RoxShader::setUniform(int i, float f0, float f1, float f2, float f3) const
	{
		if (m_buf < 0 || i < 0 || i >= (int)m_uniforms.size())
			return;

		unsigned int count = 0;
		switch (m_uniforms[i].type)
		{
		case UNIFORM_FLOAT: count = 1; break;
		case UNIFORM_VEC2: count = 2; break;
		case UNIFORM_VEC3: count = 3; break;
		case UNIFORM_VEC4: count = 4; break;
		default: return;
		}

		const float f[] = {f0, f1, f2, f3};
		getAPIInterface().setUniform(m_buf, i, f, count);
	}

	void RoxShader::setUniform3Array(int i, const float* f, unsigned int count) const
	{
		if (!f || m_buf < 0 || i < 0 || i >= (int)m_uniforms.size())
			return;

		const Uniform& u = m_uniforms[i];
		if (u.type != UNIFORM_VEC3)
			return;

		if (count > u.array_size)
			count = u.array_size;

		if (!count || count > std::numeric_limits<unsigned int>::max() / 3u)
			return;

		getAPIInterface().setUniform(m_buf, i, f, count * 3u);
	}

	void RoxShader::setUniform4Array(int i, const float* f, unsigned int count) const
	{
		if (!f || m_buf < 0 || i < 0 || i >= (int)m_uniforms.size() || !count)
			return;

		const Uniform& u = m_uniforms[i];
		if (u.type == UNIFORM_VEC4)
		{
			if (count > u.array_size)
				count = u.array_size;

			if (!count || count > std::numeric_limits<unsigned int>::max() / 4u)
				return;

			getAPIInterface().setUniform(m_buf, i, f, count * 4u);
		}
		else if (u.type == UNIFORM_MAT4)
		{
			count /= 4u;
			if (count > u.array_size)
				count = u.array_size;

			if (!count || count > std::numeric_limits<unsigned int>::max() / 16u)
				return;

			getAPIInterface().setUniform(m_buf, i, f, count * 16u);
		}
	}

	void RoxShader::setUniform16Array(int i, const float* f, unsigned int count) const
	{
		if (!f || m_buf < 0 || i < 0 || i >= (int)m_uniforms.size())
			return;

		const Uniform& u = m_uniforms[i];
		if (u.type != UNIFORM_MAT4)
			return;

		if (count > u.array_size)
			count = u.array_size;

		if (!count || count > std::numeric_limits<unsigned int>::max() / 16u)
			return;

		getAPIInterface().setUniform(m_buf, i, f, count * 16u);
	}

	int RoxShader::getUniformsCount() const { return (int)m_uniforms.size(); }

	const char* RoxShader::getUniformName(int idx) const
	{
		return idx >= 0 && idx < (int)m_uniforms.size() ? m_uniforms[idx].name.c_str() : 0;
	}

	RoxShader::UNIFORM_TYPE RoxShader::getUniformType(int idx) const
	{
		return idx >= 0 && idx < (int)m_uniforms.size() ? m_uniforms[idx].type : UNIFORM_NOT_FOUND;
	}

	unsigned int RoxShader::getUniformArraySize(int idx) const
	{
		return idx >= 0 && idx < (int)m_uniforms.size() ? m_uniforms[idx].array_size : 0;
	}

	void RoxShader::setBinaryShaderCachingEnabled(bool enabled) {
		is_binary_shader_caching_enabled = enabled;
	}

	bool RoxShader::isBinaryShaderCachingEnabled() {
		return is_binary_shader_caching_enabled;
	}


	bool RoxShader::setProgramBinaryShader(const char* vertex_code, const char* fragment_code, RoxCompiledShader& compiled_shader)
	{
		release();
		m_shdr = getAPIInterface().setProgramBinaryShader(vertex_code, fragment_code, compiled_shader);
		if (m_shdr < 0)
			return false;

		m_buf = getAPIInterface().createUniformBuffer(m_shdr);
		m_uniforms.resize(getAPIInterface().getUniformsCount(m_shdr));
		for (int i = 0; i < (int)m_uniforms.size(); ++i)
			m_uniforms[i] = getAPIInterface().getUniform(m_shdr, i);
		return true;
	}

	bool RoxShader::getProgramBinaryShader(RoxCompiledShader& compiled_shader) const
	{
		if (m_shdr < 0)
			return false;

		return getAPIInterface().getProgramBinaryShader(m_shdr, compiled_shader);
	}

	void RoxShader::release()
	{
		if (m_shdr >= 0)
		{
			if (getAPIState().shader == m_shdr)
				getAPIState().shader = -1;
			getAPIInterface().removeShader(m_shdr);
		}

		if (m_buf >= 0)
		{
			if (getAPIState().uniform_buffer == m_buf)
				getAPIState().uniform_buffer = -1;
			getAPIInterface().removeUniformBuffer(m_buf);
		}

		m_shdr = m_buf = -1;
		m_uniforms.clear();
	}

}
