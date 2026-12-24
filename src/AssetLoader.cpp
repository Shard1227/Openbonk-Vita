#include "AssetLoader.h"
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <sstream>
#include <string>

namespace ob {

static void normalizeMeshToGroundUnit(MeshData& mesh) {
    if (mesh.vertices.empty()) return;
    float minX = mesh.vertices[0].x, maxX = minX;
    float minY = mesh.vertices[0].y, maxY = minY;
    float minZ = mesh.vertices[0].z, maxZ = minZ;
    for (const auto& v : mesh.vertices) {
        if (v.x < minX) minX = v.x;
        if (v.x > maxX) maxX = v.x;
        if (v.y < minY) minY = v.y;
        if (v.y > maxY) maxY = v.y;
        if (v.z < minZ) minZ = v.z;
        if (v.z > maxZ) maxZ = v.z;
    }
    float cx = 0.5f * (minX + maxX);
    float cz = 0.5f * (minZ + maxZ);
    float sx = maxX - minX;
    float sy = maxY - minY;
    float sz = maxZ - minZ;
    float span = std::max(sy, std::max(sx * 0.85f, sz * 0.85f));
    float scale = (span > 1e-5f) ? (2.0f / span) : 1.0f;
    for (auto& v : mesh.vertices) {
        v.x = (v.x - cx) * scale;
        v.y = (v.y - minY) * scale;
        v.z = (v.z - cz) * scale;
    }
}

bool AssetLoader::loadOBM(const char* path, MeshData& out) {
    out = MeshData{};
    FILE* f = std::fopen(path, "rb");
    if (!f) return false;

    char magic[4] = {};
    uint32_t count = 0;
    if (std::fread(magic, 1, 4, f) != 4 || std::memcmp(magic, "OBM1", 4) != 0) {
        std::fclose(f);
        return false;
    }
    if (std::fread(&count, sizeof(count), 1, f) != 1 || count == 0 || count > 48000 || (count % 3) != 0) {
        std::fclose(f);
        return false;
    }

    out.vertices.resize(count);
    size_t got = std::fread(out.vertices.data(), sizeof(MeshVertex), count, f);
    std::fclose(f);
    if (got != count) {
        out.vertices.clear();
        return false;
    }

    out.vertexCount = static_cast<uint32_t>(out.vertices.size());
    out.loaded = true;
    return true;
}

bool AssetLoader::loadOBJ(const char* path, MeshData& out) {
    out = MeshData{};
    FILE* f = std::fopen(path, "r");
    if (!f) return false;

    struct V3 { float x, y, z; };
    struct V2 { float u, v; };
    std::vector<V3> pos;
    std::vector<V3> nrm;
    std::vector<V2> uv;

    char line[512];
    while (std::fgets(line, sizeof(line), f)) {
        if (line[0] == 'v' && line[1] == ' ') {
            V3 p{};
            if (std::sscanf(line + 2, "%f %f %f", &p.x, &p.y, &p.z) == 3) pos.push_back(p);
        } else if (line[0] == 'v' && line[1] == 'n' && line[2] == ' ') {
            V3 n{};
            if (std::sscanf(line + 3, "%f %f %f", &n.x, &n.y, &n.z) == 3) nrm.push_back(n);
        } else if (line[0] == 'v' && line[1] == 't' && line[2] == ' ') {
            V2 t{};
            if (std::sscanf(line + 3, "%f %f", &t.u, &t.v) == 2) uv.push_back(t);
        } else if (line[0] == 'f' && line[1] == ' ') {
            std::istringstream iss(line + 2);
            std::string tok;
            std::vector<MeshVertex> face;
            while (iss >> tok) {
                int vi = 0, ti = 0, ni = 0;
                if (std::sscanf(tok.c_str(), "%d/%d/%d", &vi, &ti, &ni) == 3) {
                } else if (std::sscanf(tok.c_str(), "%d//%d", &vi, &ni) == 2) {
                } else if (std::sscanf(tok.c_str(), "%d/%d", &vi, &ti) == 2) {
                } else {
                    std::sscanf(tok.c_str(), "%d", &vi);
                }

                MeshVertex mv{};
                if (vi < 0) vi = static_cast<int>(pos.size()) + 1 + vi;
                if (ni < 0) ni = static_cast<int>(nrm.size()) + 1 + ni;
                if (ti < 0) ti = static_cast<int>(uv.size()) + 1 + ti;
                if (vi > 0 && vi <= static_cast<int>(pos.size())) {
                    mv.x = pos[vi - 1].x; mv.y = pos[vi - 1].y; mv.z = pos[vi - 1].z;
                }
                if (ni > 0 && ni <= static_cast<int>(nrm.size())) {
                    mv.nx = nrm[ni - 1].x; mv.ny = nrm[ni - 1].y; mv.nz = nrm[ni - 1].z;
                } else {
                    mv.ny = 1.0f;
                }
                if (ti > 0 && ti <= static_cast<int>(uv.size())) {
                    mv.u = uv[ti - 1].u; mv.v = 1.0f - uv[ti - 1].v;
                }
                face.push_back(mv);
            }
            // Fan-triangulate polygons (cap at 48,000 verts to match loadOBM safety limit)
            for (size_t i = 1; i + 1 < face.size() && out.vertices.size() + 3 <= 48000; ++i) {
                out.vertices.push_back(face[0]);
                out.vertices.push_back(face[i]);
                out.vertices.push_back(face[i + 1]);
            }
        }
    }
    std::fclose(f);
    if (!out.vertices.empty()) {
        normalizeMeshToGroundUnit(out);
        out.vertexCount = static_cast<uint32_t>(out.vertices.size());
        out.loaded = true;
    }
    return out.loaded;
}

bool AssetLoader::loadOBT(const char* path, TextureData& out) {
    out = TextureData{};
    FILE* f = std::fopen(path, "rb");
    if (!f) return false;

    char magic[4] = {};
    uint16_t w = 0, h = 0;
    if (std::fread(magic, 1, 4, f) != 4 || std::memcmp(magic, "OBT1", 4) != 0) {
        std::fclose(f);
        return false;
    }
    if (std::fread(&w, sizeof(w), 1, f) != 1 || std::fread(&h, sizeof(h), 1, f) != 1) {
        std::fclose(f);
        return false;
    }
    if (w == 0 || h == 0 || w > 512 || h > 512) {
        std::fclose(f);
        return false;
    }

    size_t byteCount = static_cast<size_t>(w) * static_cast<size_t>(h) * 4;
    out.width = w;
    out.height = h;
    out.rgba.resize(byteCount);
    size_t got = std::fread(out.rgba.data(), 1, byteCount, f);
    std::fclose(f);
    if (got != byteCount) {
        out.rgba.clear();
        return false;
    }

    out.loaded = true;
    return true;
}

} // namespace ob
