cdef extern from "stdint.h":
    ctypedef unsigned int uint64_t
    ctypedef unsigned int uint32_t
    ctypedef unsigned int uint16_t
    ctypedef long long int64_t

cdef extern from "../vendor/zlib/zlib.h":
    ctypedef struct z_stream:
        pass

cdef extern from "../vendor/zstd/lib/zstd.h":
    ctypedef struct ZSTD_CCtx:
        pass

    ctypedef struct ZSTD_DCtx:
        pass

    size_t ZSTD_freeDCtx(ZSTD_DCtx* dctx)

cdef extern from "../src/mscompress.h":
    int TRUE
    int FALSE
    int _ZSTD_compression_
    int ZLIB_SIZE_OFFSET
    int _32f_
    int _64d_
    
    ctypedef void (*Algo)(void*)
    ctypedef Algo (*Algo_ptr)()

    ctypedef void (*decode_fun)(z_stream *, char *, size_t, char **, size_t *, data_block_t *)
    ctypedef decode_fun (*decode_fun_ptr)()

    ctypedef void (*encode_fun)(z_stream *, char **, size_t, char *, size_t *)
    ctypedef encode_fun (*encode_fun_ptr)()

    ctypedef void* (*compression_fun)(ZSTD_CCtx* , void* , size_t , size_t* , int )
    ctypedef compression_fun (*compression_fun_ptr)()

    ctypedef void* (*decompression_fun)(ZSTD_DCtx *, void *, size_t , size_t )
    ctypedef decompression_fun (*decompression_fun_ptr)()

    ctypedef struct Arguments:
        int threads
        char* mz_lossy
        char* int_lossy
        long blocksize
        float mz_scale_factor
        float int_scale_factor
        int target_xml_format
        int target_mz_format
        int target_inten_format
        int zstd_compression_level
        int shuffle
        int shuffle_explicit
    
    ctypedef struct data_block_t:
        char* mem
        size_t size
        size_t max_size
    
    ctypedef struct block_len_t:
        size_t original_size
        size_t compressed_size
        block_len_t* next

        char* cache

        char* encoded_cache
        uint32_t encoded_cache_fmt
        uint64_t encoded_cache_len
        size_t* encoded_cache_lens

    ctypedef struct block_len_queue_t:
        block_len_t* head
        block_len_t* tail

        int populated

    # Opaque to Cython — manipulated only via the C functions below.
    ctypedef struct block_lru_t:
        pass

    ctypedef struct data_format_t:
        uint32_t source_mz_fmt
        uint32_t source_inten_fmt
        uint32_t source_compression
        uint32_t source_total_spec

        uint32_t target_xml_format
        uint32_t target_mz_format
        uint32_t target_inten_format

        decode_fun decode_source_compression_mz_fun
        decode_fun decode_source_compression_inten_fun
        encode_fun encode_source_compression_mz_fun
        encode_fun encode_source_compression_inten_fun

        decompression_fun xml_decompression_fun
        Algo target_mz_fun
        Algo target_inten_fun
        float mz_scale_factor
        float int_scale_factor

    ctypedef struct data_positions_t:
        uint64_t* start_positions
        uint64_t* end_positions
        int total_spec
    
    ctypedef struct division_t:
        data_positions_t* spectra
        data_positions_t* xml
        data_positions_t* mz
        data_positions_t* inten

        uint64_t size

        uint32_t* scans
        uint16_t* ms_levels
        float* ret_times

    ctypedef struct divisions_t:
        division_t** divisions
        int n_divisions
    
    ctypedef struct footer_t:
        uint64_t xml_pos
        uint64_t mz_binary_pos
        uint64_t inten_binary_pos
        uint64_t xml_blk_pos
        uint64_t mz_binary_blk_pos
        uint64_t inten_binary_blk_pos
        uint64_t divisions_t_pos
        size_t num_spectra
        uint64_t original_filesize
        int n_divisions
        int magic_tag
        int mz_fmt
        int inten_fmt

    int verbose
    int _get_num_threads "get_num_threads"()
    int _open_input_file "open_input_file"(char* input_path)
    int _open_output_file "open_output_file"(char* path, int overwrite)
    int _close_file "close_file"(int fd)
    int _remove_mapping "remove_mapping"(void* addr, size_t length)
    int _flush "flush"(int fd) nogil
    size_t _get_filesize "get_filesize"(char* path)
    void* _get_mapping "get_mapping"(int fd)
    void* _get_mapping_range "get_mapping_range"(int fd, int64_t offset, size_t length, size_t* out_pad, size_t* out_map_length)
    int _find_tar_entry "find_tar_entry"(int fd, const char* name, int64_t* out_offset, size_t* out_size)
    int _determine_filetype "determine_filetype"(void* input_map, size_t input_length)

    data_format_t* _pattern_detect "pattern_detect"(char* input_map)
    data_format_t* _get_header_df "get_header_df"(void* input_map)

    division_t* _scan_mzml "scan_mzml"(char* input_map, data_format_t* df, long end, int flags)
    long _determine_n_divisions "determine_n_divisions"(long filesize, long blocksize)
    divisions_t* _create_divisions "create_divisions"(division_t* div, long n_divisions)
    long _get_division_size_max "get_division_size_max"(divisions_t* divisions)
    int _set_compress_runtime_variables "set_compress_runtime_variables"(Arguments* args, data_format_t* df)
    int _set_decompress_runtime_variables "set_decompress_runtime_variables"(data_format_t* df, footer_t* msz_footer)
    data_block_t* _alloc_data_block "alloc_data_block"(size_t max_size)
    void _dealloc_data_block "dealloc_data_block"(data_block_t* db)
    z_stream* _alloc_z_stream "alloc_z_stream"()
    void _dealloc_z_stream "dealloc_z_stream"(z_stream* z)
    z_stream* _alloc_z_stream_inflate "alloc_z_stream_inflate"()
    void _dealloc_z_stream_inflate "dealloc_z_stream_inflate"(z_stream* z)
    ZSTD_CCtx* _alloc_cctx "alloc_cctx"()
    ZSTD_DCtx* _alloc_dctx "alloc_dctx"()
    void _dealloc_block_len_queue "dealloc_block_len_queue"(block_len_queue_t* queue)
    void _dealloc_df "dealloc_df"(data_format_t* df)
    void _dealloc_division "dealloc_division"(division_t* div)
    void _dealloc_divisions "dealloc_divisions"(divisions_t* divisions)
    void _dealloc_read_divisions "dealloc_read_divisions"(divisions_t* divisions)

    footer_t* _read_footer "read_footer"(void* input_map, long filesize)
    int _msz_read_version "msz_read_version"(void* input_map, long filesize, int* major, int* minor)
    const char* MIN_SUPPORT
    const char* MAX_SUPPORT
    divisions_t* _read_divisions "read_divisions"(void* input_map, long position, int n_divisions)
    division_t* _flatten_divisions "flatten_divisions"(divisions_t* divisions)
    block_len_queue_t* _read_block_len_queue "read_block_len_queue"(void* input_map, long offset, long end)
    block_len_t* _get_block_by_index "get_block_by_index"(block_len_queue_t* queue, int index)
    void* _decmp_block "decmp_block"(decompression_fun decompress_fun, ZSTD_DCtx* dctx, void* input_map, long offset, block_len_t* blk)

    char* _extract_spectrum_mz "extract_spectrum_mz"(char* input_map, ZSTD_DCtx* dctx, data_format_t* df, block_len_queue_t* _mz_binary_block_lens, long mz_binary_blk_pos, divisions_t* divisions, long index, size_t* out_len, int encode, block_lru_t* lru)
    char* _extract_spectrum_inten "extract_spectrum_inten"(char* input_map, ZSTD_DCtx* dctx, data_format_t* df, block_len_queue_t* _inten_binary_block_lens, long inten_binary_blk_pos, divisions_t* divisions, long index, size_t* out_len, int encode, block_lru_t* lru)
    char* _extract_spectra "extract_spectra"(char* input_map, ZSTD_DCtx* dctx, data_format_t* df, block_len_queue_t* _xml_block_lens, block_len_queue_t* _mz_binary_block_lens, block_len_queue_t* _inten_binary_block_lens, long xml_pos, long mz_pos, long inten_pos, int mz_fmt, int inten_fmt, divisions_t* divisions, long index, size_t* out_len, block_lru_t* lru)

    block_lru_t* _alloc_block_lru "alloc_block_lru"(size_t cap_bytes)
    void _dealloc_block_lru "dealloc_block_lru"(block_lru_t* lru)
    void _lru_remove_queue_blocks "lru_remove_queue_blocks"(block_lru_t* lru, block_len_queue_t* queue)
    void _lru_evict_all "lru_evict_all"(block_lru_t* lru)
    size_t _block_cache_usage "block_cache_usage"(block_lru_t* lru)
    size_t _block_cache_cap "block_cache_cap"(block_lru_t* lru)
    char* _extract_mzml_header "extract_mzml_header"(char* blk, division_t* first_division, size_t* out_len)
    char* _extract_mzml_footer "extract_mzml_footer"(char* blk, divisions_t* divisions, size_t* out_len)
    # `nogil` allows these to be called from `with nogil:` blocks in the streaming
    # methods, which release the GIL to prevent pipe deadlocks between writer/reader threads.
    void _extract_msz "extract_msz"(char* input_map, size_t input_filesize, long* indicies, long indicies_length, uint32_t* scans, long scans_length, uint16_t ms_level, int output_fd) nogil
    int _compress_mzml "compress_mzml"(char* input_map, size_t input_filesize, Arguments* arguments, data_format_t* df, divisions_t* divisions, int output_fd) nogil
    int _decompress_msz "decompress_msz"(char* input_map, size_t input_filesize, Arguments* arguments, int fd) nogil

    # Batch (.mszx v2) writer — the same incremental API the C CLI drives, so
    # archives written from Python are byte-identical to the CLI's. `add_mzml`
    # is `nogil` because it runs the whole multi-threaded compressor for one
    # entry; holding the GIL across it would serialize callers needlessly.
    ctypedef struct batch_writer_t:
        pass
    batch_writer_t* _batch_writer_open "batch_writer_open"(const char* out_path, int overwrite)
    int _batch_writer_add_mzml "batch_writer_add_mzml"(batch_writer_t* w, const char* entry_name, const char* src_name, void* mapping, size_t filesize, Arguments* args) nogil
    int _batch_writer_add_annotation "batch_writer_add_annotation"(batch_writer_t* w, int entry_index, const char* archive_name, const void* data, size_t length, const char* fmt, int compressed, int64_t num_records)
    int _batch_writer_set_join_key "batch_writer_set_join_key"(batch_writer_t* w, int entry_index, const char* join_key)
    int _batch_writer_set_description "batch_writer_set_description"(batch_writer_t* w, const char* description)
    int _batch_writer_set_extra_json "batch_writer_set_extra_json"(batch_writer_t* w, const char* extra_json)
    int _batch_writer_set_index "batch_writer_set_index"(batch_writer_t* w, int enabled)
    int _batch_writer_finish "batch_writer_finish"(batch_writer_t* w)
    void _batch_writer_abort "batch_writer_abort"(batch_writer_t* w)
    void _extract_mzml_filtered "extract_mzml_filtered"(char* input_map, size_t input_filesize, long* indicies, long indicies_length, uint32_t* scans, long scans_length, uint16_t ms_level, division_t* division, int output_fd) nogil

    int TARGET_MZ
    int TARGET_INT

    ctypedef struct algo_info_t:
        const char* name
        int type
        int target
        const char* description
        float default_mz_scale
        float default_int_scale
        int experimental

    const algo_info_t algo_registry[]
    const int algo_registry_size

    int _validate_args "validate_args"(Arguments* args, char* err_buf, size_t err_buf_size)

    # Logging
    ctypedef enum msz_log_level_t:
        MSZ_LOG_DEBUG
        MSZ_LOG_INFO
        MSZ_LOG_WARN
        MSZ_LOG_ERROR

    ctypedef struct msz_log_record_t:
        msz_log_level_t level
        const char* file
        int line
        const char* func
        const char* message

    ctypedef void (*msz_log_handler_t)(const msz_log_record_t* rec, void* user)

    void _msz_default_log_handler "msz_default_log_handler"(const msz_log_record_t* rec, void* user)
    void _msz_set_log_handler "msz_set_log_handler"(msz_log_handler_t handler, void* user)
