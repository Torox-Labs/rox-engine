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

#include "RoxMesh.h"
#include "RoxMemory/RoxMemoryReader.h"
#include "RoxMemory/RoxMemoryWriter.h"
#include "RoxMemory/RoxInvalidObject.h"
#include <stdio.h>
#include <stdint.h>

namespace { const char rms_sign[] = { 'r','o','x',' ','m','e','s','h' }; }

namespace RoxFormats
{

    bool Rms::readChunksInfo(const void* data, size_t size)
    {
        *this = Rms();

        if (!data || !size)
            return false;

        const char* cdata = (const char*)data;
        const char* const data_end = cdata + size;
        Header h;
        cdata += readHeader(h, data, size);
        if (cdata == data)
            return false;

        version = h.version;
        chunks.resize(h.chunks_count);
        for (size_t i = 0; i < chunks.size(); ++i)
        {
            cdata += readChunkInfo(chunks[i], cdata, data_end - cdata);
            cdata += chunks[i].size;
            if (cdata > data_end)
            {
                *this = Rms();
                return false;
            }
        }

        return true;
    }

    size_t Rms::readHeader(Header& out_header, const void* data, size_t size)
    {
        out_header.version = out_header.chunks_count = 0;
        if (size < rms_header_size)
            return 0;

        RoxMemory::RoxMemoryReader reader(data, size);
        if (!reader.test(rms_sign, sizeof(rms_sign)))
            return 0;

        out_header.version = reader.read<uint32_t>();
        if (!out_header.version)
            return 0;

        out_header.chunks_count = reader.read<uint32_t>();

        return reader.getOffset();
    }

    size_t Rms::readChunkInfo(ChunkInfo& out_chunk_info, const void* data, size_t size)
    {
        if (size < sizeof(uint32_t) * 2)
            return 0;

        out_chunk_info.type = out_chunk_info.size = 0;
        RoxMemory::RoxMemoryReader reader(data, size);
        out_chunk_info.type = reader.read<uint32_t>();
        out_chunk_info.size = reader.read<uint32_t>();
        out_chunk_info.data = reader.getData();

        return reader.getOffset();
    }

    size_t Rms::getRmsSize()
    {
        size_t size = rms_header_size;
        for (size_t i = 0; i < chunks.size(); ++i)
            size += getChunkWriteSize(chunks[i].size);

        return size;
    }

    size_t Rms::writeToBuf(void* data, size_t size)
    {
        if (!data)
            return 0;

        char* cdata = (char*)data;
        const char* const data_end = cdata + size;

        Header h;
        h.version = version;
        h.chunks_count = (unsigned int)chunks.size();
        cdata += writeHeaderToBuf(h, data, size);
        if (data == cdata)
            return 0;

        for (size_t i = 0; i < chunks.size(); ++i)
            cdata += writeChunkToBuf(chunks[i], cdata, data_end - cdata);

        return cdata - (char*)data;
    }

    size_t Rms::writeHeaderToBuf(const Header& h, void* to_data, size_t to_size)
    {
        if (!to_data || to_size < rms_header_size)
            return 0;

        RoxMemory::RoxMemoryWriter writer(to_data, to_size);
        writer.write(rms_sign, sizeof(rms_sign));
        writer.writeUint(h.version);
        writer.writeUint(h.chunks_count);

        return writer.getOffset();
    }

    size_t Rms::getChunkWriteSize(size_t chunk_data_size) { return chunk_data_size + sizeof(uint32_t) * 2; }

    size_t Rms::writeChunkToBuf(const ChunkInfo& chunk, void* to_data, size_t to_size)
    {
        if (!to_data || to_size < getChunkWriteSize(chunk.size))
            return 0;

        RoxMemory::RoxMemoryWriter writer(to_data, to_size);
        writer.writeUint(chunk.type);
        writer.writeUint(chunk.size);
        if (!chunk.size)
            return writer.getOffset();

        if (!chunk.data)
            return 0;

        writer.write(chunk.data, chunk.size);
        return writer.getOffset();
    }

    size_t RmsMeshChunk::readHeader(const void* data, size_t size, int version)
    {
        *this = RmsMeshChunk();

        if (!data || !size)
            return 0;

        typedef uint32_t uint;
        typedef uint16_t ushort;
        typedef uint8_t uchar;

        RoxMemory::RoxMemoryReader reader(data, size);

        aabb_min = reader.read<RoxMath::Vector3>();
        aabb_max = reader.read<RoxMath::Vector3>();

        elements.resize(reader.read<uchar>());
        for (size_t i = 0; i < elements.size(); ++i)
        {
            Element& e = elements[i];

            e.offset = vertex_stride;
            e.type = reader.read<uchar>();
            e.dimension = reader.read<uchar>();
            e.data_type = version > 1 ? (VertexAttribType)reader.read<uchar>() : float32;
            switch (e.data_type)
            {
            case float16: vertex_stride += e.dimension * 2; break;
            case float32: vertex_stride += e.dimension * 4; break;
            default:
                *this = RmsMeshChunk();
                return 0;
            };
            e.semantics = reader.readString();
        }

        if (!vertex_stride)
        {
            *this = RmsMeshChunk();
            return 0;
        }

        verts_count = reader.read<uint>();
        if (!reader.checkRemained(verts_count * vertex_stride))
        {
            *this = RmsMeshChunk();
            return 0;
        }

        vertices_data = reader.getData();
        if (!reader.skip(verts_count * vertex_stride))
        {
            *this = RmsMeshChunk();
            return 0;
        }

        const uint index_size = reader.read<uchar>();
        switch (index_size)
        {
        case no_indices: break;

        case index2b:
        case index4b:
            indices_count = reader.read<uint>();
            if (!reader.checkRemained(indices_count * index_size))
            {
                *this = RmsMeshChunk();
                return 0;
            }

            indices_data = reader.getData();
            if (!reader.skip(index_size * indices_count))
            {
                *this = RmsMeshChunk();
                return 0;
            }
            break;

        default: return 0;
        }

        this->index_size = (IndSize)index_size;

        lods.resize(reader.read<ushort>());
        for (size_t i = 0; i < lods.size(); ++i)
        {
            Lod& l = lods[i];
            l.groups.resize(reader.read<ushort>());
            for (size_t j = 0; j < l.groups.size(); ++j)
            {
                Group& g = l.groups[j];
                g.name = reader.readString();

                g.aabb_min = reader.read<RoxMath::Vector3>();
                g.aabb_max = reader.read<RoxMath::Vector3>();

                g.material_idx = reader.read<ushort>();
                g.offset = reader.read<uint>();
                g.count = reader.read<uint>();
                g.element_type = version > 1 ? DrawElementType(reader.read<uchar>()) : triangles;
            }
        }

        return reader.getOffset();
    }

    size_t RmsMeshChunk::writeToBuf(void* to_data, size_t to_size) const
    {
        RoxMemory::RoxMemoryWriter writer(to_data, to_size);

        writer.write(aabb_min);
        writer.write(aabb_max);

        writer.writeUbyte((unsigned char)elements.size());
        for (size_t i = 0; i < elements.size(); ++i)
        {
            const Element& e = elements[i];
            writer.writeUbyte(e.type);
            writer.writeUbyte(e.dimension);
            writer.writeUbyte(e.data_type);
            writer.writeString(e.semantics);
        }

        writer.writeUint(verts_count);
        writer.write(vertices_data, verts_count * vertex_stride);
        writer.writeUbyte(index_size);
        if (index_size)
        {
            writer.writeUint(indices_count);
            writer.write(indices_data, indices_count * index_size);
        }

        writer.writeUshort((unsigned short)lods.size());
        for (size_t i = 0; i < lods.size(); ++i)
        {
            const Lod& l = lods[i];
            writer.writeUshort((unsigned short)l.groups.size());
            for (size_t j = 0; j < l.groups.size(); ++j)
            {
                const Group& g = l.groups[j];
                writer.writeString(g.name);

                writer.write(g.aabb_min);
                writer.write(g.aabb_max);

                writer.writeUshort(g.material_idx);
                writer.writeUint(g.offset);
                writer.writeUint(g.count);
                writer.writeUbyte(g.element_type);
            }
        }

        return writer.getOffset();
    }

    bool RmsMaterialChunk::read(const void* data, size_t size, int version)
    {
        *this = RmsMaterialChunk();

        if (!data || !size)
            return false;

        RoxMemory::RoxMemoryReader reader(data, size);

        materials.resize(reader.read<uint16_t>());
        for (size_t i = 0; i < materials.size(); ++i)
        {
            MaterialInfo& m = materials[i];
            m.name = reader.readString();

            m.textures.resize(reader.read<uint16_t>());
            for (size_t j = 0; j < m.textures.size(); ++j)
            {
                m.textures[j].semantics = reader.readString();
                m.textures[j].filename = reader.readString();
            }

            m.strings.resize(reader.read<uint16_t>());
            for (size_t j = 0; j < m.strings.size(); ++j)
            {
                m.strings[j].name = reader.readString();
                m.strings[j].value = reader.readString();
            }

            m.vectors.resize(reader.read<uint16_t>());
            for (size_t j = 0; j < m.vectors.size(); ++j)
            {
                m.vectors[j].name = reader.readString();
                m.vectors[j].value.x = reader.read<float>();
                m.vectors[j].value.y = reader.read<float>();
                m.vectors[j].value.z = reader.read<float>();
                m.vectors[j].value.w = reader.read<float>();
            }

            m.ints.resize(reader.read<uint16_t>());
            for (size_t j = 0; j < m.ints.size(); ++j)
            {
                m.ints[j].name = reader.readString();
                m.ints[j].value = reader.read<int32_t>();
            }
        }

        return true;
    }

    size_t RmsMaterialChunk::writeToBuf(void* to_data, size_t to_size) const
    {
        RoxMemory::RoxMemoryWriter writer(to_data, to_size);
        writer.writeUshort((unsigned short)materials.size());
        for (size_t i = 0; i < materials.size(); ++i)
        {
            const MaterialInfo& m = materials[i];
            writer.writeString(m.name);

            writer.writeUshort((unsigned short)m.textures.size());
            for (size_t j = 0; j < m.textures.size(); ++j)
            {
                writer.writeString(m.textures[j].semantics);
                writer.writeString(m.textures[j].filename);
            }

            writer.writeUshort((unsigned short)m.strings.size());
            for (size_t j = 0; j < m.strings.size(); ++j)
            {
                writer.writeString(m.strings[j].name);
                writer.writeString(m.strings[j].value);
            }

            writer.writeUshort((unsigned short)m.vectors.size());
            for (size_t j = 0; j < m.vectors.size(); ++j)
            {
                writer.writeString(m.vectors[j].name);
                writer.writeFloat(m.vectors[j].value.x);
                writer.writeFloat(m.vectors[j].value.y);
                writer.writeFloat(m.vectors[j].value.z);
                writer.writeFloat(m.vectors[j].value.w);
            }

            writer.writeUshort((unsigned short)m.ints.size());
            for (size_t j = 0; j < m.ints.size(); ++j)
            {
                writer.writeString(m.ints[j].name);
                writer.writeInt(m.ints[j].value);
            }
        }

        return writer.getOffset();
    }

    template<typename t> t& addParam(const char* name, std::vector<t>& array, bool unique)
    {
        if (unique)
        {
            for (size_t i = 0; i < array.size(); ++i)
                if (*((std::string*)&array[i]) == name)
                    return array[i];
        }

        array.resize(array.size() + 1);
        ((std::string*)&array.back())->assign(name);
        return array.back();
    }

    void RmsMaterialChunk::MaterialInfo::addTextureInfo(const char* semantics, const char* filename, bool unique)
    {
        if (semantics && filename)
            addParam(semantics, textures, unique).filename.assign(filename);
    }

    void RmsMaterialChunk::MaterialInfo::addStringParam(const char* name, const char* value, bool unique)
    {
        if (name && value) addParam(name, strings, unique).value.assign(value);
    }

    void RmsMaterialChunk::MaterialInfo::addVectorParam(const char* name, const RoxMath::Vector4& value, bool unique)
    {
        if (name) addParam(name, vectors, unique).value = value;
    }

    void RmsMaterialChunk::MaterialInfo::addIntParam(const char* name, int value, bool unique)
    {
        if (name) addParam(name, ints, unique).value = value;
    }

    void RmsSkeletonChunk::sort()
    {
        for (int i = 0; i<int(bones.size()); ++i)
        {
            bool had_sorted = false;
            for (int j = 0; j<int(bones.size()); ++j)
            {
                const int p = bones[j].parent;
                if (p <= j)
                    continue;

                had_sorted = true;
                std::swap(bones[j], bones[p]);
                for (int k = 0; k < (int)bones.size(); ++k)
                {
                    if (bones[k].parent == j)
                        bones[k].parent = p;
                    else if (bones[k].parent == p)
                        bones[k].parent = j;
                }
            }

            if (!had_sorted)
                break;
        }
    }

    int RmsSkeletonChunk::getBoneIdx(const char* name) const
    {
        if (!name)
            return -1;

        for (int i = 0; i < (int)bones.size(); ++i)
        {
            if (bones[i].name == name)
                return i;
        }

        return -1;
    }

    RmsSkeletonChunk::Bone& RmsSkeletonChunk::addBone(const char* name)
    {
        if (!name)
            return RoxMemory::invalidObject<Bone>();

        for (size_t i = 0; i < bones.size(); ++i)
        {
            if (bones[i].name == name)
                return bones[i];
        }

        bones.resize(bones.size() + 1);
        bones.back().name = name;
        return bones.back();
    }

    bool RmsSkeletonChunk::read(const void* data, size_t size, int version)
    {
        *this = RmsSkeletonChunk();

        if (!data || !size)
            return false;

        RoxMemory::RoxMemoryReader reader(data, size);

        bones.resize(reader.read<int32_t>());
        for (size_t i = 0; i < bones.size(); ++i)
        {
            Bone& b = bones[i];
            b.name = reader.readString();
            b.rot = reader.read<RoxMath::Quaternion>();
            b.pos = reader.read<RoxMath::Vector3>();
            b.parent = reader.read<int32_t>();
        }

        return true;
    }

    size_t RmsSkeletonChunk::writeToBuf(void* to_data, size_t to_size) const
    {
        RoxMemory::RoxMemoryWriter writer(to_data, to_size);
        writer.writeUint((unsigned int)bones.size());
        for (size_t i = 0; i < bones.size(); ++i)
        {
            const Bone& b = bones[i];
            writer.writeString(b.name);
            writer.write(b.rot);
            writer.write(b.pos);
            writer.writeInt(b.parent);
        }

        return writer.getOffset();
    }

    void RmsGeneralChunk::Object::addStringParam(const char* name, const char* value, bool unique)
    {
        if (name && value) addParam(name, strings, unique).value.assign(value);
    }

    void RmsGeneralChunk::Object::addVectorParam(const char* name, const RoxMath::Vector4& value, bool unique)
    {
        if (name) addParam(name, vectors, unique).value = value;
    }

    bool RmsGeneralChunk::read(const void* data, size_t size, int version)
    {
        *this = RmsGeneralChunk();

        if (!data || !size)
            return false;

        RoxMemory::RoxMemoryReader reader(data, size);

        objects.resize(reader.read<uint16_t>());
        for (size_t i = 0; i < objects.size(); ++i)
        {
            Object& o = objects[i];
            o.name = reader.readString();
            o.type = reader.readString();

            o.strings.resize(reader.read<uint16_t>());
            for (size_t j = 0; j < o.strings.size(); ++j)
            {
                o.strings[j].name = reader.readString();
                o.strings[j].value = reader.readString();
            }

            o.vectors.resize(reader.read<uint16_t>());
            for (size_t j = 0; j < o.vectors.size(); ++j)
            {
                o.vectors[j].name = reader.readString();
                o.vectors[j].value.x = reader.read<float>();
                o.vectors[j].value.y = reader.read<float>();
                o.vectors[j].value.z = reader.read<float>();
                o.vectors[j].value.w = reader.read<float>();
            }
        }

        return true;
    }

    size_t RmsGeneralChunk::writeToBuf(void* to_data, size_t to_size) const
    {
        RoxMemory::RoxMemoryWriter writer(to_data, to_size);
        writer.writeUshort((unsigned short)objects.size());
        for (size_t i = 0; i < objects.size(); ++i)
        {
            const Object& o = objects[i];
            writer.writeString(o.name);
            writer.writeString(o.type);

            writer.writeUshort((unsigned short)o.strings.size());
            for (size_t j = 0; j < o.strings.size(); ++j)
            {
                writer.writeString(o.strings[j].name);
                writer.writeString(o.strings[j].value);
            }

            writer.writeUshort((unsigned short)o.vectors.size());
            for (size_t j = 0; j < o.vectors.size(); ++j)
            {
                writer.writeString(o.vectors[j].name);
                writer.writeFloat(o.vectors[j].value.x);
                writer.writeFloat(o.vectors[j].value.y);
                writer.writeFloat(o.vectors[j].value.z);
                writer.writeFloat(o.vectors[j].value.w);
            }
        }

        return writer.getOffset();
    }

}
