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

#include <vector>
#include <string>
#include <stddef.h>

#include "RoxMath/RoxVector.h"
#include "RoxMath/RoxQuaternion.h"

namespace RoxFormats
{

    struct Rms
    {
        unsigned int version;

        struct ChunkInfo
        {
            unsigned int type;
            unsigned int size;
            const void* data;
        };

        enum SectionType
        {
            mesh_data,
            skeleton,
            materials,
            general
        };

        std::vector<ChunkInfo> chunks;

        Rms() : version(0) {}

    public:
        bool readChunksInfo(const void* data, size_t size);

    public:
        struct Header
        {
            unsigned int version;
            unsigned int chunks_count;
        };

        static size_t readHeader(Header& out_header, const void* data, size_t size = rms_header_size);
        static size_t readChunkInfo(ChunkInfo& out_chunk_info, const void* data, size_t size);

    public:
        size_t getRmsSize();
        size_t writeToBuf(void* to_data, size_t to_size); //to_size=getRmsSize()

    public:
        static size_t writeHeaderToBuf(unsigned int chunks_count, void* to_data, size_t to_size = rms_header_size)
        {
            Header h; h.version = latest_version, h.chunks_count = chunks_count;
            return writeHeaderToBuf(h, to_data, to_size);
        }

        static size_t writeHeaderToBuf(const Header& h, void* to_data, size_t to_size = rms_header_size);

        static size_t getChunkWriteSize(size_t chunk_data_size);
        static size_t writeChunkToBuf(const ChunkInfo& chunk, void* to_data, size_t to_size); //to_size=getChunkWriteSize()

    public:
        const static size_t rms_header_size = 16;
        const static unsigned int latest_version = 2;
    };

    struct RmsMeshChunk
    {
        enum ElType
        {
            pos,
            normal,
            color,
            tc0 = 100
        };

        enum VertexAttribType
        {
            float16,
            float32,
            uint8
        };

        enum IndSize
        {
            no_indices = 0,
            index2b = 2,
            index4b = 4
        };

        struct Element
        {
            unsigned int type;
            unsigned int dimension;
            unsigned int offset;
            VertexAttribType data_type;
            std::string semantics;

            Element() : type(0), dimension(0), offset(0), data_type(float32) {}
        };

        enum DrawElementType
        {
            triangles,
            triangle_strip,
            points,
            lines,
            line_strip
        };

        struct Group
        {
            RoxMath::Vector3 aabb_min;
            RoxMath::Vector3 aabb_max;

            std::string name;
            unsigned int material_idx;
            unsigned int offset;
            unsigned int count;
            DrawElementType element_type;

            Group() : material_idx(0), offset(0), count(0), element_type(triangles) {}
        };

        struct Lod { std::vector<Group> groups; };

        RoxMath::Vector3 aabb_min;
        RoxMath::Vector3 aabb_max;

        std::vector<Element> elements;
        unsigned int verts_count;
        unsigned int vertex_stride;
        const void* vertices_data;

        IndSize index_size;
        unsigned int indices_count;
        const void* indices_data;

        std::vector<Lod> lods;

    public:
        RmsMeshChunk() : verts_count(0), vertex_stride(0), vertices_data(0),
            index_size(no_indices), indices_count(0), indices_data(0) {
        }
    public:
        size_t readHeader(const void* data, size_t size, int version); //0 if invalid

    public:
        size_t getChunkSize() const { return writeToBuf(0, 0); }
        size_t writeToBuf(void* to_data, size_t to_size) const;
    };

    struct RmsMaterialChunk
    {
        struct TextureInfo
        {
            std::string semantics;
            std::string filename;
        };

        struct StringParam
        {
            std::string name;
            std::string value;
        };

        struct VectorParam
        {
            std::string name;
            RoxMath::Vector4 value;
        };

        struct IntParam
        {
            std::string name;
            int value;

            IntParam() : value(0) {}
        };

        struct MaterialInfo
        {
            std::string name;
            std::vector<TextureInfo> textures;
            std::vector<StringParam> strings;
            std::vector<VectorParam> vectors;
            std::vector<IntParam> ints;

        public:
            void addTextureInfo(const char* semantics, const char* filename, bool unique = true);
            void addStringParam(const char* name, const char* value, bool unique = true);
            void addVectorParam(const char* name, const RoxMath::Vector4& value, bool unique = true);
            void addIntParam(const char* name, int value, bool unique = true);
        };

        std::vector<MaterialInfo> materials;

    public:
        bool read(const void* data, size_t size, int version);

    public:
        size_t getChunkSize() const { return writeToBuf(0, 0); }
        size_t writeToBuf(void* to_data, size_t to_size) const;
    };

    struct RmsSkeletonChunk
    {
        struct Bone
        {
            std::string name;
            RoxMath::Quaternion rot;
            RoxMath::Vector3 pos;
            int parent;

            Bone() : parent(-1) {}
        };

        std::vector<Bone> bones;

    public:
        void sort();
        int getBoneIdx(const char* name) const;
        Bone& addBone(const char* name);

    public:
        bool read(const void* data, size_t size, int version);

    public:
        size_t getChunkSize() const { return writeToBuf(0, 0); }
        size_t writeToBuf(void* to_data, size_t to_size) const;
    };

    struct RmsGeneralChunk
    {
        struct StringParam
        {
            std::string name;
            std::string value;
        };

        struct VectorParam
        {
            std::string name;
            RoxMath::Vector4 value;
        };

        struct Object
        {
            std::string name;
            std::string type;
            std::vector<StringParam> strings;
            std::vector<VectorParam> vectors;

            void addStringParam(const char* name, const char* value, bool unique = true);
            void addVectorParam(const char* name, const RoxMath::Vector4& value, bool unique = true);
        };

        std::vector<Object> objects;

    public:
        bool read(const void* data, size_t size, int version);

    public:
        size_t getChunkSize() const { return writeToBuf(0, 0); }
        size_t writeToBuf(void* to_data, size_t to_size) const;
    };

}
