#include "components/esm3/reader.h"
#include "components/physics/pathgrid.h"

#include <components/esm3/esmreader.hpp>
#include <components/esm3/loadcell.hpp>
#include <components/esm3/loadland.hpp>
#include <components/esm3/loadltex.hpp>
#include <components/esm3/loadltex.hpp>
#include <components/esm3/cellref.hpp>
#include <components/esm3/loadpgrd.hpp>
#include <components/esm3/loadstat.hpp>
#include <components/esm3/loadacti.hpp>
#include <components/esm3/loaddoor.hpp>
#include <components/esm3/loadcont.hpp>
#include <components/esm3/loadligh.hpp>
#include <components/esm3/loadalch.hpp>
#include <components/esm3/loadappa.hpp>
#include <components/esm3/loadarmo.hpp>
#include <components/esm3/loadbook.hpp>
#include <components/esm3/loadclot.hpp>
#include <components/esm3/loadingr.hpp>
#include <components/esm3/loadlock.hpp>
#include <components/esm3/loadmisc.hpp>
#include <components/esm3/loadprob.hpp>
#include <components/esm3/loadrepa.hpp>
#include <components/esm3/loadweap.hpp>
#include <components/esm3/loadcrea.hpp>
#include <components/esm3/loadspel.hpp>
#include <components/esm3/loadench.hpp>
#include <components/esm3/loadmgef.hpp>
#include <components/esm3/loadskil.hpp>
#include <components/esm3/loadrace.hpp>
#include <components/esm3/loadbsgn.hpp>
#include <components/files/conversion.hpp>
#include <components/files/openfile.hpp>
#include <components/toutf8/toutf8.hpp>

#include <climits>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <istream>
#include <memory>
#include <stdexcept>
#include <streambuf>
#include <string>
#include <vector>

namespace
{
    constexpr std::size_t FILE_BUFFER_SIZE = 4096;
    char active_path[MW_ESM3_CONTENT_PATH_CAPACITY];

    ToUTF8::FromType openmw_encoding(uint32_t encoding)
    {
        switch (encoding) {
        case MW_ESM3_ENCODING_WIN1250: return ToUTF8::WINDOWS_1250;
        case MW_ESM3_ENCODING_WIN1251: return ToUTF8::WINDOWS_1251;
        case MW_ESM3_ENCODING_WIN1252: return ToUTF8::WINDOWS_1252;
        default: throw std::invalid_argument("unsupported ESM3 encoding");
        }
    }

    uint32_t read_u32_le(const unsigned char bytes[4])
    {
        return static_cast<uint32_t>(bytes[0])
            | (static_cast<uint32_t>(bytes[1]) << 8)
            | (static_cast<uint32_t>(bytes[2]) << 16)
            | (static_cast<uint32_t>(bytes[3]) << 24);
    }

    enum mw_esm3_result pathgrid_record_within_limits(const char *path,
        const mw_esm3_index_entry& entry)
    {
        constexpr uint32_t MAX_NODES = 16384;
        constexpr uint32_t MAX_LINKS = 131072;
        constexpr uint32_t RECORD_HEADER_SIZE = 16;
        FILE *file = std::fopen(path, "rb");
        if (file == nullptr)
            return MW_ESM3_IO_ERROR;
        enum mw_esm3_result status = MW_ESM3_BAD_FORMAT;
        unsigned long remaining = entry.data_size;
        uint32_t point_count = 0;
        uint32_t expected_links = 0;
        bool has_data = false;
        bool has_points = false;

        if (entry.record_offset > static_cast<uint32_t>(LONG_MAX)
            || entry.record_offset > UINT32_MAX - RECORD_HEADER_SIZE
            || std::fseek(file, static_cast<long>(entry.record_offset
                + RECORD_HEADER_SIZE), SEEK_SET) != 0)
            goto done;

        while (remaining != 0)
        {
            unsigned char header[8];
            uint32_t payload_size;
            char tag[5];
            if (remaining < sizeof(header)
                || std::fread(header, 1, sizeof(header), file) != sizeof(header))
                goto done;
            remaining -= sizeof(header);
            std::memcpy(tag, header, 4);
            tag[4] = '\0';
            payload_size = read_u32_le(header + 4);

            if (std::memcmp(tag, "XXXX", 4) == 0)
            {
                unsigned char extended[4];
                if (payload_size != sizeof(extended)
                    || remaining < sizeof(extended)
                    || std::fread(extended, 1, sizeof(extended), file)
                        != sizeof(extended))
                    goto done;
                remaining -= sizeof(extended);
                payload_size = read_u32_le(extended);
                if (remaining < sizeof(header)
                    || std::fread(header, 1, sizeof(header), file)
                        != sizeof(header))
                    goto done;
                remaining -= sizeof(header);
                std::memcpy(tag, header, 4);
                tag[4] = '\0';
            }
            if (payload_size > remaining)
                goto done;

            if (std::memcmp(tag, "DATA", 4) == 0)
            {
                unsigned char data[12];
                if (has_data || payload_size != sizeof(data)
                    || std::fread(data, 1, sizeof(data), file) != sizeof(data))
                    goto done;
                point_count = static_cast<uint32_t>(data[10])
                    | (static_cast<uint32_t>(data[11]) << 8);
                if (point_count > MAX_NODES)
                {
                    status = MW_ESM3_LIMIT;
                    goto done;
                }
                has_data = true;
                remaining -= sizeof(data);
                continue;
            }
            if (std::memcmp(tag, "PGRP", 4) == 0)
            {
                uint32_t point;
                if (!has_data || has_points
                    || payload_size != point_count * 16u)
                    goto done;
                for (point = 0; point < point_count; ++point)
                {
                    unsigned char value[16];
                    if (std::fread(value, 1, sizeof(value), file) != sizeof(value))
                        goto done;
                    expected_links += value[13];
                    if (expected_links > MAX_LINKS)
                    {
                        status = MW_ESM3_LIMIT;
                        goto done;
                    }
                }
                has_points = true;
                remaining -= payload_size;
                continue;
            }
            if (std::memcmp(tag, "PGRC", 4) == 0
                && (payload_size % 4u != 0
                    || payload_size / 4u != expected_links))
                goto done;

            if (std::fseek(file, static_cast<long>(payload_size), SEEK_CUR) != 0)
                goto done;
            remaining -= payload_size;
        }
        if (has_data)
            status = MW_ESM3_OK;
    done:
        std::fclose(file);
        return status;
    }

    class psp_file_streambuf : public std::streambuf
    {
    public:
        explicit psp_file_streambuf(const char *path) : mFile(std::fopen(path, "rb"))
        {
            setg(mBuffer, mBuffer, mBuffer);
        }

        ~psp_file_streambuf() override
        {
            if (mFile != nullptr)
                std::fclose(mFile);
        }

        bool is_open() const { return mFile != nullptr; }

    protected:
        int_type underflow() override
        {
            if (gptr() < egptr())
                return traits_type::to_int_type(*gptr());
            if (mFile == nullptr)
                return traits_type::eof();

            const std::size_t bytes = std::fread(mBuffer, 1, FILE_BUFFER_SIZE, mFile);
            if (bytes == 0)
                return traits_type::eof();
            setg(mBuffer, mBuffer, mBuffer + bytes);
            return traits_type::to_int_type(*gptr());
        }

        pos_type seekoff(off_type offset, std::ios_base::seekdir direction,
                         std::ios_base::openmode mode) override
        {
            int origin;
            long adjusted_offset = static_cast<long>(offset);
            if (mFile == nullptr || (mode & std::ios_base::out) != 0)
                return pos_type(off_type(-1));

            if (direction == std::ios_base::beg)
                origin = SEEK_SET;
            else if (direction == std::ios_base::cur)
                origin = SEEK_CUR;
            else if (direction == std::ios_base::end)
                origin = SEEK_END;
            else
                return pos_type(off_type(-1));

            if (direction == std::ios_base::cur && gptr() != nullptr)
                adjusted_offset -= static_cast<long>(egptr() - gptr());
            if (std::fseek(mFile, adjusted_offset, origin) != 0)
                return pos_type(off_type(-1));

            setg(mBuffer, mBuffer, mBuffer);
            const long position = std::ftell(mFile);
            return position < 0 ? pos_type(off_type(-1)) : pos_type(position);
        }

        pos_type seekpos(pos_type position, std::ios_base::openmode mode) override
        {
            return seekoff(static_cast<off_type>(position), std::ios_base::beg, mode);
        }

    private:
        FILE *mFile;
        char mBuffer[FILE_BUFFER_SIZE];
    };

    class psp_file_istream : public std::istream
    {
    public:
        explicit psp_file_istream(const char *path)
            : std::istream(nullptr), mBuffer(path)
        {
            rdbuf(&mBuffer);
            if (!mBuffer.is_open())
                setstate(std::ios_base::badbit);
        }

        bool is_open() const { return mBuffer.is_open(); }

    private:
        psp_file_streambuf mBuffer;
    };

    struct openmw_cell_ref_state
    {
        explicit openmw_cell_ref_state(uint32_t encoding)
            : encoder(openmw_encoding(encoding)) {}

        ToUTF8::Utf8Encoder encoder;
        ESM::ESMReader reader;
        uint32_t source_content_file_index{};
    };

    bool copy_legacy_string(ToUTF8::Utf8Encoder& encoder,
                            const std::string& value, char *destination,
                            size_t capacity)
    {
        const std::string_view legacy = encoder.getLegacyEnc(value);
        if (legacy.size() >= capacity)
            return false;
        std::memcpy(destination, legacy.data(), legacy.size());
        destination[legacy.size()] = '\0';
        return true;
    }

    bool position_at_cell(const char *path, const mw_esm3_index_entry *entry,
                          ESM::ESMReader& reader)
    {
        auto stream = std::make_unique<psp_file_istream>(path);
        if (!stream->is_open())
            return false;

        reader.open(std::move(stream), std::filesystem::path{});
        if (entry->record_offset >= reader.getFileSize())
            return false;
        ESM::ESM_Context context = reader.getContext();
        context.filePos = entry->record_offset;
        context.leftFile = reader.getFileSize() - entry->record_offset;
        context.leftRec = 0;
        context.leftSub = 0;
        context.subCached = false;
        context.recName.clear();
        context.subName.clear();
        reader.restoreContext(context);
        return reader.getRecName() == "CELL";
    }

    bool position_at_indexed_record(const mw_esm3_index_entry *entry,
                                    ESM::ESMReader& reader)
    {
        if (entry->record_offset >= reader.getFileSize()) return false;
        ESM::ESM_Context context = reader.getContext();
        context.filePos = entry->record_offset;
        context.leftFile = reader.getFileSize() - entry->record_offset;
        context.leftRec = 0;
        context.leftSub = 0;
        context.subCached = false;
        context.recName.clear();
        context.subName.clear();
        reader.restoreContext(context);
        return reader.getRecName() == std::string_view(entry->tag, 4);
    }

    bool ascii_id_equal(const char *left, const char *right)
    {
        if (left == nullptr || right == nullptr) return false;
        while (*left != '\0' && *right != '\0') {
            unsigned char a = static_cast<unsigned char>(*left++);
            unsigned char b = static_cast<unsigned char>(*right++);
            if (a >= 'A' && a <= 'Z') a += 'a' - 'A';
            if (b >= 'A' && b <= 'Z') b += 'a' - 'A';
            if (a != b) return false;
        }
        return *left == *right;
    }

    void copy_spell_list(const ESM::SpellList& spells,
                         ToUTF8::Utf8Encoder& encoder,
                         char powers[][MW_ESM3_MAGIC_ID_CAPACITY],
                         uint32_t *count)
    {
        *count = 0;
        for (const ESM::RefId& id : spells.mList) {
            if (*count >= MW_ESM3_MAGIC_POWER_CAPACITY)
                break;
            if (!copy_legacy_string(encoder, id.toString(),
                    powers[*count], MW_ESM3_MAGIC_ID_CAPACITY))
                continue;
            ++*count;
        }
    }

    void copy_effect_list(const ESM::EffectList& effects,
                          ToUTF8::Utf8Encoder& encoder,
                          mw_esm3_effect_record *output, uint32_t *count)
    {
        *count = 0;
        for (const auto& indexed : effects.mList) {
            if (*count >= MW_ESM3_MAGIC_EFFECT_CAPACITY)
                break;
            mw_esm3_effect_record& destination = output[(*count)++];
            std::memset(&destination, 0, sizeof(destination));
            destination.effect_index =
                ESM::MagicEffect::refIdToIndex(indexed.mData.mEffectID);
            destination.range = indexed.mData.mRange;
            destination.area = indexed.mData.mArea;
            destination.duration = indexed.mData.mDuration;
            destination.magnitude_min = indexed.mData.mMagnMin;
            destination.magnitude_max = indexed.mData.mMagnMax;
            copy_legacy_string(encoder, indexed.mData.mEffectID.toString(),
                destination.effect_id, sizeof(destination.effect_id));
            copy_legacy_string(encoder, indexed.mData.mSkill.toString(),
                destination.skill_id, sizeof(destination.skill_id));
            copy_legacy_string(encoder, indexed.mData.mAttribute.toString(),
                destination.attribute_id, sizeof(destination.attribute_id));
        }
    }
}

namespace Files
{
    /* OpenMW's diagnostic formatter requests a Unicode path. PSP paths are
       already byte strings from the Memory Stick filesystem adapter. */
    std::string pathToUnicodeString(const std::filesystem::path&)
    {
        return active_path;
    }

    std::unique_ptr<std::ifstream> openBinaryInputFileStream(
        const std::filesystem::path&)
    {
        return std::make_unique<std::ifstream>(active_path, std::ios::binary);
    }
}

extern "C" enum mw_esm3_result mw_openmw_esm3_read_header(
    const char *path, uint32_t encoding, mw_esm3_header *header)
{
    if (path == nullptr || header == nullptr)
        return MW_ESM3_IO_ERROR;

    std::strncpy(active_path, path, sizeof(active_path) - 1);
    active_path[sizeof(active_path) - 1] = '\0';

    try {
        auto stream = std::make_unique<psp_file_istream>(path);
        if (!stream->is_open())
            return MW_ESM3_IO_ERROR;

        ESM::ESMReader reader;
        ToUTF8::Utf8Encoder encoder(openmw_encoding(encoding));
        reader.setEncoder(&encoder);
        reader.open(std::move(stream), std::filesystem::path{});
        const ESM::Header& upstream_header = reader.getHeader();
        header->version_bits = upstream_header.mData.version.ui;
        header->file_type = upstream_header.mData.type;
        header->declared_records = upstream_header.mData.records;
        return MW_ESM3_OK;
    } catch (const std::bad_alloc&) {
        return MW_ESM3_LIMIT;
    } catch (...) {
        return MW_ESM3_BAD_FORMAT;
    }
}

extern "C" enum mw_esm3_result mw_openmw_esm3_read_cell_header(
    const char *path, const mw_esm3_index_entry *entry,
    uint32_t encoding, mw_esm3_cell_header *header)
{
    if (path == nullptr || entry == nullptr || header == nullptr)
        return MW_ESM3_IO_ERROR;
    if (std::memcmp(entry->tag, "CELL", 4) != 0)
        return MW_ESM3_INDEX_STALE;

    std::strncpy(active_path, path, sizeof(active_path) - 1);
    active_path[sizeof(active_path) - 1] = '\0';

    try {
        auto stream = std::make_unique<psp_file_istream>(path);
        if (!stream->is_open())
            return MW_ESM3_IO_ERROR;

        ESM::ESMReader reader;
        ToUTF8::Utf8Encoder encoder(openmw_encoding(encoding));
        reader.setEncoder(&encoder);
        reader.open(std::move(stream), std::filesystem::path{});

        if (entry->record_offset >= reader.getFileSize())
            return MW_ESM3_INDEX_STALE;
        ESM::ESM_Context context = reader.getContext();
        context.filePos = entry->record_offset;
        context.leftFile = reader.getFileSize() - entry->record_offset;
        context.leftRec = 0;
        context.leftSub = 0;
        context.subCached = false;
        context.recName.clear();
        context.subName.clear();
        reader.restoreContext(context);

        if (reader.getRecName() != "CELL")
            return MW_ESM3_INDEX_STALE;
        reader.getRecHeader();
        const ESM::ESM_Context record_context = reader.getContext();
        if (record_context.leftRec < 0
            || static_cast<uint32_t>(record_context.leftRec) != entry->data_size)
            return MW_ESM3_INDEX_STALE;

        ESM::Cell upstream_cell;
        bool deleted = false;
        upstream_cell.loadNameAndData(reader, deleted);

        std::memset(header, 0, sizeof(*header));
        const std::string& name = upstream_cell.mName;
        const std::string_view encoded_name = encoder.getLegacyEnc(name);
        if (encoded_name.size() >= sizeof(header->name))
            return MW_ESM3_LIMIT;
        std::memcpy(header->name, encoded_name.data(), encoded_name.size());
        header->flags = upstream_cell.mData.mFlags;
        header->grid_x = upstream_cell.mData.mX;
        header->grid_y = upstream_cell.mData.mY;
        header->has_name = !encoded_name.empty();
        header->has_data = 1;
        header->deleted = deleted;
        return MW_ESM3_OK;
    } catch (const std::bad_alloc&) {
        return MW_ESM3_LIMIT;
    } catch (...) {
        return MW_ESM3_BAD_FORMAT;
    }
}

extern "C" enum mw_esm3_result mw_openmw_esm3_placed_reader_open(
    const char *path, uint32_t encoding, void **out)
{
    *out = nullptr;
    std::snprintf(active_path, sizeof(active_path), "%s", path);
    try {
        auto state = std::make_unique<openmw_cell_ref_state>(encoding);
        auto stream = std::make_unique<psp_file_istream>(path);
        if (!stream->is_open()) return MW_ESM3_IO_ERROR;
        state->reader.setEncoder(&state->encoder);
        state->reader.open(std::move(stream), std::filesystem::path{});
        *out = state.release();
        return MW_ESM3_OK;
    } catch (const std::bad_alloc&) {
        return MW_ESM3_LIMIT;
    } catch (...) {
        return MW_ESM3_BAD_FORMAT;
    }
}

extern "C" void mw_openmw_esm3_placed_reader_close(void *state)
{
    delete static_cast<openmw_cell_ref_state *>(state);
}

extern "C" enum mw_esm3_result mw_openmw_esm3_read_placed_model(
    void *opaque, const mw_esm3_index_entry *entry,
    const char *object_id, char *model_path, size_t model_path_capacity,
    int *deleted)
{
    auto& state = *static_cast<openmw_cell_ref_state *>(opaque);
    auto& reader = state.reader;
    auto& encoder = state.encoder;
    model_path[0] = '\0';
    *deleted = 0;
    try {
        if (!position_at_indexed_record(entry, reader)) return MW_ESM3_INDEX_STALE;
        reader.getRecHeader();
        if (reader.getContext().leftRec < 0
            || static_cast<uint32_t>(reader.getContext().leftRec) != entry->data_size)
            return MW_ESM3_INDEX_STALE;
        const ESM::ESM_Context record_context = reader.getContext();
        bool matches = false;
        while (reader.hasMoreSubs()) {
            reader.getSubName();
            if (reader.retSubName() != "NAME") {
                reader.skipHSub();
                continue;
            }
            const ESM::RefId id = reader.getRefId();
            const auto *string_id = id.getIf<ESM::StringRefId>();
            char legacy_id[MW_ESM3_CELL_NAME_CAPACITY];
            matches = string_id != nullptr
                && copy_legacy_string(encoder, string_id->toString(),
                    legacy_id, sizeof(legacy_id))
                && ascii_id_equal(legacy_id, object_id);
        }
        if (!matches) return MW_ESM3_INDEX_NOT_FOUND;
        reader.restoreContext(record_context);
        bool is_deleted = false;
        ESM::Path model;
        const auto load = [&]<class Record>() {
            Record record{};
            record.load(reader, is_deleted);
            model = std::move(record.mModel);
        };
        const std::string_view tag(entry->tag, 4);
        if (tag == "STAT") load.template operator()<ESM::Static>();
        else if (tag == "ACTI") load.template operator()<ESM::Activator>();
        else if (tag == "DOOR") load.template operator()<ESM::Door>();
        else if (tag == "CONT") load.template operator()<ESM::Container>();
        else if (tag == "LIGH") load.template operator()<ESM::Light>();
        else if (tag == "ALCH") load.template operator()<ESM::Potion>();
        else if (tag == "APPA") load.template operator()<ESM::Apparatus>();
        else if (tag == "ARMO") load.template operator()<ESM::Armor>();
        else if (tag == "BOOK") load.template operator()<ESM::Book>();
        else if (tag == "CLOT") load.template operator()<ESM::Clothing>();
        else if (tag == "INGR") load.template operator()<ESM::Ingredient>();
        else if (tag == "LOCK") load.template operator()<ESM::Lockpick>();
        else if (tag == "MISC") load.template operator()<ESM::Miscellaneous>();
        else if (tag == "PROB") load.template operator()<ESM::Probe>();
        else if (tag == "REPA") load.template operator()<ESM::Repair>();
        else if (tag == "WEAP") load.template operator()<ESM::Weapon>();
        else if (tag == "CREA") load.template operator()<ESM::Creature>();
        else return MW_ESM3_BAD_FORMAT;
        *deleted = is_deleted ? 1 : 0;
        if (!is_deleted && !model.empty()) {
            const auto& normalized = model.getNormalized().value();
            const std::string mesh_path = normalized.starts_with("meshes/")
                ? normalized : "meshes/" + normalized;
            if (!copy_legacy_string(encoder, mesh_path, model_path, model_path_capacity))
                return MW_ESM3_LIMIT;
        }
        return MW_ESM3_OK;
    } catch (const std::bad_alloc&) {
        return MW_ESM3_LIMIT;
    } catch (...) {
        return MW_ESM3_BAD_FORMAT;
    }
}

extern "C" enum mw_esm3_result mw_openmw_esm3_read_placed_name(
    void *opaque, const mw_esm3_index_entry *entry,
    const char *object_id, char *display_name, size_t display_name_capacity,
    int *deleted)
{
    auto& state = *static_cast<openmw_cell_ref_state *>(opaque);
    auto& reader = state.reader;
    display_name[0] = '\0';
    *deleted = 0;
    try {
        if (!position_at_indexed_record(entry, reader)) return MW_ESM3_INDEX_STALE;
        reader.getRecHeader();
        if (reader.getContext().leftRec < 0
            || static_cast<uint32_t>(reader.getContext().leftRec) != entry->data_size)
            return MW_ESM3_INDEX_STALE;
        const ESM::ESM_Context record_context = reader.getContext();
        bool matches = false;
        while (reader.hasMoreSubs()) {
            reader.getSubName();
            if (reader.retSubName() != "NAME") { reader.skipHSub(); continue; }
            const auto id = reader.getRefId();
            const auto *string_id = id.getIf<ESM::StringRefId>();
            char legacy_id[MW_ESM3_CELL_NAME_CAPACITY];
            matches = string_id != nullptr
                && copy_legacy_string(state.encoder, string_id->toString(),
                    legacy_id, sizeof(legacy_id))
                && ascii_id_equal(legacy_id, object_id);
        }
        if (!matches) return MW_ESM3_INDEX_NOT_FOUND;
        reader.restoreContext(record_context);
        bool is_deleted = false;
        std::string name;
        const auto load = [&]<class Record>() {
            Record record{};
            record.load(reader, is_deleted);
            if constexpr (requires { record.mName; }) name = record.mName;
        };
        const std::string_view tag(entry->tag, 4);
        if (tag == "STAT") load.template operator()<ESM::Static>();
        else if (tag == "ACTI") load.template operator()<ESM::Activator>();
        else if (tag == "DOOR") load.template operator()<ESM::Door>();
        else if (tag == "CONT") load.template operator()<ESM::Container>();
        else if (tag == "LIGH") load.template operator()<ESM::Light>();
        else if (tag == "ALCH") load.template operator()<ESM::Potion>();
        else if (tag == "APPA") load.template operator()<ESM::Apparatus>();
        else if (tag == "ARMO") load.template operator()<ESM::Armor>();
        else if (tag == "BOOK") load.template operator()<ESM::Book>();
        else if (tag == "CLOT") load.template operator()<ESM::Clothing>();
        else if (tag == "INGR") load.template operator()<ESM::Ingredient>();
        else if (tag == "LOCK") load.template operator()<ESM::Lockpick>();
        else if (tag == "MISC") load.template operator()<ESM::Miscellaneous>();
        else if (tag == "PROB") load.template operator()<ESM::Probe>();
        else if (tag == "REPA") load.template operator()<ESM::Repair>();
        else if (tag == "WEAP") load.template operator()<ESM::Weapon>();
        else if (tag == "CREA") load.template operator()<ESM::Creature>();
        else return MW_ESM3_BAD_FORMAT;
        *deleted = is_deleted ? 1 : 0;
        if (!is_deleted && !name.empty()
            && !copy_legacy_string(state.encoder, name, display_name,
                display_name_capacity)) return MW_ESM3_LIMIT;
        return MW_ESM3_OK;
    } catch (const std::bad_alloc&) {
        return MW_ESM3_LIMIT;
    } catch (...) {
        return MW_ESM3_BAD_FORMAT;
    }
}

extern "C" enum mw_esm3_result mw_openmw_esm3_read_spell(
    void *opaque, const mw_esm3_index_entry *entry,
    const char *spell_id, mw_esm3_spell_record *spell, int *deleted)
{
    auto& state = *static_cast<openmw_cell_ref_state *>(opaque);
    auto& reader = state.reader;
    *deleted = 0;
    if (entry == nullptr || spell_id == nullptr || spell == nullptr)
        return MW_ESM3_IO_ERROR;
    if (std::memcmp(entry->tag, "SPEL", 4) != 0)
        return MW_ESM3_INDEX_STALE;
    try {
        if (!position_at_indexed_record(entry, reader)) return MW_ESM3_INDEX_STALE;
        reader.getRecHeader();
        if (reader.getContext().leftRec < 0
            || static_cast<uint32_t>(reader.getContext().leftRec) != entry->data_size)
            return MW_ESM3_INDEX_STALE;
        const ESM::ESM_Context record_context = reader.getContext();
        bool matches = false;
        while (reader.hasMoreSubs()) {
            reader.getSubName();
            if (reader.retSubName() != "NAME") { reader.skipHSub(); continue; }
            const ESM::RefId id = reader.getRefId();
            const auto *string_id = id.getIf<ESM::StringRefId>();
            char legacy_id[MW_ESM3_MAGIC_ID_CAPACITY];
            matches = string_id != nullptr
                && copy_legacy_string(state.encoder, string_id->toString(),
                    legacy_id, sizeof(legacy_id))
                && ascii_id_equal(legacy_id, spell_id);
        }
        if (!matches) return MW_ESM3_INDEX_NOT_FOUND;
        reader.restoreContext(record_context);
        bool is_deleted = false;
        ESM::Spell record{};
        record.load(reader, is_deleted);
        std::memset(spell, 0, sizeof(*spell));
        copy_legacy_string(state.encoder, record.mName, spell->name,
                           sizeof(spell->name));
        spell->type = record.mData.mType;
        spell->cost = record.mData.mCost;
        spell->flags = record.mData.mFlags;
        copy_effect_list(record.mEffects, state.encoder, spell->effects,
                         &spell->effect_count);
        *deleted = is_deleted ? 1 : 0;
        return MW_ESM3_OK;
    } catch (const std::bad_alloc&) {
        return MW_ESM3_LIMIT;
    } catch (...) {
        return MW_ESM3_BAD_FORMAT;
    }
}

extern "C" enum mw_esm3_result mw_openmw_esm3_read_spell_any(
    void *opaque, const mw_esm3_index_entry *entry,
    char *id_out, size_t id_capacity,
    mw_esm3_spell_record *spell, int *deleted)
{
    auto& state = *static_cast<openmw_cell_ref_state *>(opaque);
    auto& reader = state.reader;
    *deleted = 0;
    if (entry == nullptr || id_out == nullptr || id_capacity == 0
        || spell == nullptr)
        return MW_ESM3_IO_ERROR;
    if (std::memcmp(entry->tag, "SPEL", 4) != 0)
        return MW_ESM3_INDEX_STALE;
    try {
        if (!position_at_indexed_record(entry, reader)) return MW_ESM3_INDEX_STALE;
        reader.getRecHeader();
        if (reader.getContext().leftRec < 0
            || static_cast<uint32_t>(reader.getContext().leftRec) != entry->data_size)
            return MW_ESM3_INDEX_STALE;
        const ESM::ESM_Context record_context = reader.getContext();
        bool has_name = false;
        while (reader.hasMoreSubs()) {
            reader.getSubName();
            if (reader.retSubName() != "NAME") { reader.skipHSub(); continue; }
            const ESM::RefId id = reader.getRefId();
            has_name = copy_legacy_string(state.encoder, id.toString(),
                id_out, id_capacity);
        }
        if (!has_name) return MW_ESM3_INDEX_NOT_FOUND;
        reader.restoreContext(record_context);
        bool is_deleted = false;
        ESM::Spell record{};
        record.load(reader, is_deleted);
        std::memset(spell, 0, sizeof(*spell));
        copy_legacy_string(state.encoder, record.mName, spell->name,
                           sizeof(spell->name));
        spell->type = record.mData.mType;
        spell->cost = record.mData.mCost;
        spell->flags = record.mData.mFlags;
        copy_effect_list(record.mEffects, state.encoder, spell->effects,
                         &spell->effect_count);
        *deleted = is_deleted ? 1 : 0;
        return MW_ESM3_OK;
    } catch (const std::bad_alloc&) {
        return MW_ESM3_LIMIT;
    } catch (...) {
        return MW_ESM3_BAD_FORMAT;
    }
}

extern "C" enum mw_esm3_result mw_openmw_esm3_read_enchantment(
    void *opaque, const mw_esm3_index_entry *entry,
    const char *enchantment_id, mw_esm3_enchantment_record *enchantment,
    int *deleted)
{
    auto& state = *static_cast<openmw_cell_ref_state *>(opaque);
    auto& reader = state.reader;
    *deleted = 0;
    if (entry == nullptr || enchantment_id == nullptr || enchantment == nullptr)
        return MW_ESM3_IO_ERROR;
    if (std::memcmp(entry->tag, "ENCH", 4) != 0)
        return MW_ESM3_INDEX_STALE;
    try {
        if (!position_at_indexed_record(entry, reader)) return MW_ESM3_INDEX_STALE;
        reader.getRecHeader();
        if (reader.getContext().leftRec < 0
            || static_cast<uint32_t>(reader.getContext().leftRec) != entry->data_size)
            return MW_ESM3_INDEX_STALE;
        const ESM::ESM_Context record_context = reader.getContext();
        bool matches = false;
        while (reader.hasMoreSubs()) {
            reader.getSubName();
            if (reader.retSubName() != "NAME") { reader.skipHSub(); continue; }
            const ESM::RefId id = reader.getRefId();
            const auto *string_id = id.getIf<ESM::StringRefId>();
            char legacy_id[MW_ESM3_MAGIC_ID_CAPACITY];
            matches = string_id != nullptr
                && copy_legacy_string(state.encoder, string_id->toString(),
                    legacy_id, sizeof(legacy_id))
                && ascii_id_equal(legacy_id, enchantment_id);
        }
        if (!matches) return MW_ESM3_INDEX_NOT_FOUND;
        reader.restoreContext(record_context);
        bool is_deleted = false;
        ESM::Enchantment record{};
        record.load(reader, is_deleted);
        std::memset(enchantment, 0, sizeof(*enchantment));
        enchantment->type = record.mData.mType;
        enchantment->cost = record.mData.mCost;
        enchantment->charge = record.mData.mCharge;
        enchantment->flags = record.mData.mFlags;
        copy_effect_list(record.mEffects, state.encoder, enchantment->effects,
                         &enchantment->effect_count);
        *deleted = is_deleted ? 1 : 0;
        return MW_ESM3_OK;
    } catch (const std::bad_alloc&) {
        return MW_ESM3_LIMIT;
    } catch (...) {
        return MW_ESM3_BAD_FORMAT;
    }
}

extern "C" enum mw_esm3_result mw_openmw_esm3_read_magic_effect(
    void *opaque, const mw_esm3_index_entry *entry,
    const char *effect_id, mw_esm3_magic_effect_record *effect,
    int *deleted)
{
    auto& state = *static_cast<openmw_cell_ref_state *>(opaque);
    auto& reader = state.reader;
    *deleted = 0;
    if (entry == nullptr || effect_id == nullptr || effect == nullptr)
        return MW_ESM3_IO_ERROR;
    if (std::memcmp(entry->tag, "MGEF", 4) != 0)
        return MW_ESM3_INDEX_STALE;
    try {
        if (!position_at_indexed_record(entry, reader)) return MW_ESM3_INDEX_STALE;
        reader.getRecHeader();
        if (reader.getContext().leftRec < 0
            || static_cast<uint32_t>(reader.getContext().leftRec) != entry->data_size)
            return MW_ESM3_INDEX_STALE;
        bool is_deleted = false;
        ESM::MagicEffect record{};
        record.load(reader, is_deleted);
        char legacy_id[MW_ESM3_MAGIC_ID_CAPACITY];
        if (!copy_legacy_string(state.encoder, record.mId.toString(),
                legacy_id, sizeof(legacy_id))
            || !ascii_id_equal(legacy_id, effect_id))
            return MW_ESM3_INDEX_NOT_FOUND;
        std::memset(effect, 0, sizeof(*effect));
        effect->effect_index = ESM::MagicEffect::refIdToIndex(record.mId);
        effect->school =
            ESM::MagicSchool::skillRefIdToIndex(record.mData.mSchool);
        effect->base_cost = record.mData.mBaseCost;
        effect->flags = static_cast<uint32_t>(record.mData.mFlags);
        *deleted = is_deleted ? 1 : 0;
        return MW_ESM3_OK;
    } catch (const std::bad_alloc&) {
        return MW_ESM3_LIMIT;
    } catch (...) {
        return MW_ESM3_BAD_FORMAT;
    }
}

extern "C" enum mw_esm3_result mw_openmw_esm3_read_race(
    void *opaque, const mw_esm3_index_entry *entry,
    const char *race_id, mw_esm3_race_record *race, int *deleted)
{
    auto& state = *static_cast<openmw_cell_ref_state *>(opaque);
    auto& reader = state.reader;
    *deleted = 0;
    if (entry == nullptr || race_id == nullptr || race == nullptr)
        return MW_ESM3_IO_ERROR;
    if (std::memcmp(entry->tag, "RACE", 4) != 0)
        return MW_ESM3_INDEX_STALE;
    try {
        if (!position_at_indexed_record(entry, reader)) return MW_ESM3_INDEX_STALE;
        reader.getRecHeader();
        if (reader.getContext().leftRec < 0
            || static_cast<uint32_t>(reader.getContext().leftRec) != entry->data_size)
            return MW_ESM3_INDEX_STALE;
        const ESM::ESM_Context record_context = reader.getContext();
        bool matches = false;
        while (reader.hasMoreSubs()) {
            reader.getSubName();
            if (reader.retSubName() != "NAME") { reader.skipHSub(); continue; }
            const ESM::RefId id = reader.getRefId();
            const auto *string_id = id.getIf<ESM::StringRefId>();
            char legacy_id[MW_ESM3_MAGIC_ID_CAPACITY];
            matches = string_id != nullptr
                && copy_legacy_string(state.encoder, string_id->toString(),
                    legacy_id, sizeof(legacy_id))
                && ascii_id_equal(legacy_id, race_id);
        }
        if (!matches) return MW_ESM3_INDEX_NOT_FOUND;
        reader.restoreContext(record_context);
        bool is_deleted = false;
        ESM::Race record{};
        record.load(reader, is_deleted);
        std::memset(race, 0, sizeof(*race));
        copy_legacy_string(state.encoder, record.mName, race->name,
                           sizeof(race->name));
        copy_spell_list(record.mPowers, state.encoder, race->powers,
                        &race->power_count);
        *deleted = is_deleted ? 1 : 0;
        return MW_ESM3_OK;
    } catch (const std::bad_alloc&) {
        return MW_ESM3_LIMIT;
    } catch (...) {
        return MW_ESM3_BAD_FORMAT;
    }
}

extern "C" enum mw_esm3_result mw_openmw_esm3_read_birthsign(
    void *opaque, const mw_esm3_index_entry *entry,
    mw_esm3_birthsign_record *birthsign, int *deleted)
{
    auto& state = *static_cast<openmw_cell_ref_state *>(opaque);
    auto& reader = state.reader;
    *deleted = 0;
    if (entry == nullptr || birthsign == nullptr)
        return MW_ESM3_IO_ERROR;
    if (std::memcmp(entry->tag, "BSGN", 4) != 0)
        return MW_ESM3_INDEX_STALE;
    try {
        if (!position_at_indexed_record(entry, reader)) return MW_ESM3_INDEX_STALE;
        reader.getRecHeader();
        if (reader.getContext().leftRec < 0
            || static_cast<uint32_t>(reader.getContext().leftRec) != entry->data_size)
            return MW_ESM3_INDEX_STALE;
        bool is_deleted = false;
        ESM::BirthSign record{};
        record.load(reader, is_deleted);
        std::memset(birthsign, 0, sizeof(*birthsign));
        copy_legacy_string(state.encoder, record.mId.toString(),
                           birthsign->id, sizeof(birthsign->id));
        copy_legacy_string(state.encoder, record.mName,
                           birthsign->name, sizeof(birthsign->name));
        copy_spell_list(record.mPowers, state.encoder, birthsign->powers,
                        &birthsign->power_count);
        *deleted = is_deleted ? 1 : 0;
        return MW_ESM3_OK;
    } catch (const std::bad_alloc&) {
        return MW_ESM3_LIMIT;
    } catch (...) {
        return MW_ESM3_BAD_FORMAT;
    }
}

extern "C" enum mw_esm3_result mw_openmw_esm3_cell_ref_open(
    const char *path, const mw_esm3_index_entry *entry,
    uint32_t content_file_index, const uint32_t *parent_file_indices,
    uint32_t parent_file_count, uint32_t encoding, void **state_out)
{
    if (path == nullptr || entry == nullptr || state_out == nullptr
        || std::memcmp(entry->tag, "CELL", 4) != 0
        || parent_file_count > MW_ESM3_CONTENT_MAX_SOURCES
        || (parent_file_count != 0 && parent_file_indices == nullptr))
        return MW_ESM3_IO_ERROR;
    *state_out = nullptr;
    std::strncpy(active_path, path, sizeof(active_path) - 1);
    active_path[sizeof(active_path) - 1] = '\0';

    try {
        auto state = std::make_unique<openmw_cell_ref_state>(encoding);
        state->reader.setEncoder(&state->encoder);
        if (!position_at_cell(path, entry, state->reader))
            return MW_ESM3_INDEX_STALE;
        state->reader.setIndex(static_cast<int>(content_file_index));
        ESM::ESM_Context context = state->reader.getContext();
        context.index = static_cast<int>(content_file_index);
        if (parent_file_count != 0)
            context.parentFileIndices.assign(parent_file_indices,
                parent_file_indices + parent_file_count);
        state->reader.restoreContext(context);
        state->reader.getRecHeader();

        ESM::Cell cell;
        bool deleted = false;
        cell.loadNameAndData(state->reader, deleted);
        cell.loadCell(state->reader, false);
        state->source_content_file_index = content_file_index;
        *state_out = state.release();
        return MW_ESM3_OK;
    } catch (const std::bad_alloc&) {
        return MW_ESM3_LIMIT;
    } catch (...) {
        return MW_ESM3_BAD_FORMAT;
    }
}

extern "C" enum mw_esm3_result mw_openmw_esm3_cell_ref_next(
    void *opaque_state, mw_esm3_cell_ref *reference)
{
    if (opaque_state == nullptr || reference == nullptr)
        return MW_ESM3_IO_ERROR;
    auto& state = *static_cast<openmw_cell_ref_state *>(opaque_state);
    try {
        ESM::CellRef cell_ref;
        ESM::MovedCellRef moved_ref;
        bool deleted = false;
        bool moved = false;
        if (!ESM::Cell::getNextRef(state.reader, cell_ref, deleted,
                                   moved_ref, moved))
            return MW_ESM3_INDEX_END;

        std::memset(reference, 0, sizeof(*reference));
        const auto copy_ref_id = [&](const ESM::RefId& id, char *out,
                                     size_t capacity) {
            if (id.empty()) {
                out[0] = '\0';
                return true;
            }
            const auto *string_id = id.getIf<ESM::StringRefId>();
            return string_id != nullptr
                && copy_legacy_string(state.encoder, string_id->toString(),
                                      out, capacity);
        };
        if (!copy_ref_id(cell_ref.mRefID, reference->object_id,
                         sizeof(reference->object_id))
            || !copy_ref_id(cell_ref.mKey, reference->key_id,
                            sizeof(reference->key_id))
            || !copy_ref_id(cell_ref.mTrap, reference->trap_id,
                            sizeof(reference->trap_id))
            || !copy_legacy_string(state.encoder, cell_ref.mDestCell,
                                   reference->teleport_cell,
                                   sizeof(reference->teleport_cell)))
            return MW_ESM3_LIMIT;

        if (cell_ref.mRefNum.mContentFile < 0)
            return MW_ESM3_BAD_FORMAT;
        reference->reference_number = cell_ref.mRefNum.mIndex;
        reference->content_file_index =
            static_cast<uint32_t>(cell_ref.mRefNum.mContentFile);
        reference->source_content_file_index = state.source_content_file_index;
        reference->scale = cell_ref.mScale;
        std::memcpy(reference->position, cell_ref.mPos.pos,
                    sizeof(reference->position));
        std::memcpy(reference->rotation, cell_ref.mPos.rot,
                    sizeof(reference->rotation));
        std::memcpy(reference->teleport_position, cell_ref.mDoorDest.pos,
                    sizeof(reference->teleport_position));
        std::memcpy(reference->teleport_rotation, cell_ref.mDoorDest.rot,
                    sizeof(reference->teleport_rotation));
        reference->moved_grid_x = moved ? moved_ref.mTarget[0] : 0;
        reference->moved_grid_y = moved ? moved_ref.mTarget[1] : 0;
        reference->count = cell_ref.mCount;
        reference->lock_level = cell_ref.mLockLevel;
        reference->has_teleport = cell_ref.mTeleport;
        reference->is_locked = cell_ref.mIsLocked;
        reference->deleted = deleted;
        reference->moved = moved;
        return MW_ESM3_OK;
    } catch (const std::bad_alloc&) {
        return MW_ESM3_LIMIT;
    } catch (...) {
        return MW_ESM3_BAD_FORMAT;
    }
}

extern "C" void mw_openmw_esm3_cell_ref_close(void *state)
{
    delete static_cast<openmw_cell_ref_state *>(state);
}

extern "C" enum mw_esm3_result mw_openmw_esm3_read_pathgrid(
    const char *path, const mw_esm3_index_entry *entry,
    uint32_t encoding, mw_pathgrid *pathgrid,
    char *cell_name, size_t cell_name_capacity,
    int32_t *grid_x, int32_t *grid_y)
{
    if (path == nullptr || entry == nullptr || pathgrid == nullptr
        || cell_name == nullptr || cell_name_capacity == 0
        || grid_x == nullptr || grid_y == nullptr
        || std::memcmp(entry->tag, "PGRD", 4) != 0)
        return MW_ESM3_IO_ERROR;
    if (entry->data_size > 1024u * 1024u)
        return MW_ESM3_LIMIT;
    {
        const enum mw_esm3_result preflight =
            pathgrid_record_within_limits(path, *entry);
        if (preflight != MW_ESM3_OK)
            return preflight;
    }

    std::strncpy(active_path, path, sizeof(active_path) - 1);
    active_path[sizeof(active_path) - 1] = '\0';

    try {
        auto stream = std::make_unique<psp_file_istream>(path);
        if (!stream->is_open())
            return MW_ESM3_IO_ERROR;

        ESM::ESMReader reader;
        ToUTF8::Utf8Encoder encoder(openmw_encoding(encoding));
        reader.setEncoder(&encoder);
        reader.open(std::move(stream), std::filesystem::path{});
        if (entry->record_offset >= reader.getFileSize())
            return MW_ESM3_INDEX_STALE;
        ESM::ESM_Context context = reader.getContext();
        context.filePos = entry->record_offset;
        context.leftFile = reader.getFileSize() - entry->record_offset;
        context.leftRec = 0;
        context.leftSub = 0;
        context.subCached = false;
        context.recName.clear();
        context.subName.clear();
        reader.restoreContext(context);
        if (reader.getRecName() != "PGRD")
            return MW_ESM3_INDEX_STALE;
        reader.getRecHeader();
        const ESM::ESM_Context record_context = reader.getContext();
        if (record_context.leftRec < 0
            || static_cast<uint32_t>(record_context.leftRec) != entry->data_size)
            return MW_ESM3_INDEX_STALE;

        ESM::Pathgrid upstream;
        bool deleted = false;
        upstream.load(reader, deleted);

        std::string parsed_cell_name;
        if (const auto* string_id = upstream.mCell.getIf<ESM::StringRefId>())
            parsed_cell_name = string_id->toString();
        if (!copy_legacy_string(encoder, parsed_cell_name,
                                cell_name, cell_name_capacity))
            return MW_ESM3_LIMIT;
        *grid_x = upstream.mData.mX;
        *grid_y = upstream.mData.mY;

        if (upstream.mPoints.size() > 16384
            || upstream.mEdges.size() > 131072)
            return MW_ESM3_LIMIT;

        mw_pathgrid loaded{};
        if (!deleted && !upstream.mPoints.empty())
        {
            if (upstream.mPoints.size() > UINT32_MAX
                || upstream.mEdges.size() > UINT32_MAX)
                return MW_ESM3_LIMIT;
            loaded.node_count = static_cast<uint32_t>(upstream.mPoints.size());
            loaded.link_count = static_cast<uint32_t>(upstream.mEdges.size());
            loaded.nodes = static_cast<mw_pathgrid_node *>(
                std::calloc(loaded.node_count, sizeof(*loaded.nodes)));
            loaded.links = loaded.link_count == 0 ? nullptr
                : static_cast<uint32_t *>(
                    std::calloc(loaded.link_count, sizeof(*loaded.links)));
            if (loaded.nodes == nullptr
                || (loaded.link_count != 0 && loaded.links == nullptr))
            {
                std::free(loaded.nodes);
                std::free(loaded.links);
                return MW_ESM3_LIMIT;
            }

            uint32_t next_link = 0;
            for (uint32_t i = 0; i < loaded.node_count; ++i)
            {
                const ESM::Pathgrid::Point& source = upstream.mPoints[i];
                mw_pathgrid_node& target = loaded.nodes[i];
                target.position[0] = static_cast<float>(source.mX);
                target.position[1] = static_cast<float>(source.mY);
                target.position[2] = static_cast<float>(source.mZ);
                target.first_link = next_link;
                target.link_count = source.mConnectionNum;
                next_link += source.mConnectionNum;
            }
            if (next_link != loaded.link_count)
            {
                std::free(loaded.nodes);
                std::free(loaded.links);
                return MW_ESM3_BAD_FORMAT;
            }
            uint32_t current_source = 0;
            uint32_t inserted_from_source = 0;
            for (const ESM::Pathgrid::Edge& edge : upstream.mEdges)
            {
                if (edge.mV0 >= loaded.node_count || edge.mV1 >= loaded.node_count
                    || edge.mV0 < current_source)
                {
                    std::free(loaded.nodes);
                    std::free(loaded.links);
                    return MW_ESM3_BAD_FORMAT;
                }
                if (edge.mV0 != current_source)
                {
                    current_source = static_cast<uint32_t>(edge.mV0);
                    inserted_from_source = 0;
                }
                const mw_pathgrid_node& node = loaded.nodes[edge.mV0];
                if (inserted_from_source >= node.link_count)
                {
                    std::free(loaded.nodes);
                    std::free(loaded.links);
                    return MW_ESM3_BAD_FORMAT;
                }
                loaded.links[node.first_link + inserted_from_source++] =
                    static_cast<uint32_t>(edge.mV1);
            }
        }

        std::free(pathgrid->nodes);
        std::free(pathgrid->links);
        *pathgrid = loaded;
        return MW_ESM3_OK;
    } catch (const std::bad_alloc&) {
        return MW_ESM3_LIMIT;
    } catch (...) {
        return MW_ESM3_BAD_FORMAT;
    }
}

extern "C" enum mw_esm3_result mw_openmw_esm3_read_pathgrid_metadata(
    const char *path, const mw_esm3_index_entry *entry,
    uint32_t encoding, char *cell_name, size_t cell_name_capacity,
    int32_t *grid_x, int32_t *grid_y)
{
    if (path == nullptr || entry == nullptr || cell_name == nullptr
        || cell_name_capacity == 0 || grid_x == nullptr || grid_y == nullptr
        || std::memcmp(entry->tag, "PGRD", 4) != 0)
        return MW_ESM3_IO_ERROR;

    std::strncpy(active_path, path, sizeof(active_path) - 1);
    active_path[sizeof(active_path) - 1] = '\0';

    try {
        auto stream = std::make_unique<psp_file_istream>(path);
        if (!stream->is_open())
            return MW_ESM3_IO_ERROR;

        ESM::ESMReader reader;
        ToUTF8::Utf8Encoder encoder(openmw_encoding(encoding));
        reader.setEncoder(&encoder);
        reader.open(std::move(stream), std::filesystem::path{});
        if (entry->record_offset >= reader.getFileSize())
            return MW_ESM3_INDEX_STALE;
        ESM::ESM_Context context = reader.getContext();
        context.filePos = entry->record_offset;
        context.leftFile = reader.getFileSize() - entry->record_offset;
        context.leftRec = 0;
        context.leftSub = 0;
        context.subCached = false;
        context.recName.clear();
        context.subName.clear();
        reader.restoreContext(context);
        if (reader.getRecName() != "PGRD")
            return MW_ESM3_INDEX_STALE;
        reader.getRecHeader();
        const ESM::ESM_Context record_context = reader.getContext();
        if (record_context.leftRec < 0
            || static_cast<uint32_t>(record_context.leftRec) != entry->data_size)
            return MW_ESM3_INDEX_STALE;

        ESM::RefId cell = ESM::RefId();
        ESM::Pathgrid::DATAstruct data{};
        bool has_data = false;
        while (reader.hasMoreSubs())
        {
            reader.getSubName();
            switch (reader.retSubName().toInt())
            {
                case ESM::SREC_NAME:
                    cell = reader.getRefId();
                    break;
                case ESM::fourCC("DATA"):
                    reader.getSubHeader();
                    if (reader.getSubSize() != 12)
                        return MW_ESM3_BAD_FORMAT;
                    reader.getHT(data.mX);
                    reader.getHT(data.mY);
                    reader.getHT(data.mGranularity);
                    reader.getHT(data.mPoints);
                    has_data = true;
                    break;
                default:
                    reader.skipHSub();
                    break;
            }
        }
        if (!has_data)
            return MW_ESM3_BAD_FORMAT;
        std::string name;
        if (const auto* string_id = cell.getIf<ESM::StringRefId>())
            name = string_id->toString();
        if (!copy_legacy_string(encoder, name, cell_name, cell_name_capacity))
            return MW_ESM3_LIMIT;
        *grid_x = data.mX;
        *grid_y = data.mY;
        return MW_ESM3_OK;
    } catch (const std::bad_alloc&) {
        return MW_ESM3_LIMIT;
    } catch (...) {
        return MW_ESM3_BAD_FORMAT;
    }
}

extern "C" enum mw_esm3_result mw_openmw_esm3_read_land(
    const char *path, const mw_esm3_index_entry *entry,
    float heights[MW_ESM3_LAND_HEIGHT_COUNT],
    uint16_t textures[MW_ESM3_LAND_TEXTURE_COUNT],
    uint8_t colors[MW_ESM3_LAND_COLOR_COUNT],
    uint32_t *plugin_index,
    int32_t *grid_x, int32_t *grid_y, int *deleted)
{
    if (path == nullptr || entry == nullptr || grid_x == nullptr
        || grid_y == nullptr || deleted == nullptr
        || std::memcmp(entry->tag, "LAND", 4) != 0)
        return MW_ESM3_IO_ERROR;
    if (entry->data_size > 128u * 1024u)
        return MW_ESM3_LIMIT;

    std::strncpy(active_path, path, sizeof(active_path) - 1);
    active_path[sizeof(active_path) - 1] = '\0';

    try {
        auto stream = std::make_unique<psp_file_istream>(path);
        if (!stream->is_open())
            return MW_ESM3_IO_ERROR;

        ESM::ESMReader reader;
        reader.open(std::move(stream), std::filesystem::path{});
        reader.setIndex(static_cast<int>(entry->source_index));
        if (entry->record_offset >= reader.getFileSize())
            return MW_ESM3_INDEX_STALE;
        ESM::ESM_Context context = reader.getContext();
        context.filePos = entry->record_offset;
        context.leftFile = reader.getFileSize() - entry->record_offset;
        context.leftRec = 0;
        context.leftSub = 0;
        context.subCached = false;
        context.recName.clear();
        context.subName.clear();
        reader.restoreContext(context);
        if (reader.getRecName() != "LAND")
            return MW_ESM3_INDEX_STALE;
        reader.getRecHeader();
        const ESM::ESM_Context record_context = reader.getContext();
        if (record_context.leftRec < 0
            || static_cast<uint32_t>(record_context.leftRec) != entry->data_size)
            return MW_ESM3_INDEX_STALE;

        ESM::Land land;
        bool is_deleted = false;
        land.load(reader, is_deleted);
        *grid_x = land.mX;
        *grid_y = land.mY;
        *deleted = is_deleted;
        if (plugin_index != nullptr)
            *plugin_index = static_cast<uint32_t>(land.getPlugin());
        if (is_deleted || heights == nullptr)
            return MW_ESM3_OK;
        if ((land.mDataTypes & ESM::Land::DATA_VHGT) == 0)
            return MW_ESM3_BAD_FORMAT;

        auto data = std::make_unique<ESM::LandRecordData>();
        reader.restoreContext(land.mContext);
        ESM::loadLandRecordData(ESM::Land::DATA_VHGT | ESM::Land::DATA_VTEX
            | ESM::Land::DATA_VCLR, reader, *data);
        if ((data->mDataLoaded & ESM::Land::DATA_VHGT) == 0)
            return MW_ESM3_BAD_FORMAT;
        std::memcpy(heights, data->mHeights.data(),
            sizeof(float) * MW_ESM3_LAND_HEIGHT_COUNT);
        if (textures != nullptr) {
            if ((data->mDataLoaded & ESM::Land::DATA_VTEX) != 0)
                std::memcpy(textures, data->mTextures.data(),
                    sizeof(uint16_t) * MW_ESM3_LAND_TEXTURE_COUNT);
            else
                std::memset(textures, 0,
                    sizeof(uint16_t) * MW_ESM3_LAND_TEXTURE_COUNT);
        }
        if (colors != nullptr) {
            if ((data->mDataLoaded & ESM::Land::DATA_VCLR) != 0)
                std::memcpy(colors, data->mColours.data(),
                    sizeof(uint8_t) * MW_ESM3_LAND_COLOR_COUNT);
            else
                std::memset(colors, 255,
                    sizeof(uint8_t) * MW_ESM3_LAND_COLOR_COUNT);
        }
        return MW_ESM3_OK;
    } catch (const std::bad_alloc&) {
        return MW_ESM3_LIMIT;
    } catch (...) {
        return MW_ESM3_BAD_FORMAT;
    }
}

extern "C" enum mw_esm3_result mw_openmw_esm3_read_ltex(
    const char *path, const mw_esm3_index_entry *entry, uint32_t encoding,
    uint32_t *texture_index, char *record_id, size_t record_id_capacity,
    char *texture_path, size_t texture_path_capacity, int *deleted)
{
    if (path == nullptr || entry == nullptr || texture_index == nullptr
        || record_id == nullptr || record_id_capacity == 0
        || texture_path == nullptr || texture_path_capacity == 0
        || deleted == nullptr || std::memcmp(entry->tag, "LTEX", 4) != 0)
        return MW_ESM3_IO_ERROR;
    if (entry->data_size > 64u * 1024u)
        return MW_ESM3_LIMIT;

    std::strncpy(active_path, path, sizeof(active_path) - 1);
    active_path[sizeof(active_path) - 1] = '\0';
    try {
        ToUTF8::Utf8Encoder encoder(openmw_encoding(encoding));
        ESM::ESMReader reader;
        reader.setEncoder(&encoder);
        reader.open(std::make_unique<psp_file_istream>(path),
            std::filesystem::path{});
        reader.setIndex(static_cast<int>(entry->source_index));
        if (entry->record_offset >= reader.getFileSize())
            return MW_ESM3_INDEX_STALE;
        ESM::ESM_Context context = reader.getContext();
        context.filePos = entry->record_offset;
        context.leftFile = reader.getFileSize() - entry->record_offset;
        context.leftRec = 0;
        context.leftSub = 0;
        context.subCached = false;
        context.recName.clear();
        context.subName.clear();
        reader.restoreContext(context);
        if (reader.getRecName() != "LTEX")
            return MW_ESM3_INDEX_STALE;
        reader.getRecHeader();
        const ESM::ESM_Context record_context = reader.getContext();
        if (record_context.leftRec < 0
            || static_cast<uint32_t>(record_context.leftRec) != entry->data_size)
            return MW_ESM3_INDEX_STALE;

        ESM::LandTexture land_texture;
        bool is_deleted = false;
        land_texture.load(reader, is_deleted);
        const auto *string_id = land_texture.mId.getIf<ESM::StringRefId>();
        if (string_id == nullptr
            || !copy_legacy_string(encoder, string_id->getValue(),
                record_id, record_id_capacity)
            || !copy_legacy_string(encoder, land_texture.mTexture.getOriginal(),
                texture_path, texture_path_capacity))
            return MW_ESM3_LIMIT;
        *texture_index = land_texture.mIndex;
        *deleted = is_deleted;
        return MW_ESM3_OK;
    } catch (const std::bad_alloc&) {
        return MW_ESM3_LIMIT;
    } catch (...) {
        return MW_ESM3_BAD_FORMAT;
    }
}
