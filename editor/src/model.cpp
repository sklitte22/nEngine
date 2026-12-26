#include "scene_info.hpp"

nMesh* LoadMesh(const char* filepath)
{
    return NULL;
}

void Engine_DrawModel(nMesh* mesh)
{
    Mesh_Draw(mesh);
}

void Engine_UploadModel(nMesh* mesh)
{
    for (int i = 0; i < mesh->submesh_count; i++)
    {
        Platform_SubMesh_Init(&mesh->submeshes[i]);
    }
}