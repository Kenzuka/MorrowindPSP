#ifndef MWPSP_OPENMW_NIF_RESOURCE_BULLETSHAPE_HPP
#define MWPSP_OPENMW_NIF_RESOURCE_BULLETSHAPE_HPP

#include <BulletCollision/CollisionShapes/btTriangleMesh.h>

namespace Resource {

class TriangleMeshShape : public btCollisionShape {
public:
    TriangleMeshShape(btStridingMeshInterface *mesh_interface, bool)
        : m_meshInterface(mesh_interface)
    {
    }

    ~TriangleMeshShape() override
    {
        delete getTriangleInfoMap();
        delete m_meshInterface;
    }

    btTriangleInfoMap *getTriangleInfoMap() const { return m_triangleInfoMap; }
    btTriangleMesh *mesh() const { return static_cast<btTriangleMesh *>(m_meshInterface); }

private:
    btStridingMeshInterface *m_meshInterface{};
    btTriangleInfoMap *m_triangleInfoMap{};
};

}

#endif
