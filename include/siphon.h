/**
 * @file siphon.h
 *
 * The public API surface for Siphon. Extraction, inspection, and ARC handling.
 */

#ifndef SIPHON_H
#define SIPHON_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Result codes returned by Siphon operations
 */
typedef enum {
    SIPHON_OK              = 0, ///< The Siphon operation completed successfully.
    SIPHON_ERR_IO          = 1, ///< The Siphon operation had an error during I/O.
    SIPHON_ERR_FORMAT      = 2, ///< The Siphon operation did not recognize your disc format.
    SIPHON_ERR_NOT_FOUND   = 3, ///< The Siphon ARC operation could not find the specified file.
    SIPHON_ERR_ID_MISMATCH = 4, ///< The ID of the disc passed in was not in the list of expected IDs.
    SIPHON_ERR_CORRUPT     = 5, ///< The disc provided to Siphon was corrupted somehow.
} SiphonError;

/**
 * @brief Callback type for receiving Siphon log messages
 *
 * @param userdata The opaque userdata pointer passed in to the originating Siphon call
 * @param msg The log message text
 */
typedef void (*SiphonLogFn)(void* userdata, const char* msg);


/**
 * @brief Summary information about a disc image, filled in by siphon_disc_inspect
 */
typedef struct {
    char game_id[8];  ///< 6-char disc ID, null-terminated
    char format[16];  ///< "ISO/GCM", "CISO", "GCZ", "WIA", "RVZ", "WBFS", "WUD", "WUX"
    int  entry_count; ///< Number of entries
} SiphonDiscInfo;

/**
 * @brief Inspects and returns information about the provided disc image
 *
 * @param image The absolute path of the disc image to inspect
 * @param out A pointer to the output disc information
 * @param log A log function pointer. If NULL, logs write directly to stream.
 * @param userdata Data passed in to the log function
 * @returns A SiphonError with the result of the inspection. 0 means it completed successfully.
 */
SiphonError siphon_disc_inspect(const char* image, SiphonDiscInfo* out, SiphonLogFn log, void* userdata);

/**
 * @brief Extracts a disc image to the output directory
 *
 * @param image The absolute path of the disc image to extract
 * @param outdir The absolute path of the output folder dumped to
 * @param expect_ids An array of accepted disc IDs. If NULL, skips disc ID check.
 * @param num_ids The number of IDs passed into expect_ids. If expect_ids is NULL, this value is ignored.
 * @param log A log function pointer. If NULL, logs write directly to stream.
 * @param userdata Data passed in to the log function
 * @returns A SiphonError with the result of the extraction. 0 means it completed successfully.
 */
SiphonError siphon_disc_extract(
    const char* image,
    const char* outdir,
    const char* const* expect_ids,
    size_t num_ids,
    SiphonLogFn log,
    void* userdata
);

/**
 * @brief Reads a single file from a disc image into memory
 *
 * Extracts exactly one file by its path relative to the disc root.
 * The caller owns the returned buffer and must free() it.
 *
 * @param image The absolute path of the disc image to read from
 * @param file_path The path of the file inside the disc (e.g. "zelda.rel" or "rel/d_a_player.rel")
 * @param out_data Pointer to receive the allocated buffer containing the file data
 * @param out_size Pointer to receive the size of the file in bytes
 * @param log A log function pointer. If NULL, logs write directly to stream.
 * @param userdata Data passed in to the log function
 * @returns A SiphonError with the result of the read. 0 means it completed successfully.
 *          Returns SIPHON_ERR_NOT_FOUND if the file does not exist in the disc.
 */
SiphonError siphon_disc_read_file(
    const char* image,
    const char* file_path,
    void** out_data,
    size_t* out_size,
    SiphonLogFn log,
    void* userdata
);

/**
 * @brief Extracts all files from a GC/RARC archive to the output directory
 *
 * @param archive The absolute path of the archive file to extract
 * @param outdir The absolute path of the output folder dumped to
 * @param log A log function pointer. If NULL, logs write directly to stream.
 * @param userdata Data passed in to the log function
 * @returns A SiphonError with the result of the extraction. 0 means it completed successfully.
 */
SiphonError siphon_arc_extract(
    const char* archive,
    const char* outdir,
    SiphonLogFn log,
    void* userdata
);

/**
 * @brief Lists the file entries contained in a GC/RARC archive
 *
 * Logs each file entry's name via the provided log function, skipping directory entries
 *
 * @param archive The absolute path of the archive file to list
 * @param log A log function pointer. If NULL, logs write directly to stream.
 * @param userdata Data passed in to the log function
 * @returns A SiphonError with the result of the listing. 0 means it completed successfully.
 */
SiphonError siphon_arc_list(
    const char* archive,
    SiphonLogFn log,
    void* userdata
);

/**
 * @brief Copies a single named file out of a GC/RARC archive to disk
 *
 * @param archive The absolute path of the archive file to read from
 * @param inner The exact name of the file entry inside the archive to extract
 * @param out_path The absolute path to write the extracted file to
 * @param log A log function pointer. If NULL, logs write directly to stream.
 * @param userdata Data passed in to the log function
 * @returns A SiphonError with the result of the copy. 0 means it completed successfully.
 *          Returns SIPHON_ERR_NOT_FOUND if no matching file entry exists in the archive.
 */
SiphonError siphon_arc_copy(
    const char* archive,
    const char* inner,
    const char* out_path,
    SiphonLogFn log,
    void* userdata
);

/**
 * @brief Decompresses a Yaz0-compressed file, writing the result to disk
 *
 * If the input file is not actually Yaz0-compressed, its contents are
 * copied through to the output path unchanged.
 *
 * @param in The absolute path of the input file to decompress
 * @param out The absolute path to write the decompressed data to
 * @param log A log function pointer. If NULL, logs write directly to stream.
 * @param userdata Data passed in to the log function
 * @returns A SiphonError with the result of the decompression. 0 means it completed successfully.
 */
SiphonError siphon_yaz0_decompress_file(
    const char* in,
    const char* out,
    SiphonLogFn log,
    void* userdata
);

/**
 * @brief Siphon Disc Handle
 *
 */
typedef struct SiphonDisc SiphonDisc;

/**
 * @brief Siphon entry (file + folder) callback
 *
 * @param data Data passed in to the callback
 * @param path File path path
 * @param size File size in bytes (0 for folder)
 * @param is_dir 1 if the entry is a folder
 */
typedef void (*SiphonEntryFn)(void* data, int index, const char* path, size_t size, int is_dir);

/**
 * @brief Opens a disc image and returns a disc handle
 *
 * @param image The path to the disc image
 * @param out A pointer to receive the handle
 * @returns 0 if the disc opened successfuly. A SiphonError otherwise.
 */
SiphonError siphon_disc_open(const char* image, SiphonDisc** out);

/**
 * @brief Opens a Wii U disc image with keys.txt and returns a disc handle
 *
 * @param image The path to the Wii U disc image
 * @param keys_path Path to keys.txt
 * @param out A pointer to receive the handle
 * @returns 0 if the disc opened successfully. A SiphonError otherwise.
 */
SiphonError siphon_disc_open_wiiu(const char* image, const char* keys_path, SiphonDisc** out);

/**
 * @brief Closes a disc handle
 *
 * @param disc The handle to close
 */
void siphon_disc_close(SiphonDisc* disc);

/**
 * @brief Walks the disc file table, calling a callback for each entry
 *
 * @param disc A disc handle
 * @param on_entry One callback per siphon entry
 * @param data Data passed in to the callback
 * @returns 0 if the disc closed successfuly. A SiphonError otherwise.
 */
SiphonError siphon_disc_list(SiphonDisc* disc, SiphonEntryFn on_entry, void* data);

/**
 * @brief Reads a file from an opened disc into memory
 *
 * @param disc A handle returned by siphon_disc_open
 * @param path The path of the file inside the disc
 * @param out_data The file's data
 * @param out_size Files sizes in bytes
 * @returns 0 if the file opened successfuly. A SiphonError otherwise.
 */
SiphonError siphon_disc_read(SiphonDisc* disc, const char* path, void** out_data, size_t* out_size);

/**
 * @brief Reads a byte range from an FST entry into a caller-owned buffer
 *
 * @param disc A handle returned by siphon_disc_open
 * @param index The entry index reported by siphon_disc_list
 * @param offset Byte offset within the file
 * @param buf Destination buffer
 * @param size Number of bytes to read
 * @returns 0 on success, or a SiphonError otherwise.
 */
SiphonError siphon_disc_read_range(SiphonDisc* disc, int index, uint64_t offset, void* buf, size_t size);

/**
 * @brief Extracts a Wii U disc image to the output directory
 *
 * @param image The absolute path of the disc image to extract
 * @param outdir The absolute path of the output folder dumped to
 * @param keys_path Path to a keys.txt.
 * @param log A log function pointer. If NULL, logs write directly to stream.
 * @param userdata Data passed in to the log function
 * @returns A SiphonError with the result of the extraction. 0 means it completed successfully.
 */
SiphonError siphon_wiiu_extract(
    const char* image,
    const char* outdir,
    const char* keys_path,
    SiphonLogFn log,
    void* userdata
);

#ifdef __cplusplus
}
#endif

#endif
