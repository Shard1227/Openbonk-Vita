#include <cassert>
#include <cstdio>
#include "../src/AssetLoader.h"

int main(int argc, char** argv) {
    assert(argc >= 2);
    ob::MeshData mesh;
    bool ok = ob::AssetLoader::loadOBM(argv[1], mesh);
    assert(ok && mesh.loaded);
    assert(mesh.vertices.size() >= 3);
    std::printf("PASS: Loaded %zu vertices from %s\n", mesh.vertices.size(), argv[1]);
    return 0;
}
