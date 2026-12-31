#pragma once

#include "RoxShader.h"

#include <string>
#include <vector>

namespace RoxRender
{

struct MetalUniformBinding
{
    std::string name;
    RoxShader::UNIFORM_TYPE type = RoxShader::UNIFORM_NOT_FOUND;
    unsigned int array_size = 1;

    // Byte offsets inside VS / FS std140 UBO buffers (-1 if unused in that stage)
    int vs_byte_offset = -1;
    int fs_byte_offset = -1;

    unsigned int vs_array_stride = 0;
    unsigned int fs_array_stride = 0;
    unsigned int vs_matrix_stride = 0;
    unsigned int fs_matrix_stride = 0;

    // Sampler binding index (0..max_layers-1) for sampler2D / samplerCube
    int sampler_slot = -1;
    bool sampler_in_vs = false;
    bool sampler_in_fs = false;
};

struct MetalTranspileResult
{
    bool success = false;
    std::string error;

    std::string vertex_msl;
    std::string fragment_msl;
    std::string vertex_entry = "main0";
    std::string fragment_entry = "main0";

    // Fixed vertex attribute locations referenced by the vertex shader:
    // 0 = position, 1 = normal, 2 = color, 3+i = tex_coord[i]
    std::vector<int> vertex_attributes;

    // Deterministic order matching RoxShader::getUniform / getSamplerLayer
    std::vector<MetalUniformBinding> uniforms;

    unsigned int vs_ubo_size = 0;
    unsigned int fs_ubo_size = 0;

    int vs_flip_y_offset = -1;
    int mat_mvp_offset = -1;
    int mat_mv_offset = -1;
    int mat_p_offset = -1;
};

bool transpileGlslToMetal(const char* vertex_code,
                          const char* fragment_code,
                          MetalTranspileResult& out);

} // namespace RoxRender
