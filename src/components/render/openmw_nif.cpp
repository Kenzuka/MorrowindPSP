#include "components/render/openmw_nif.h"

#include <components/nif/data.hpp>
#include <components/nif/controller.hpp>
#include <components/nif/extra.hpp>
#include <components/nif/niffile.hpp>
#include <components/nif/node.hpp>
#include <components/nif/nifstream.hpp>
#include <components/nif/property.hpp>
#include <components/nif/texture.hpp>
#include <components/toutf8/toutf8.hpp>

#include <algorithm>
#include <array>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <memory>
#include <new>
#include <string>
#include <vector>

namespace {

constexpr std::uint64_t MAX_NIF_FILE_BYTES = 4u * 1024u * 1024u;
constexpr std::uint32_t MAX_NIF_RECORDS = 32768u;
constexpr std::size_t MAX_NIF_NODE_DEPTH = 256;
constexpr std::size_t MAX_NIF_TRAVERSAL_VISITS = 65536;
constexpr std::size_t MAX_NIF_MESH_INSTANCES = 8192;

using nif_matrix = std::array<float, 16>;

struct nif_render_properties {
    const Nif::NiAlphaProperty *alpha = nullptr;
    const Nif::NiMaterialProperty *material = nullptr;
    const Nif::NiVertexColorProperty *vertex_color = nullptr;
    const Nif::NiTexturingProperty *texturing = nullptr;
    uint8_t depth_flags = 0;
    uint8_t face_mode = MW_OPENMW_NIF_FACE_UNSPECIFIED;
};

struct nif_mesh_entry {
    const Nif::NiGeometry *geometry;
    nif_matrix node_transform;
    nif_render_properties properties;
    std::array<mw_openmw_nif_lod_range, MW_OPENMW_NIF_LOD_LIMIT> lod_ranges{};
    uint8_t lod_count = 0;
};

struct nif_collision_entry {
    const Nif::NiGeometry *geometry;
    nif_matrix node_transform;
};

struct openmw_nif_model {
    std::string source_path;
    VFS::Path::Normalized normalized_path;
    Nif::NIFFile nif;
    ToUTF8::StatelessUtf8Encoder encoder;
    Nif::Reader reader;
    std::vector<nif_mesh_entry> meshes;
    std::vector<nif_collision_entry> collision_meshes;
    bool collision_has_unsupported_skinning = false;
    bool collision_extraction_limited = false;

    openmw_nif_model(const char *path, ToUTF8::FromType encoding)
        : source_path(path)
        , normalized_path(VFS::Path::Normalized(path))
        , nif(VFS::Path::NormalizedView(normalized_path))
        , encoder(encoding)
        , reader(nif, &encoder)
    {
    }
};

bool read_u32_le(std::istream &stream, std::uint32_t &value)
{
    unsigned char bytes[4];
    if (!stream.read(reinterpret_cast<char *>(bytes), sizeof(bytes))) return false;
    value = static_cast<std::uint32_t>(bytes[0])
        | (static_cast<std::uint32_t>(bytes[1]) << 8)
        | (static_cast<std::uint32_t>(bytes[2]) << 16)
        | (static_cast<std::uint32_t>(bytes[3]) << 24);
    return true;
}

mw_openmw_nif_result check_nif_bounds(const char *path)
{
    std::ifstream stream(path, std::ios::binary);
    std::string header;
    std::uint32_t version;
    std::uint32_t user_version = 0;
    std::uint32_t record_count;
    std::uint64_t file_size;
    const std::uint32_t version_20_0_0_4 = (20u << 24) | (0u << 16)
        | (0u << 8) | 4u;
    const std::uint32_t version_10_0_1_8 = (10u << 24) | (0u << 16)
        | (1u << 8) | 8u;

    if (!stream) return MW_OPENMW_NIF_IO_ERROR;
    stream.seekg(0, std::ios::end);
    const std::streamoff length = stream.tellg();
    if (length <= 0) return MW_OPENMW_NIF_BAD_FORMAT;
    if (static_cast<std::uint64_t>(length) > MAX_NIF_FILE_BYTES)
        return MW_OPENMW_NIF_LIMIT;
    file_size = static_cast<std::uint64_t>(length);
    stream.seekg(0, std::ios::beg);
    if (!std::getline(stream, header) || header.size() > 128
        || !(header.starts_with("NetImmerse File Format")
             || header.starts_with("Gamebryo File Format"))
        || !read_u32_le(stream, version))
        return MW_OPENMW_NIF_BAD_FORMAT;

    if (version >= version_20_0_0_4) {
        char endianness;
        if (!stream.get(endianness) || endianness != 1)
            return MW_OPENMW_NIF_BAD_FORMAT;
    }
    if (version >= version_10_0_1_8 && !read_u32_le(stream, user_version))
        return MW_OPENMW_NIF_BAD_FORMAT;
    if (!read_u32_le(stream, record_count) || record_count == 0)
        return MW_OPENMW_NIF_BAD_FORMAT;
    if (record_count > MAX_NIF_RECORDS) return MW_OPENMW_NIF_LIMIT;

    /* A record count cannot exceed the minimum per-record framing in this file. */
    return static_cast<std::uint64_t>(record_count) <= file_size / 4u
        ? MW_OPENMW_NIF_OK : MW_OPENMW_NIF_BAD_FORMAT;
}

const Nif::NiGeometryData *geometry_data(const Nif::NiGeometry &mesh)
{
    if (mesh.mData.empty()) return nullptr;
    return mesh.mData.getPtr();
}

uint32_t mesh_triangle_count(const Nif::NiGeometry &mesh)
{
    const Nif::NiGeometryData *base = geometry_data(mesh);
    if (base == nullptr) return 0;
    if (base->mRecordType == Nif::RC_NiTriShapeData) {
        const auto *data = static_cast<const Nif::NiTriShapeData *>(base);
        return static_cast<uint32_t>(data->mTriangles.size() / 3);
    }
    if (base->mRecordType == Nif::RC_NiTriStripsData) {
        const auto *data = static_cast<const Nif::NiTriStripsData *>(base);
        uint32_t count = 0;
        for (const auto &strip : data->mStrips) {
            for (size_t i = 0; i + 2 < strip.size(); ++i)
                if (strip[i] != strip[i + 1] && strip[i + 1] != strip[i + 2]
                    && strip[i] != strip[i + 2])
                    ++count;
        }
        return count;
    }
    return 0;
}

nif_matrix identity_matrix()
{
    nif_matrix matrix{};
    matrix[0] = matrix[5] = matrix[10] = matrix[15] = 1.0f;
    return matrix;
}

nif_matrix multiply_matrix(const nif_matrix &left, const nif_matrix &right)
{
    nif_matrix result{};
    for (unsigned int row = 0; row < 4; ++row)
        for (unsigned int column = 0; column < 4; ++column)
            for (unsigned int inner = 0; inner < 4; ++inner)
                result[row * 4 + column] += left[row * 4 + inner]
                    * right[inner * 4 + column];
    return result;
}

nif_matrix to_matrix(const Nif::NiTransform &transform)
{
    const osg::Matrixf source = transform.toMatrix();
    nif_matrix result{};
    for (unsigned int row = 0; row < 4; ++row)
        for (unsigned int column = 0; column < 4; ++column)
            result[row * 4 + column] = source(static_cast<int>(row),
                                               static_cast<int>(column));
    return result;
}

bool collect_scene_node(const Nif::NiAVObject &object,
                        const nif_matrix &parent_transform,
                        nif_render_properties properties,
                        std::vector<const Nif::NiAVObject *> &recursion_stack,
                        std::size_t &traversal_visits,
                        bool &has_unsupported_lod,
                        bool &has_unsupported_animation,
                        bool &has_unsupported_skinning,
                        std::vector<nif_mesh_entry> &meshes,
                        std::array<mw_openmw_nif_lod_range,
                                   MW_OPENMW_NIF_LOD_LIMIT> lod_ranges = {},
                        uint8_t lod_count = 0)
{
    if (++traversal_visits > MAX_NIF_TRAVERSAL_VISITS
        || recursion_stack.size() >= MAX_NIF_NODE_DEPTH
        || std::find(recursion_stack.begin(), recursion_stack.end(), &object)
            != recursion_stack.end())
        return false;
    if (object.isHidden()) return true;
    if (object.mRecordType == Nif::RC_NiCollisionSwitch
        && !object.collisionActive())
        return true;

    std::size_t controller_count = 0;
    for (Nif::NiTimeControllerPtr controller = object.mController;
         !controller.empty(); controller = controller->mNext) {
        if (++controller_count > MAX_NIF_RECORDS) {
            has_unsupported_animation = true;
            return false;
        }
        if (controller->isActive()) {
            has_unsupported_animation = true;
            return false;
        }
    }

    const nif_matrix transform = multiply_matrix(
        to_matrix(object.mTransform), parent_transform);
    for (const auto& property : object.mProperties) {
        if (property.empty()) continue;
        switch (property->mRecordType) {
        case Nif::RC_NiZBufferProperty: {
            const auto* depth = static_cast<const Nif::NiZBufferProperty*>(property.getPtr());
            properties.depth_flags = 4u | (depth->mFlags & 3u);
            break;
        }
        case Nif::RC_NiStencilProperty: {
            using DrawMode = Nif::NiStencilProperty::DrawMode;
            const auto* stencil = static_cast<const Nif::NiStencilProperty*>(property.getPtr());
            switch (stencil->mDrawMode) {
            case DrawMode::Both: properties.face_mode = MW_OPENMW_NIF_FACE_BOTH; break;
            case DrawMode::Clockwise: properties.face_mode = MW_OPENMW_NIF_FACE_CW; break;
            default: properties.face_mode = MW_OPENMW_NIF_FACE_CCW; break;
            }
            break;
        }
        case Nif::RC_NiMaterialProperty:
            properties.material = static_cast<const Nif::NiMaterialProperty*>(property.getPtr());
            break;
        case Nif::RC_NiVertexColorProperty:
            properties.vertex_color = static_cast<const Nif::NiVertexColorProperty*>(property.getPtr());
            break;
        case Nif::RC_NiAlphaProperty:
            properties.alpha = static_cast<const Nif::NiAlphaProperty*>(property.getPtr());
            break;
        case Nif::RC_NiTexturingProperty:
            properties.texturing = static_cast<const Nif::NiTexturingProperty*>(property.getPtr());
            break;
        default: break;
        }
    }
    if (const auto *geometry = dynamic_cast<const Nif::NiGeometry *>(&object)) {
        if (!geometry->mSkin.empty()) {
            has_unsupported_skinning = true;
            return false;
        }
        if (geometry_data(*geometry) != nullptr
            && mesh_triangle_count(*geometry) != 0) {
            if (meshes.size() >= MAX_NIF_MESH_INSTANCES) return false;
            auto drawable = properties;
            if (!geometry->mAlphaProperty.empty())
                drawable.alpha = geometry->mAlphaProperty.getPtr();
            meshes.push_back({geometry, transform, drawable, lod_ranges, lod_count});
        }
    }

    const auto *node = dynamic_cast<const Nif::NiNode *>(&object);
    if (node == nullptr) return true;
    recursion_stack.push_back(&object);

    const std::size_t child_count = node->mChildren.size();
    if (node->mRecordType == Nif::RC_NiLODNode) {
        const auto *lod_node = static_cast<const Nif::NiLODNode *>(node);
        if (lod_count >= MW_OPENMW_NIF_LOD_LIMIT) {
            has_unsupported_lod = true;
            recursion_stack.pop_back();
            return false;
        }
        const float local_center[3] = {
            lod_node->mLODCenter.x(), lod_node->mLODCenter.y(),
            lod_node->mLODCenter.z()
        };
        mw_openmw_nif_lod_range lod_range{};
        lod_range.center[0] = local_center[0] * transform[0]
            + local_center[1] * transform[4] + local_center[2] * transform[8]
            + transform[12];
        lod_range.center[1] = local_center[0] * transform[1]
            + local_center[1] * transform[5] + local_center[2] * transform[9]
            + transform[13];
        lod_range.center[2] = local_center[0] * transform[2]
            + local_center[1] * transform[6] + local_center[2] * transform[10]
            + transform[14];
        for (std::size_t i = 0; i < child_count; ++i) {
            if (node->mChildren[i].empty()) continue;
            float minimum_distance = 0.0f;
            float maximum_distance = 0.0f;
            if (i < lod_node->mLODLevels.size()) {
                minimum_distance = lod_node->mLODLevels[i].mMinRange;
                maximum_distance = lod_node->mLODLevels[i].mMaxRange;
            } else if (!lod_node->mLODLevels.empty()) {
                minimum_distance = maximum_distance
                    = lod_node->mLODLevels.back().mMaxRange;
            }
            auto child_lods = lod_ranges;
            child_lods[lod_count] = lod_range;
            child_lods[lod_count].minimum_distance = minimum_distance;
            child_lods[lod_count].maximum_distance = maximum_distance;
            if (!collect_scene_node(*node->mChildren[i].getPtr(), transform,
                                    properties, recursion_stack,
                                    traversal_visits, has_unsupported_lod,
                                    has_unsupported_animation,
                                    has_unsupported_skinning,
                                    meshes, child_lods,
                                    static_cast<uint8_t>(lod_count + 1))) {
                recursion_stack.pop_back();
                return false;
            }
        }
        recursion_stack.pop_back();
        return true;
    }

    std::size_t first_child = 0;
    std::size_t end_child = child_count;
    if (node->mRecordType == Nif::RC_NiSwitchNode
        || node->mRecordType == Nif::RC_NiFltAnimationNode) {
        const auto *switch_node = static_cast<const Nif::NiSwitchNode *>(node);
        if (static_cast<std::size_t>(switch_node->mInitialIndex) >= child_count) {
            end_child = 0;
        } else {
            first_child = static_cast<std::size_t>(switch_node->mInitialIndex);
            end_child = first_child + 1;
        }
    }

    for (std::size_t i = first_child; i < end_child; ++i) {
        if (node->mChildren[i].empty()) continue;
        if (!collect_scene_node(*node->mChildren[i].getPtr(), transform, properties,
                                recursion_stack, traversal_visits,
                                has_unsupported_lod, has_unsupported_animation,
                                has_unsupported_skinning, meshes, lod_ranges,
                                lod_count)) {
            recursion_stack.pop_back();
            return false;
        }
    }
    recursion_stack.pop_back();
    return true;
}

bool begins_with_case_insensitive(const std::string &value,
                                  const char *prefix)
{
    std::size_t i = 0;
    for (; prefix[i] != '\0'; ++i) {
        if (i >= value.size()) return false;
        char left = value[i];
        char right = prefix[i];
        if (left >= 'A' && left <= 'Z') left = static_cast<char>(left + 32);
        if (right >= 'A' && right <= 'Z') right = static_cast<char>(right + 32);
        if (left != right) return false;
    }
    return true;
}

bool parent_transform_to_root(const Nif::NiAVObject &object,
                              nif_matrix &transform)
{
    std::vector<const Nif::NiAVObject *> parents;
    const Nif::NiAVObject *current = object.mParents.empty()
        ? nullptr : object.mParents.front();
    while (current != nullptr) {
        if (parents.size() >= MAX_NIF_NODE_DEPTH
            || std::find(parents.begin(), parents.end(), current)
                != parents.end()) return false;
        parents.push_back(current);
        current = current->mParents.empty() ? nullptr
            : current->mParents.front();
    }
    transform = identity_matrix();
    for (auto it = parents.rbegin(); it != parents.rend(); ++it)
        transform = multiply_matrix(to_matrix((*it)->mTransform), transform);
    return true;
}

bool collect_collision_node(
    openmw_nif_model &model, const Nif::NiAVObject &object,
    const nif_matrix &parent_transform,
    std::vector<const Nif::NiAVObject *> &recursion_stack,
    std::size_t &traversal_visits, bool skip_editor_markers,
    bool skip_tri_editor_markers,
    std::vector<nif_collision_entry> &collision_meshes)
{
    if (++traversal_visits > MAX_NIF_TRAVERSAL_VISITS
        || recursion_stack.size() >= MAX_NIF_NODE_DEPTH
        || std::find(recursion_stack.begin(), recursion_stack.end(), &object)
            != recursion_stack.end()) return false;
    if (object.mRecordType == Nif::RC_NiCollisionSwitch
        && !object.collisionActive()) return true;
    if (object.mRecordType == Nif::RC_AvoidNode) return true;

    const nif_matrix transform = multiply_matrix(
        to_matrix(object.mTransform), parent_transform);
    if (const auto *geometry = dynamic_cast<const Nif::NiGeometry *>(&object)) {
        if (!geometry->mSkin.empty()) {
            model.collision_has_unsupported_skinning = true;
        } else if (geometry_data(*geometry) != nullptr
                   && mesh_triangle_count(*geometry) != 0
                   && geometry->mRecordType != Nif::RC_NiLines
                   && (geometry->mRecordType == Nif::RC_NiTriShape
                       || geometry->mRecordType == Nif::RC_NiTriStrips)
                   && !(skip_editor_markers
                        && begins_with_case_insensitive(geometry->mName,
                            "EditorMarker"))
                   && !(skip_tri_editor_markers
                        && begins_with_case_insensitive(geometry->mName,
                            "Tri EditorMarker"))) {
            if (collision_meshes.size() >= MAX_NIF_MESH_INSTANCES) return false;
            collision_meshes.push_back({geometry, transform});
        }
    }

    const auto *node = dynamic_cast<const Nif::NiNode *>(&object);
    if (node == nullptr) return true;
    recursion_stack.push_back(&object);
    std::size_t child_count = node->mChildren.size();
    if ((node->mRecordType == Nif::RC_NiSwitchNode
         || node->mRecordType == Nif::RC_NiFltAnimationNode)
        && child_count > 1) child_count = 1;
    for (std::size_t i = 0; i < child_count; ++i) {
        if (node->mChildren[i].empty()) continue;
        if (!collect_collision_node(model, *node->mChildren[i].getPtr(), transform,
                recursion_stack, traversal_visits, skip_editor_markers,
                skip_tri_editor_markers,
                collision_meshes)) {
            recursion_stack.pop_back();
            return false;
        }
    }
    recursion_stack.pop_back();
    return true;
}

bool collect_openmw_collision(openmw_nif_model &model)
{
    constexpr std::uint32_t gamebryo_version
        = Nif::NIFStream::generateVersion(10, 0, 1, 0);
    for (const Nif::Record *record : model.nif.mRoots) {
        const auto *root = dynamic_cast<const Nif::NiAVObject *>(record);
        if (root == nullptr) continue;
        bool no_collision = false;
        bool recursive_collision_node = false;
        bool has_tri_editor_markers = false;
        bool has_editor_markers = false;
        bool generate_collision = model.nif.mVersion < gamebryo_version;

        for (const auto &extra : root->getExtraList()) {
            if (extra.empty()) continue;
            if (model.nif.mVersion >= gamebryo_version
                && extra->mRecordType == Nif::RC_BSXFlags) {
                const auto *flags = static_cast<const Nif::NiIntegerExtraData *>(
                    extra.getPtr());
                generate_collision = (flags->mData & 2u) != 0;
                has_editor_markers = (flags->mData & 32u) != 0;
            } else if (extra->mRecordType == Nif::RC_NiStringExtraData) {
                const auto *text = static_cast<const Nif::NiStringExtraData *>(
                    extra.getPtr());
                if (begins_with_case_insensitive(text->mData, "NC"))
                    no_collision = true;
                else if (text->mData == "MRK") has_tri_editor_markers = true;
                else if (text->mData == "RCN") recursive_collision_node = true;
            }
        }
        if (no_collision || !generate_collision) continue;

        const Nif::NiNode *collision_root = nullptr;
        if (const auto *node = dynamic_cast<const Nif::NiNode *>(root))
            collision_root = node->findRootCollisionNode(recursive_collision_node);
        const Nif::NiAVObject *collision_source = root;
        if (collision_root != nullptr) {
            if (collision_root->mChildren.empty()) continue;
            collision_source = collision_root;
        }
        nif_matrix parent_transform = identity_matrix();
        if (collision_source != root
            && !parent_transform_to_root(*collision_source, parent_transform))
            return false;
        std::vector<const Nif::NiAVObject *> recursion_stack;
        std::size_t traversal_visits = 0;
        if (!collect_collision_node(model, *collision_source, parent_transform,
                recursion_stack, traversal_visits,
                has_editor_markers, has_tri_editor_markers,
                model.collision_meshes)) return false;
    }
    return true;
}

void copy_text(char *destination, size_t capacity, const std::string &source)
{
    if (capacity == 0) return;
    std::snprintf(destination, capacity, "%s", source.c_str());
}

const Nif::NiTexturingProperty::Texture* base_texture(const nif_mesh_entry& entry)
{
    const auto* texturing = entry.properties.texturing;
    if (texturing == nullptr
        || texturing->mTextures.size() <= Nif::NiTexturingProperty::BaseTexture)
        return nullptr;
    const auto& texture = texturing->mTextures[Nif::NiTexturingProperty::BaseTexture];
    return texture.mEnabled ? &texture : nullptr;
}

size_t base_uv_set(const nif_mesh_entry& entry, const Nif::NiGeometryData& data)
{
    const auto* texture = base_texture(entry);
    // OpenMW falls back to set zero when the requested set is out of bounds.
    return texture != nullptr && texture->mUVSet < data.mUVList.size()
        ? texture->mUVSet : 0;
}

enum mw_openmw_nif_result fill_mesh_info(const nif_mesh_entry &entry,
                                         mw_openmw_nif_mesh_info *info)
{
    const Nif::NiGeometry &mesh = *entry.geometry;
    const Nif::NiGeometryData *data = geometry_data(mesh);
    if (info == nullptr || data == nullptr) return MW_OPENMW_NIF_BAD_ARGUMENT;
    std::memset(info, 0, sizeof(*info));
    copy_text(info->name, sizeof(info->name), mesh.mName);
    info->vertex_count = static_cast<uint32_t>(data->mVertices.size());
    info->triangle_count = mesh_triangle_count(mesh);
    info->normal_count = static_cast<uint32_t>(data->mNormals.size());
    info->uv_count = data->mUVList.empty()
        ? 0u : static_cast<uint32_t>(data->mUVList[base_uv_set(entry, *data)].size());
    info->depth_flags = entry.properties.depth_flags;
    info->face_mode = entry.properties.face_mode;
    const auto* material = entry.properties.material;
    info->material_diffuse[0] = material != nullptr ? material->mDiffuse.x() : 1.0f;
    info->material_diffuse[1] = material != nullptr ? material->mDiffuse.y() : 1.0f;
    info->material_diffuse[2] = material != nullptr ? material->mDiffuse.z() : 1.0f;
    info->material_alpha = material != nullptr ? material->mAlpha : 1.0f;
    const auto* vertex_color = entry.properties.vertex_color;
    using VertexMode = Nif::NiVertexColorProperty::VertexMode;
    using LightMode = Nif::NiVertexColorProperty::LightMode;
    if (vertex_color != nullptr) {
        switch (vertex_color->mVertexMode) {
        case VertexMode::VertMode_SrcEmissive:
            info->vertex_color_mode = MW_OPENMW_NIF_VERTEX_COLOR_EMISSION;
            break;
        case VertexMode::VertMode_SrcAmbDif:
            info->vertex_color_mode = vertex_color->mLightingMode == LightMode::LightMode_Emissive
                ? MW_OPENMW_NIF_VERTEX_COLOR_NONE
                : MW_OPENMW_NIF_VERTEX_COLOR_AMBIENT_DIFFUSE;
            break;
        case VertexMode::VertMode_SrcIgnore:
        default:
            info->vertex_color_mode = MW_OPENMW_NIF_VERTEX_COLOR_NONE;
            break;
        }
    }
    info->color_count = static_cast<uint32_t>(data->mColors.size());
    info->lod_count = entry.lod_count;
    std::copy_n(entry.lod_ranges.begin(), entry.lod_count,
                info->lod_ranges);
    std::copy(entry.node_transform.begin(), entry.node_transform.end(),
              info->node_transform);

    if (const auto* alpha = entry.properties.alpha) {
        info->alpha_flags = alpha->mFlags;
        info->alpha_threshold = alpha->mThreshold;
    }
    if (const auto* texture = base_texture(entry);
        texture != nullptr && !texture->mSourceTexture.empty()) {
        info->texture_wrap_s = texture->wrapS();
        info->texture_wrap_t = texture->wrapT();
        copy_text(info->texture_path, sizeof(info->texture_path),
                  texture->mSourceTexture->mFile);
    }
    return MW_OPENMW_NIF_OK;
}

bool ensure_buffer(void *buffer, size_t capacity, size_t required)
{
    return required == 0 || (buffer != nullptr && capacity >= required);
}

}

extern "C" enum mw_openmw_nif_result mw_openmw_nif_open_file(
    const char *path, enum mw_openmw_nif_encoding encoding,
    mw_openmw_nif_file *file)
{
    if (path == nullptr || path[0] == '\0' || file == nullptr)
        return MW_OPENMW_NIF_BAD_ARGUMENT;
    file->implementation = nullptr;
    const mw_openmw_nif_result bounds_result = check_nif_bounds(path);
    if (bounds_result != MW_OPENMW_NIF_OK) return bounds_result;
    ToUTF8::FromType code_page;
    switch (encoding) {
        case MW_OPENMW_NIF_ENCODING_1250: code_page = ToUTF8::WINDOWS_1250; break;
        case MW_OPENMW_NIF_ENCODING_1251: code_page = ToUTF8::WINDOWS_1251; break;
        case MW_OPENMW_NIF_ENCODING_1252: code_page = ToUTF8::WINDOWS_1252; break;
        default: return MW_OPENMW_NIF_BAD_ARGUMENT;
    }
    try {
        auto model = std::make_unique<openmw_nif_model>(path, code_page);
        auto stream = std::make_unique<std::ifstream>(path, std::ios::binary);
        if (!*stream) return MW_OPENMW_NIF_IO_ERROR;
        model->reader.parse(std::move(stream));
        std::vector<const Nif::NiAVObject *> recursion_stack;
        std::size_t traversal_visits = 0;
        bool has_unsupported_lod = false;
        bool has_unsupported_animation = false;
        bool has_unsupported_skinning = false;
        for (const Nif::Record *root : model->nif.mRoots) {
            const auto *object = dynamic_cast<const Nif::NiAVObject *>(root);
            if (object == nullptr) continue;
            if (!collect_scene_node(*object, identity_matrix(), {}, recursion_stack,
                                    traversal_visits, has_unsupported_lod,
                                    has_unsupported_animation,
                                    has_unsupported_skinning,
                                    model->meshes))
                return (has_unsupported_lod || has_unsupported_animation
                        || has_unsupported_skinning)
                    ? MW_OPENMW_NIF_UNSUPPORTED : MW_OPENMW_NIF_LIMIT;
        }
        if (!collect_openmw_collision(*model)) {
            model->collision_meshes.clear();
            model->collision_extraction_limited = true;
        }
        file->implementation = model.release();
        return MW_OPENMW_NIF_OK;
    } catch (const std::bad_alloc &) {
        return MW_OPENMW_NIF_LIMIT;
    } catch (const std::exception &) {
        return MW_OPENMW_NIF_BAD_FORMAT;
    }
}

extern "C" void mw_openmw_nif_close_file(mw_openmw_nif_file *file)
{
    if (file == nullptr) return;
    delete static_cast<openmw_nif_model *>(file->implementation);
    file->implementation = nullptr;
}

extern "C" uint32_t mw_openmw_nif_mesh_count(const mw_openmw_nif_file *file)
{
    if (file == nullptr || file->implementation == nullptr) return 0;
    const auto *model = static_cast<const openmw_nif_model *>(file->implementation);
    return static_cast<uint32_t>(model->meshes.size());
}

extern "C" enum mw_openmw_nif_result mw_openmw_nif_get_mesh_info(
    const mw_openmw_nif_file *file, uint32_t mesh_index,
    mw_openmw_nif_mesh_info *info)
{
    if (file == nullptr || file->implementation == nullptr || info == nullptr)
        return MW_OPENMW_NIF_BAD_ARGUMENT;
    const auto *model = static_cast<const openmw_nif_model *>(file->implementation);
    if (mesh_index >= model->meshes.size()) return MW_OPENMW_NIF_BAD_ARGUMENT;
    return fill_mesh_info(model->meshes[mesh_index], info);
}

extern "C" enum mw_openmw_nif_result mw_openmw_nif_copy_mesh(
    const mw_openmw_nif_file *file, uint32_t mesh_index,
    float *positions, size_t position_capacity,
    float *normals, size_t normal_capacity,
    float *uvs, size_t uv_capacity,
    float *colors, size_t color_capacity,
    uint16_t *indices, size_t index_capacity)
{
    if (file == nullptr || file->implementation == nullptr)
        return MW_OPENMW_NIF_BAD_ARGUMENT;
    const auto *model = static_cast<const openmw_nif_model *>(file->implementation);
    if (mesh_index >= model->meshes.size()) return MW_OPENMW_NIF_BAD_ARGUMENT;
    const Nif::NiGeometry &mesh = *model->meshes[mesh_index].geometry;
    const Nif::NiGeometryData *base = geometry_data(mesh);
    if (base == nullptr) return MW_OPENMW_NIF_BAD_FORMAT;
    mw_openmw_nif_mesh_info info;
    if (fill_mesh_info(model->meshes[mesh_index], &info) != MW_OPENMW_NIF_OK)
        return MW_OPENMW_NIF_BAD_FORMAT;
    if (!ensure_buffer(positions, position_capacity,
                       static_cast<size_t>(info.vertex_count) * 3)
        || !ensure_buffer(normals, normal_capacity,
                          static_cast<size_t>(info.normal_count) * 3)
        || !ensure_buffer(uvs, uv_capacity, static_cast<size_t>(info.uv_count) * 2)
        || !ensure_buffer(colors, color_capacity,
                          static_cast<size_t>(info.color_count) * 4))
        return MW_OPENMW_NIF_BUFFER_TOO_SMALL;

    size_t index_count = 0;
    if (base->mRecordType == Nif::RC_NiTriShapeData)
        index_count = static_cast<const Nif::NiTriShapeData *>(base)->mTriangles.size();
    else if (base->mRecordType == Nif::RC_NiTriStripsData)
        index_count = static_cast<size_t>(info.triangle_count) * 3;
    if (!ensure_buffer(indices, index_capacity, index_count))
        return MW_OPENMW_NIF_BUFFER_TOO_SMALL;

    for (size_t i = 0; i < base->mVertices.size(); ++i) {
        positions[i * 3] = base->mVertices[i].x();
        positions[i * 3 + 1] = base->mVertices[i].y();
        positions[i * 3 + 2] = base->mVertices[i].z();
    }
    for (size_t i = 0; i < base->mNormals.size(); ++i) {
        normals[i * 3] = base->mNormals[i].x();
        normals[i * 3 + 1] = base->mNormals[i].y();
        normals[i * 3 + 2] = base->mNormals[i].z();
    }
    if (!base->mUVList.empty()) {
        const auto& coordinates = base->mUVList[base_uv_set(model->meshes[mesh_index], *base)];
        for (size_t i = 0; i < coordinates.size(); ++i) {
            uvs[i * 2] = coordinates[i].x();
            uvs[i * 2 + 1] = coordinates[i].y();
        }
    }
    for (size_t i = 0; i < base->mColors.size(); ++i) {
        colors[i * 4] = base->mColors[i].x();
        colors[i * 4 + 1] = base->mColors[i].y();
        colors[i * 4 + 2] = base->mColors[i].z();
        colors[i * 4 + 3] = base->mColors[i].w();
    }
    if (base->mRecordType == Nif::RC_NiTriShapeData) {
        const auto *data = static_cast<const Nif::NiTriShapeData *>(base);
        std::copy(data->mTriangles.begin(), data->mTriangles.end(), indices);
    } else if (base->mRecordType == Nif::RC_NiTriStripsData) {
        const auto *data = static_cast<const Nif::NiTriStripsData *>(base);
        size_t out = 0;
        for (const auto &strip : data->mStrips) {
            for (size_t i = 0; i + 2 < strip.size(); ++i) {
                uint16_t a = strip[i], b = strip[i + 1], c = strip[i + 2];
                if (a == b || b == c || a == c) continue;
                if (i & 1u) std::swap(a, b);
                indices[out++] = a;
                indices[out++] = b;
                indices[out++] = c;
            }
        }
    }
    return MW_OPENMW_NIF_OK;
}

extern "C" enum mw_openmw_nif_result mw_openmw_nif_get_collision_info(
    const mw_openmw_nif_file *file, mw_openmw_nif_collision_info *info)
{
    if (file == nullptr || file->implementation == nullptr || info == nullptr)
        return MW_OPENMW_NIF_BAD_ARGUMENT;
    const auto *model = static_cast<const openmw_nif_model *>(file->implementation);
    if (model->collision_extraction_limited) return MW_OPENMW_NIF_LIMIT;
    if (model->collision_has_unsupported_skinning) return MW_OPENMW_NIF_UNSUPPORTED;
    uint64_t count = 0;
    for (const nif_collision_entry &entry : model->collision_meshes)
        count += mesh_triangle_count(*entry.geometry);
    if (count > UINT32_MAX) return MW_OPENMW_NIF_LIMIT;
    info->triangle_count = static_cast<uint32_t>(count);
    return MW_OPENMW_NIF_OK;
}

extern "C" enum mw_openmw_nif_result mw_openmw_nif_copy_collision_triangles(
    const mw_openmw_nif_file *file, float *triangle_positions,
    size_t position_capacity)
{
    mw_openmw_nif_collision_info info{};
    const enum mw_openmw_nif_result info_result
        = mw_openmw_nif_get_collision_info(file, &info);
    if (info_result != MW_OPENMW_NIF_OK) return info_result;
    if (info.triangle_count > SIZE_MAX / 9u
        || !ensure_buffer(triangle_positions, position_capacity,
            static_cast<size_t>(info.triangle_count) * 9u))
        return MW_OPENMW_NIF_BUFFER_TOO_SMALL;
    const auto *model = static_cast<const openmw_nif_model *>(file->implementation);
    size_t output = 0;
    const auto append_triangle = [&](const nif_collision_entry &entry,
                                     const Nif::NiGeometryData &data,
                                     uint16_t a, uint16_t b, uint16_t c) {
        if (a >= data.mVertices.size() || b >= data.mVertices.size()
            || c >= data.mVertices.size()) return false;
        for (const uint16_t index : {a, b, c}) {
            const osg::Vec3f &source = data.mVertices[index];
            const nif_matrix &matrix = entry.node_transform;
            triangle_positions[output++] = source.x() * matrix[0]
                + source.y() * matrix[4] + source.z() * matrix[8] + matrix[12];
            triangle_positions[output++] = source.x() * matrix[1]
                + source.y() * matrix[5] + source.z() * matrix[9] + matrix[13];
            triangle_positions[output++] = source.x() * matrix[2]
                + source.y() * matrix[6] + source.z() * matrix[10] + matrix[14];
        }
        return true;
    };
    for (const nif_collision_entry &entry : model->collision_meshes) {
        const Nif::NiGeometryData *base = geometry_data(*entry.geometry);
        if (base == nullptr) return MW_OPENMW_NIF_BAD_FORMAT;
        if (base->mRecordType == Nif::RC_NiTriShapeData) {
            const auto *data = static_cast<const Nif::NiTriShapeData *>(base);
            for (size_t i = 0; i + 2 < data->mTriangles.size(); i += 3)
                if (!append_triangle(entry, *base, data->mTriangles[i],
                        data->mTriangles[i + 1], data->mTriangles[i + 2]))
                    return MW_OPENMW_NIF_BAD_FORMAT;
        } else if (base->mRecordType == Nif::RC_NiTriStripsData) {
            const auto *data = static_cast<const Nif::NiTriStripsData *>(base);
            for (const auto &strip : data->mStrips) {
                for (size_t i = 2; i < strip.size(); ++i) {
                    uint16_t a = strip[i - 2];
                    uint16_t b = strip[i - 1];
                    uint16_t c = strip[i];
                    if (a == b || b == c || a == c) continue;
                    if (i & 1u) std::swap(b, c);
                    if (!append_triangle(entry, *base, a, b, c))
                        return MW_OPENMW_NIF_BAD_FORMAT;
                }
            }
        }
    }
    return output == static_cast<size_t>(info.triangle_count) * 9u
        ? MW_OPENMW_NIF_OK : MW_OPENMW_NIF_BAD_FORMAT;
}
