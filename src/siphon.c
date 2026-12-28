#include "siphon.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "disc/gc_disc_internal.h"
#include "disc/wiiu_disc.h"
#include <confluence/dol.h>
#include <confluence/yaz0.h>
#include <confluence/rarc.h>
#include "siphon_log.h"

static void install_logger(SiphonLogFn fn, void* ud) {
    siphon_log_set(fn, ud);
}

static int slurp_file(const char* path, unsigned char** out, size_t* out_n) {
    FILE* f = fopen(path, "rb");
    if (!f) return -1;
    fseek(f, 0, SEEK_END);
    long sz = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (sz < 0) { fclose(f); return -1; }
    unsigned char* buf = (unsigned char*)malloc((size_t)sz);
    if (!buf) { fclose(f); return -1; }
    if (fread(buf, 1, (size_t)sz, f) != (size_t)sz) { free(buf); fclose(f); return -1; }
    fclose(f);
    *out = buf;
    *out_n = (size_t)sz;
    return 0;
}

static const char* format_name(GCDiscFormat fmt) {
    switch (fmt) {
        case GC_FORMAT_ISO:  return "ISO/GCM";
        case GC_FORMAT_CISO: return "CISO";
        case GC_FORMAT_GCZ:  return "GCZ";
        case GC_FORMAT_WIA:  return "WIA";
        case GC_FORMAT_RVZ:  return "RVZ";
        case GC_FORMAT_WBFS: return "WBFS";
        default:             return "unknown";
    }
}

SiphonError siphon_disc_inspect(const char* image, SiphonDiscInfo* out, SiphonLogFn log, void* userdata) {
    install_logger(log, userdata);
    if (!out) return SIPHON_ERR_IO;
    memset(out, 0, sizeof(*out));

    if (wiiu_disc_is_wiiu(image)) {
        char fmt[16] = {0};
        char id[8] = {0};
        if (wiiu_disc_inspect(image, id, sizeof(id), fmt, sizeof(fmt)) != 0) {
            siphon_log("Error: failed to inspect Wii U disc image");
            return SIPHON_ERR_IO;
        }
        snprintf(out->game_id, sizeof(out->game_id), "%s", id);
        snprintf(out->format, sizeof(out->format), "%s", fmt);
        return SIPHON_OK;
    }

    GCDiscFormat fmt = gc_disc_detect_format(image);
    if (fmt == GC_FORMAT_UNKNOWN) {
        siphon_log("Error: unrecognized disc image format");
        return SIPHON_ERR_FORMAT;
    }
    GCDisc* disc = gc_disc_open(image);
    if (!disc) {
        siphon_log("Error: failed to open disc image");
        return SIPHON_ERR_IO;
    }
    snprintf(out->format, sizeof(out->format), "%s", format_name(fmt));
    const char* id = gc_disc_game_id(disc);
    if (id) snprintf(out->game_id, sizeof(out->game_id), "%s", id);
    out->entry_count = gc_disc_entry_count(disc);
    gc_disc_close(disc);
    return SIPHON_OK;
}

SiphonError siphon_disc_extract(
    const char* image,
    const char* outdir,
    const char* const* expect_ids,
    size_t num_ids,
    SiphonLogFn log,
    void* userdata
) {
    install_logger(log, userdata);

    GCDiscFormat fmt = gc_disc_detect_format(image);
    siphon_log("Format: %s", format_name(fmt));
    if (fmt == GC_FORMAT_UNKNOWN) {
        siphon_log("Error: unrecognized disc image format");
        return SIPHON_ERR_FORMAT;
    }

    GCDisc* disc = gc_disc_open(image);
    if (!disc) {
        siphon_log("Error: failed to open disc image");
        return SIPHON_ERR_IO;
    }

    const char* id = gc_disc_game_id(disc);
    siphon_log("Game ID: %s", id);
    if (expect_ids != NULL && num_ids > 0) {
        int matched = 0;
        for (size_t i = 0; i < num_ids; i++) {
            if (expect_ids[i] && strncmp(id, expect_ids[i], 6) == 0) {
                matched = 1;
                break;
            }
        }
        if (!matched) {
            siphon_log("Error: game ID %s does not match any of %zu expected IDs", id, num_ids);
            gc_disc_close(disc);
            return SIPHON_ERR_ID_MISMATCH;
        }
    }
    siphon_log("Entries: %d", gc_disc_entry_count(disc));

    int rc = gc_disc_extract_all(disc, outdir);
    gc_disc_close(disc);
    if (rc != 0) {
        siphon_log("Error: extraction failed");
        // Note: this will want to return a structured SiphonError down the line.
        return SIPHON_ERR_IO;
    }
    siphon_log("Extraction complete.");
    return SIPHON_OK;
}

SiphonError siphon_arc_extract(const char* archive, const char* outdir, SiphonLogFn log, void* userdata) {
    install_logger(log, userdata);
    GCArc* arc = gc_arc_open_file(archive);
    if (!arc) {
        siphon_log("Error: failed to open archive %s", archive);
        return SIPHON_ERR_IO;
    }
    int rc = gc_arc_extract_all(arc, outdir);
    gc_arc_close(arc);
    if (rc != 0) {
        siphon_log("Error: archive extraction failed");
        // Note: this will want to return a structured SiphonError down the line.
        return SIPHON_ERR_IO;
    }
    siphon_log("Archive extraction complete.");
    return SIPHON_OK;
}

SiphonError siphon_arc_list(const char* archive, SiphonLogFn log, void* userdata) {
    install_logger(log, userdata);
    GCArc* arc = gc_arc_open_file(archive);
    if (!arc) {
        siphon_log("Error: failed to open archive %s", archive);
        return SIPHON_ERR_IO;
    }
    int n = gc_arc_entry_count(arc);
    for (int i = 0; i < n; i++) {
        const GCEntry* e = gc_arc_entry(arc, i);
        if (!e || !e->name) continue;
        if (e->type == GC_ENTRY_FILE) siphon_log("%s", e->name);
    }
    gc_arc_close(arc);
    return SIPHON_OK;
}

SiphonError siphon_arc_copy(const char* archive, const char* inner, const char* out_path, SiphonLogFn log, void* userdata) {
    install_logger(log, userdata);
    GCArc* arc = gc_arc_open_file(archive);
    if (!arc) {
        siphon_log("Error: failed to open archive %s", archive);
        return SIPHON_ERR_IO;
    }
    int found = -1;
    int n = gc_arc_entry_count(arc);
    for (int i = 0; i < n; i++) {
        const GCEntry* e = gc_arc_entry(arc, i);
        if (!e || !e->name || e->type != GC_ENTRY_FILE) continue;
        if (strcmp(e->name, inner) == 0) { found = i; break; }
    }
    if (found < 0) {
        siphon_log("Error: %s not found inside %s", inner, archive);
        gc_arc_close(arc);
        return SIPHON_ERR_NOT_FOUND;
    }
    void* buf = NULL;
    size_t sz = 0;
    if (gc_arc_read_file(arc, found, &buf, &sz) != 0) {
        gc_arc_close(arc);
        // Note: this will want to return a structured SiphonError down the line.
        return SIPHON_ERR_IO;
    }
    gc_arc_close(arc);
    int rc = gc_disc_write_file(out_path, buf, sz);
    free(buf);
    if (rc != 0) {
        siphon_log("Error: write %s failed", out_path);
        return SIPHON_ERR_IO;
    }
    return SIPHON_OK;
}

SiphonError siphon_yaz0_decompress_file(const char* in, const char* out, SiphonLogFn log, void* userdata) {
    install_logger(log, userdata);
    unsigned char* data = NULL;
    size_t n = 0;
    if (slurp_file(in, &data, &n) != 0) {
        siphon_log("Error: cannot read %s", in);
        return SIPHON_ERR_IO;
    }
    unsigned char* dec = NULL;
    size_t dec_n = 0;
    if (gc_yaz0_is_compressed(data, n)) {
        if (gc_yaz0_decompress(data, n, &dec, &dec_n) != 0) {
            siphon_log("Error: yaz0 decompress failed");
            free(data);
            // Note: this will want to return a structured SiphonError down the line.
            return SIPHON_ERR_IO;
        }
    } else {
        // Pass through if not actually compressed.
        dec = data;
        dec_n = n;
        data = NULL;
    }
    int rc = gc_disc_write_file(out, dec, dec_n);
    free(dec);
    free(data);
    if (rc != 0) {
        siphon_log("Error: write %s failed", out);
        return SIPHON_ERR_IO;
    }
    return SIPHON_OK;
}

SiphonError siphon_wiiu_extract(
    const char* image,
    const char* outdir,
    const char* keys_path,
    SiphonLogFn log,
    void* userdata
) {
    install_logger(log, userdata);
    if (wiiu_disc_extract(image, outdir, keys_path) != 0) {
        siphon_log("Error: Wii U extraction failed");
        return SIPHON_ERR_IO;
    }
    return SIPHON_OK;
}

// TODO: performance (Keep GCDisc* open across calls?)
SiphonError siphon_disc_read_file(
    const char* image,
    const char* file_path,
    void** out_data,
    size_t* out_size,
    SiphonLogFn log,
    void* userdata
) {
    install_logger(log, userdata);
    if (!out_data || !out_size || !file_path) return SIPHON_ERR_IO;

    GCDiscFormat fmt = gc_disc_detect_format(image);
    if (fmt == GC_FORMAT_UNKNOWN) {
        siphon_log("Error: unrecognized disc image format");
        return SIPHON_ERR_FORMAT;
    }

    GCDisc* disc = gc_disc_open(image);
    if (!disc) {
        siphon_log("Error: failed to open disc image");
        return SIPHON_ERR_IO;
    }

    void* buf = NULL;
    size_t size = 0;

    int sys = gc_disc_read_sys(disc, file_path, &buf, &size);
    if (sys < 0) {
        siphon_log("Error: failed to read system file '%s'", file_path);
        gc_disc_close(disc);
        return SIPHON_ERR_IO;
    }
    if (sys == 0) {
        gc_disc_close(disc);
        *out_data = buf;
        *out_size = size;
        return SIPHON_OK;
    }

    int index = gc_disc_find_file(disc, file_path);
    if (index < 0) {
        siphon_log("Error: file '%s' not found in disc", file_path);
        gc_disc_close(disc);
        return SIPHON_ERR_NOT_FOUND;
    }

    if (gc_disc_read_file(disc, index, &buf, &size) != 0) {
        siphon_log("Error: failed to read file '%s'", file_path);
        gc_disc_close(disc);
        return SIPHON_ERR_IO;
    }

    gc_disc_close(disc);
    *out_data = buf;
    *out_size = size;
    return SIPHON_OK;
}

struct SiphonDisc {
    GCDisc* gc;
    WiiUDisc* wiiu;
};

SiphonError siphon_disc_open(const char* image, SiphonDisc** out) {
    if (!out) return SIPHON_ERR_IO;
    *out = NULL;

    if (wiiu_disc_is_wiiu(image)) {
        return siphon_disc_open_wiiu(image, NULL, out);
    }

    GCDiscFormat fmt = gc_disc_detect_format(image);
    if (fmt == GC_FORMAT_UNKNOWN) {
        siphon_log("Error: unrecognized disc image format");
        return SIPHON_ERR_FORMAT;
    }

    GCDisc* disc = gc_disc_open(image);
    if (!disc) {
        siphon_log("Error: failed to open disc image");
        return SIPHON_ERR_IO;
    }

    SiphonDisc* handle = (SiphonDisc*)malloc(sizeof(SiphonDisc));
    if (!handle) {
        gc_disc_close(disc);
        return SIPHON_ERR_IO;
    }
    handle->gc = disc;
    handle->wiiu = NULL;
    *out = handle;
    return SIPHON_OK;
}

SiphonError siphon_disc_open_wiiu(const char* image, const char* keys_path, SiphonDisc** out) {
    if (!out || !image) return SIPHON_ERR_IO;
    *out = NULL;

    WiiUDisc* wdisc = wiiu_disc_open(image, keys_path);
    if (!wdisc) {
        siphon_log("Error: failed to open Wii U disc image");
        return SIPHON_ERR_IO;
    }

    SiphonDisc* handle = (SiphonDisc*)malloc(sizeof(SiphonDisc));
    if (!handle) {
        wiiu_disc_close(wdisc);
        return SIPHON_ERR_IO;
    }
    handle->gc = NULL;
    handle->wiiu = wdisc;
    *out = handle;
    return SIPHON_OK;
}

void siphon_disc_close(SiphonDisc* disc) {
    if (!disc) return;
    if (disc->gc) gc_disc_close(disc->gc);
    if (disc->wiiu) wiiu_disc_close(disc->wiiu);
    free(disc);
}

typedef struct {
    SiphonEntryFn on_entry;
    void* data;
    int index;
} WiiUListCtx;

static void wiiu_list_adapter(void* userdata, const char* path, size_t size, int is_dir) {
    WiiUListCtx* ctx = (WiiUListCtx*)userdata;
    ctx->on_entry(ctx->data, ctx->index++, path, size, is_dir);
}

SiphonError siphon_disc_list(SiphonDisc* disc, SiphonEntryFn on_entry, void* data) {
    if (!disc || !on_entry) return SIPHON_ERR_IO;
    if (disc->wiiu) {
        WiiUListCtx ctx = { on_entry, data, 0 };
        if (wiiu_disc_list(disc->wiiu, wiiu_list_adapter, &ctx) != 0) {
            return SIPHON_ERR_IO;
        }
        return SIPHON_OK;
    }
    if (disc->gc) {
        int n = gc_disc_entry_count(disc->gc);
        for (int i = 0; i < n; i++) {
            const GCEntry* e = gc_disc_entry(disc->gc, i);
            if (!e || !e->name) continue;
            on_entry(data, i, e->name, (size_t)e->size, e->type == GC_ENTRY_DIR);
        }
        return SIPHON_OK;
    }
    return SIPHON_ERR_IO;
}

SiphonError siphon_disc_read(SiphonDisc* disc, const char* path, void** out_data, size_t* out_size) {
    if (!disc || !path || !out_data || !out_size) return SIPHON_ERR_IO;

    if (disc->wiiu) {
        if (wiiu_disc_read(disc->wiiu, path, out_data, out_size) != 0) {
            siphon_log("Error: file '%s' not found or read failed in Wii U disc", path);
            return SIPHON_ERR_NOT_FOUND;
        }
        return SIPHON_OK;
    }

    if (disc->gc) {
        void* sys_buf = NULL;
        size_t sys_size = 0;
        int sys = gc_disc_read_sys(disc->gc, path, &sys_buf, &sys_size);
        if (sys < 0) {
            siphon_log("Error: failed to read system file '%s'", path);
            return SIPHON_ERR_IO;
        }
        if (sys == 0) {
            *out_data = sys_buf;
            *out_size = sys_size;
            return SIPHON_OK;
        }

        int index = gc_disc_find_file(disc->gc, path);
        if (index < 0) {
            siphon_log("Error: file '%s' not found in disc", path);
            return SIPHON_ERR_NOT_FOUND;
        }
        if (gc_disc_read_file(disc->gc, index, out_data, out_size) != 0) {
            siphon_log("Error: failed to read file '%s'", path);
            return SIPHON_ERR_IO;
        }
        return SIPHON_OK;
    }

    return SIPHON_ERR_IO;
}

SiphonError siphon_disc_read_range(SiphonDisc* disc, int index, uint64_t offset, void* buf, size_t size) {
    if (!disc || !buf) return SIPHON_ERR_IO;
    GCDisc* gc = disc->gc;
    if (!gc || !gc->read || index < 0 || (uint32_t)index >= gc->entryCount || !gc->entries) {
        return SIPHON_ERR_NOT_FOUND;
    }
    const GCEntry* e = &gc->entries[index];
    if (e->type == GC_ENTRY_DIR) return SIPHON_ERR_NOT_FOUND;
    if (offset > e->size || size > e->size - offset) return SIPHON_ERR_IO;
    if (size == 0) return SIPHON_OK;

    const uint64_t disc_offset = (((uint64_t)e->discOffset) << gc->offsetShift) + offset;
    if (gc->read(gc, disc_offset, buf, size) != 0) {
        return SIPHON_ERR_IO;
    }
    return SIPHON_OK;
}
