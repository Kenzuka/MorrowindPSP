#ifndef MWPSP_OPENMW_NIF_MISC_CONVERT_HPP
#define MWPSP_OPENMW_NIF_MISC_CONVERT_HPP

#include <cmath>
#include <cstdint>
#include <limits>

#include <osg/Vec3f>
#include <BulletCollision/CollisionShapes/btTriangleMesh.h>

namespace Misc::Convert {

inline btVector3 toBullet(const osg::Vec3f &value)
{
    return btVector3(value.x(), value.y(), value.z());
}

inline osg::Vec3f makeOsgVec3f(const float *value)
{
    return osg::Vec3f(value[0], value[1], value[2]);
}

inline float unpack_half(std::uint16_t value)
{
    const unsigned int exponent = (value >> 10) & 0x1fu;
    const unsigned int fraction = value & 0x3ffu;
    float result;
    if (exponent == 0x1fu) {
        result = fraction == 0 ? std::numeric_limits<float>::infinity()
                               : std::numeric_limits<float>::quiet_NaN();
    } else if (exponent == 0) {
        result = std::ldexp(static_cast<float>(fraction), -24);
    } else {
        result = std::ldexp(static_cast<float>(1024u + fraction),
                            static_cast<int>(exponent) - 25);
    }
    return (value & 0x8000u) != 0 ? -result : result;
}

inline osg::Vec3f makeOsgVec3f(const std::uint16_t *value)
{
    return osg::Vec3f(unpack_half(value[0]), unpack_half(value[1]),
                      unpack_half(value[2]));
}

}

#endif
