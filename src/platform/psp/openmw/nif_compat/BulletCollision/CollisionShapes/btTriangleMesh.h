#ifndef MWPSP_OPENMW_BT_TRIANGLE_MESH_H
#define MWPSP_OPENMW_BT_TRIANGLE_MESH_H

#include <vector>

class btVector3 {
public:
    btVector3() = default;
    btVector3(float x, float y, float z) : mValues{x, y, z} {}
    float x() const { return mValues[0]; }
    float y() const { return mValues[1]; }
    float z() const { return mValues[2]; }
private:
    float mValues[3]{};
};

class btCollisionShape {
public:
    virtual ~btCollisionShape() = default;
};

class btStridingMeshInterface {
public:
    virtual ~btStridingMeshInterface() = default;
};

class btTriangleInfoMap {
public:
    virtual ~btTriangleInfoMap() = default;
};

class btTriangleMesh : public btStridingMeshInterface {
public:
    void preallocateVertices(int count)
    {
        if (count > 0) mVertices.reserve(static_cast<std::size_t>(count));
    }
    void preallocateIndices(int count)
    {
        if (count > 0) mIndices.reserve(static_cast<std::size_t>(count));
    }
    int findOrAddVertex(const btVector3 &vertex, bool)
    {
        mVertices.push_back(vertex);
        return static_cast<int>(mVertices.size() - 1);
    }
    void addTriangleIndices(unsigned short a, unsigned short b, unsigned short c)
    {
        mIndices.push_back(a);
        mIndices.push_back(b);
        mIndices.push_back(c);
    }
    int getNumTriangles() const { return static_cast<int>(mIndices.size() / 3); }
    const std::vector<btVector3> &vertices() const { return mVertices; }
    const std::vector<unsigned short> &indices() const { return mIndices; }

private:
    std::vector<btVector3> mVertices;
    std::vector<unsigned short> mIndices;
};

#endif
