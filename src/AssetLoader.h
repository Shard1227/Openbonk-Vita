#pragma once
#include <cstdint>
#include <vector>

namespace ob {

struct MeshVertex {
    float x, y, z;
    float nx, ny, nz;
    float u, v;
};

static_assert(sizeof(MeshVertex) == 32, "MeshVertex layout mismatch");

struct MeshData {
    std::vector<MeshVertex> vertices;
    uint32_t vertexCount = 0; // Retained even after CPU vertices are freed on VBO upload
    bool loaded = false;
};

struct TextureData {
    uint16_t width = 0;
    uint16_t height = 0;
    std::vector<uint8_t> rgba; // width * height * 4
    bool loaded = false;
};

// Binary formats produced by tools/convert_assets.py for zero-overhead Vita loading:
//   .obm (OpenBonk Mesh):    "OBM1" (4B) + uint32 vertexCount + MeshVertex[vertexCount]
//   .obt (OpenBonk Texture): "OBT1" (4B) + uint16 width + uint16 height + uint8 rgba[w*h*4]
class AssetLoader {
public:
    static bool loadOBM(const char* path, MeshData& out);
    static bool loadOBJ(const char* path, MeshData& out);
    static bool loadOBT(const char* path, TextureData& out);
};

} // namespace ob
