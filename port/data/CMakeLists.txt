# port/data: the disc VFS (vfs.c) and its ISO9660 backend, the libcdvd host
# layer the game's fumi/ios/cdvd.c and seki/src/FileManager.c call, the SIF
# host layer (no IOP reboot, no IRX modules, RPC to host servers) and the
# IOP RAM stand-in.
# miniz (MIT, port/third_party/miniz, docs/THIRD_PARTY.md): the ZIP
# reader and writer behind the extracted archive (archive.c, extract.c).
# Third-party code: upstream's split sources as released (plus the
# miniz_export.h its build would generate), warnings off; the
# zlib-compatible names are left out so nothing can clash with a system zlib.
set(_miniz "${CMAKE_SOURCE_DIR}/port/third_party/miniz")
add_library(ico_miniz STATIC "${_miniz}/miniz.c" "${_miniz}/miniz_tdef.c"
                             "${_miniz}/miniz_tinfl.c" "${_miniz}/miniz_zip.c")
target_include_directories(ico_miniz PUBLIC "${CMAKE_SOURCE_DIR}/port/third_party/miniz")
target_compile_definitions(ico_miniz PUBLIC MINIZ_NO_ZLIB_COMPATIBLE_NAMES=1)
target_compile_options(ico_miniz PRIVATE -w)

# libchdr (BSD-3-Clause): reads .chd disc images, the compressed form
# PCSX2 users keep their discs in (iso9660.c). tools/fetch_deps.sh installs
# the source tree (tools/toolchain/deps/libchdr); it is compiled here with
# each preset's own compiler, statically, with the decoders it bundles
# (LZMA, miniz for Deflate, zstd, dr_flac), so the program needs no system
# zlib or zstd (package_linux.sh's NEEDED allow-list has neither). Its
# options are upstream's defaults (raw CD sectors and subcode decoded, block
# CRCs checked). Its miniz is a second copy beside ico_miniz with the same
# function names, so chdr_miniz_names.h, forced into every one of its
# files, gives that copy's exported functions a chdr_ prefix; its LZMA is
# already prefixed (CHDR_) and nothing else in the port defines zstd's or
# libchdr's names.
set(ICO_LIBCHDR_DIR "${ICO_DEPS_DIR}/libchdr" CACHE PATH "libchdr source tree (tools/fetch_deps.sh)")
if(NOT EXISTS "${ICO_LIBCHDR_DIR}/include/libchdr/chd.h")
    message(FATAL_ERROR "port/data needs libchdr at ${ICO_LIBCHDR_DIR}: run tools/fetch_deps.sh")
endif()
set(_chdr "${ICO_LIBCHDR_DIR}")
add_library(ico_libchdr STATIC
    ${_chdr}/src/libchdr_bitstream.c
    ${_chdr}/src/libchdr_cdrom.c
    ${_chdr}/src/libchdr_chd.c
    ${_chdr}/src/libchdr_codec_cdfl.c
    ${_chdr}/src/libchdr_codec_cdlz.c
    ${_chdr}/src/libchdr_codec_cdzl.c
    ${_chdr}/src/libchdr_codec_cdzs.c
    ${_chdr}/src/libchdr_codec_flac.c
    ${_chdr}/src/libchdr_codec_huff.c
    ${_chdr}/src/libchdr_codec_lzma.c
    ${_chdr}/src/libchdr_codec_zlib.c
    ${_chdr}/src/libchdr_codec_zstd.c
    ${_chdr}/src/libchdr_flac.c
    ${_chdr}/src/libchdr_huffman.c
    ${_chdr}/deps/lzma-25.01/src/LzmaDec.c
    ${_chdr}/deps/miniz-3.1.1/miniz.c
    ${_chdr}/deps/zstd-1.5.7/zstddeclib.c)
target_include_directories(ico_libchdr PUBLIC "${_chdr}/include")
# miniz as upstream's deps/miniz-3.1.1/CMakeLists.txt builds it: inflate only
target_compile_definitions(ico_libchdr PRIVATE MINIZ_NO_ARCHIVE_APIS MINIZ_NO_DEFLATE_APIS
                                               MINIZ_NO_STDIO MINIZ_NO_TIME)
target_compile_options(ico_libchdr PRIVATE
    "SHELL:-include \"${CMAKE_CURRENT_SOURCE_DIR}/chdr_miniz_names.h\"")
# third-party code: its own warnings are not ours to fix
target_compile_options(ico_libchdr PRIVATE -w)
set_target_properties(ico_libchdr PROPERTIES POSITION_INDEPENDENT_CODE ON)

# ico_json: json.h's RFC 8259 reader, no dependencies; read
# by archive.c (meta.json) and port/render's glTF loader.
add_library(ico_json STATIC json.c)
target_include_directories(ico_json PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_compile_options(ico_json PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})

# json_test: numbers (signs, fractions, exponents, the integer views),
# nesting and the depth limit, escapes, malformed input (CPU only).
add_executable(json_test test/json_test.c)
target_compile_options(json_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_link_libraries(json_test PRIVATE ico_json)
if(ICO_RUN_TESTS)
    add_test(NAME json COMMAND json_test)
endif()

# archive.c is the VFS backend over ico.o2r; extract.c the first-run
# extractor that writes it (it calls host_config.c's SHA-1, which ico_pc and
# archive_test compile).
add_library(ico_port_data STATIC
    archive.c
    cdvd_host.c
    df_pack.c
    discs.c
    early_disc.c
    extract.c
    iop_ram.c
    iso9660.c
    sif_host.c
    sifdev_host.c
    vfs.c)
# port/platform is searched for host_loop.h (the vsync
# callback list cdvd_host.c registers with when it exists).
target_include_directories(ico_port_data
    PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}"
    PRIVATE "${ICO_COMPAT_DIR}" "${CMAKE_SOURCE_DIR}/port/platform")
target_compile_options(ico_port_data PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
# cdvd_host.c registers with ico_platform's host loop. Tests that drive the
# vsync themselves define ico_host_on_vsync_register and pull nothing from it.
target_link_libraries(ico_port_data INTERFACE ico_platform)
target_link_libraries(ico_port_data INTERFACE ico_miniz)
# vfs.c's per-mount mutex and cdvd_host.c's disc reader thread
# (port/platform/ico_thread.h); cdvd_host.c's start line names the game
# data's drive (port/platform/host_fs.h ico_host_drive_kind)
target_link_libraries(ico_port_data PRIVATE ico_thread ico_host_fs)
target_link_libraries(ico_port_data PRIVATE ico_libchdr)
target_link_libraries(ico_port_data PUBLIC ico_json)
target_include_directories(ico_port_data PRIVATE "${CMAKE_SOURCE_DIR}/port/third_party/miniz")
target_compile_definitions(ico_port_data PRIVATE MINIZ_NO_ZLIB_COMPATIBLE_NAMES=1)

if(TARGET ico_pc)
    target_link_libraries(ico_pc PRIVATE ico_port_data)
endif()

# (host_config.c: the SHA-1 extract.c's ico_extract_image_sha1 hashes with,
# for the `same` mode)
add_executable(vfs_test test/vfs_test.c ../platform/host_config.c)
target_include_directories(vfs_test PRIVATE "${ICO_COMPAT_DIR}" "${CMAKE_SOURCE_DIR}/port/platform")
target_compile_options(vfs_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_link_libraries(vfs_test PRIVATE ico_port_data)
if(ICO_RUN_TESTS)
    # a synthetic image built by the test: runs everywhere, no disc needed
    add_test(NAME vfs_synthetic COMMAND vfs_test synth "${CMAKE_CURRENT_BINARY_DIR}")
    # the user's disc, read at run time; skipped (77) when it is absent
    add_test(NAME vfs_disc COMMAND vfs_test disc "${ICO_DISC_IMAGE}")
    set_tests_properties(vfs_disc PROPERTIES SKIP_RETURN_CODE 77)
    # the Japanese disc (a CD): its .iso, then a raw MODE2/2352 .bin on its
    # own (what Android's picker hands over), the .cue naming it and a CD
    # .chd made from the .cue (skipped without chdman), each against the
    # .iso (vfs_test same); the .bin and .cue are made from the .iso at test
    # time into the build folder (test/make_raw_cd.py, kept for the next run)
    add_test(NAME vfs_disc_jpn COMMAND vfs_test disc "${ICO_DISC_IMAGE_JPN}" jpn)
    set_tests_properties(vfs_disc_jpn PROPERTIES SKIP_RETURN_CODE 77)
    # the Korean disc (a DVD, as the European one): its .iso only, with its
    # DATA.DF 153600 sectors after the directory's LSN (archive.h
    # df_lsn_shift); the CD bin/cue/chd twins do not apply
    add_test(NAME vfs_disc_kor COMMAND vfs_test disc "${ICO_DISC_IMAGE_KOR}" kor)
    set_tests_properties(vfs_disc_kor PROPERTIES SKIP_RETURN_CODE 77)
    # the Asian disc (a DVD, as the Korean one): its .iso only, with its DATA.DF
    # 153600 sectors after the directory's LSN as the Korean disc's
    add_test(NAME vfs_disc_cn COMMAND vfs_test disc "${ICO_DISC_IMAGE_CN}" cn)
    set_tests_properties(vfs_disc_cn PROPERTIES SKIP_RETURN_CODE 77)
    add_test(NAME vfs_disc_chn COMMAND vfs_test disc "${ICO_DISC_IMAGE_CHN}" chn)
    set_tests_properties(vfs_disc_chn PROPERTIES SKIP_RETURN_CODE 77)
    set(_ico_raw_python "${Python3_EXECUTABLE}")
    if(NOT _ico_raw_python)
        find_program(_ico_raw_python NAMES python3 python)
    endif()
    if(_ico_raw_python)
        foreach(kind bin cue chd)
            add_test(NAME vfs_disc_jpn_${kind}
                     COMMAND "${CMAKE_COMMAND}" "-DPYTHON=${_ico_raw_python}"
                             "-DHELPER=${CMAKE_CURRENT_SOURCE_DIR}/test/make_raw_cd.py"
                             "-DVFS_TEST=$<TARGET_FILE:vfs_test>" "-DISO=${ICO_DISC_IMAGE_JPN}"
                             "-DDIR=${CMAKE_CURRENT_BINARY_DIR}/disc_jpn_raw" -DNAME=Ico_JPN
                             -DSLUG=jpn -DKIND=${kind}
                             -P "${CMAKE_CURRENT_SOURCE_DIR}/test/disc_raw_test.cmake")
            # one maker of the shared .bin at a time
            set_tests_properties(vfs_disc_jpn_${kind} PROPERTIES SKIP_REGULAR_EXPRESSION "SKIPPED"
                                 RESOURCE_LOCK ico_disc_jpn_raw TIMEOUT 900)
        endforeach()
    endif()
endif()

# cdvd_host_test: the disc reader (cdvd_host.c) over a fake backend whose
# reads sleep and note their thread: a read on the thread completes at the
# next vsync and never before it, sceCdSync from the host context, the
# errors final when busy clears, sceCdBreak (the read finished, ABORT,
# nothing written after), the read-ahead's hits, misses and end clamp, the
# stream's hits, the idle gate, a reset with a read on the thread, the sync
# reader; no disc needed (host_config.c as vfs_test links it)
add_executable(cdvd_host_test test/cdvd_host_test.c ../platform/host_config.c)
target_include_directories(cdvd_host_test PRIVATE "${ICO_COMPAT_DIR}"
                                                  "${CMAKE_SOURCE_DIR}/port/platform")
target_compile_options(cdvd_host_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_link_libraries(cdvd_host_test PRIVATE ico_port_data ico_thread)
if(ICO_RUN_TESTS)
    add_test(NAME cdvd_host COMMAND cdvd_host_test)
endif()

# early_disc_test: the one mount the start-up screen's readers share
# (early_disc.h) through fakes of the mount, the unmount and the game's own
# mount: the game's mount shared, one early mount for two readers, let go
# once at the last release after the game's mount (either order), a failure
# tried once, the run's end (CPU only, no disc; well under 0.1 s)
add_executable(early_disc_test test/early_disc_test.c)
target_compile_options(early_disc_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_link_libraries(early_disc_test PRIVATE ico_port_data)
if(ICO_RUN_TESTS)
    add_test(NAME early_disc COMMAND early_disc_test)
endif()

# df_index_test: df_pack.h's index of its own (IcoDfIndex, what the texture
# export reads the disc with off the game thread) against the global one
# over a second mount of the user's disc: the directory, the members, a
# member's bytes, a pack read in one pass and a stopped one, and the global
# index untouched; skipped (77) without the disc.
add_executable(df_index_test test/df_index_test.c)
target_compile_options(df_index_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_link_libraries(df_index_test PRIVATE ico_port_data)
if(ICO_RUN_TESTS)
    add_test(NAME df_index_disc COMMAND df_index_test "${ICO_DISC_IMAGE}")
    set_tests_properties(df_index_disc PROPERTIES SKIP_RETURN_CODE 77)
endif()

# The archive: extraction into
# a temporary archive and mount, compared with the ISO backend. `synth` uses
# vfs_test's synthetic image and runs everywhere; `disc` reads the user's
# image and is skipped (77) without it; `shift` is a synthetic image whose
# DATA.DF lies df_lsn_shift sectors after its directory entry.
add_executable(archive_test test/archive_test.c ../platform/host_config.c)
target_include_directories(archive_test PRIVATE "${ICO_COMPAT_DIR}"
                           "${CMAKE_SOURCE_DIR}/port/platform")
target_compile_options(archive_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_link_libraries(archive_test PRIVATE ico_port_data)
if(ICO_RUN_TESTS)
    add_test(NAME archive_synthetic COMMAND archive_test synth "${CMAKE_CURRENT_BINARY_DIR}")
    # a DATA.DF listed df_lsn_shift sectors before its archive (the Korean
    # disc's layout) in a synthetic image: no disc needed
    add_test(NAME archive_shift COMMAND archive_test shift "${CMAKE_CURRENT_BINARY_DIR}")
    # a disc whose BOOT2 is a menu and whose game is a folder (the June 2001
    # magazine demo's layout) in a synthetic image, with a row of the test's
    add_test(NAME archive_subfolder COMMAND archive_test sub "${CMAKE_CURRENT_BINARY_DIR}")
    add_test(NAME archive_disc COMMAND archive_test disc "${ICO_DISC_IMAGE}"
                                       "${CMAKE_CURRENT_BINARY_DIR}")
    set_tests_properties(archive_disc PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 600)
    add_test(NAME archive_disc_jpn COMMAND archive_test disc "${ICO_DISC_IMAGE_JPN}"
                                           "${CMAKE_CURRENT_BINARY_DIR}" jpn)
    set_tests_properties(archive_disc_jpn PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 600)
    add_test(NAME archive_disc_kor COMMAND archive_test disc "${ICO_DISC_IMAGE_KOR}"
                                           "${CMAKE_CURRENT_BINARY_DIR}" kor)
    set_tests_properties(archive_disc_kor PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 900)
    # the Japanese DATA.DF manifest discs.c holds, against the image
    # (regenerate with `archive_test manifest --region jpn <iso>`)
    add_test(NAME archive_manifest_jpn
             COMMAND archive_test manifest-check jpn "${ICO_DISC_IMAGE_JPN}"
                     "${CMAKE_CURRENT_SOURCE_DIR}/discs.c")
    set_tests_properties(archive_manifest_jpn PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 300)
    # the Korean one (the shifted DATA.DF's span; computed by
    # docs/port/evidence/data/df_manifest.py, regenerated with
    # `archive_test manifest --region kor <iso>`)
    add_test(NAME archive_manifest_kor
             COMMAND archive_test manifest-check kor "${ICO_DISC_IMAGE_KOR}"
                     "${CMAKE_CURRENT_SOURCE_DIR}/discs.c")
    set_tests_properties(archive_manifest_kor PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 600)
    # the North American disc, the August 2001 preview disc, the June 2001
    # magazine demo (whose game is the image's CUS97113 folder) and the Asian
    # disc (a DVD with the Korean disc's shifted DATA.DF; its manifest is
    # computed by docs/port/evidence/data/df_manifest.py): each disc extracted and
    # checked, and the DATA.DF manifest discs.c holds for it
    foreach(_slug ntsc aug6 jun26 cn chn)
        string(TOUPPER "${_slug}" _up)
        add_test(NAME archive_disc_${_slug} COMMAND archive_test disc "${ICO_DISC_IMAGE_${_up}}"
                                                    "${CMAKE_CURRENT_BINARY_DIR}" ${_slug})
        set_tests_properties(archive_disc_${_slug} PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 900)
        add_test(NAME archive_manifest_${_slug}
                 COMMAND archive_test manifest-check ${_slug} "${ICO_DISC_IMAGE_${_up}}"
                         "${CMAKE_CURRENT_SOURCE_DIR}/discs.c")
        set_tests_properties(archive_manifest_${_slug} PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 600)
    endforeach()
endif()

# iso_import_test: the Android first start's copy of the
# chosen disc image (port/platform/android/iso_import.c), on Linux with SDL's
# memory streams for the content:// one: the copy byte for byte with its
# progress, a cancel leaving nothing, a write failure's reason, the space
# arithmetic, the 4.4 GB demo's boxes in each language. The Linux window build only; SDL3 is found after this
# directory (port/rhi), so the target is made at the end of the configure.
function(_ico_data_iso_import_test)
    if(NOT TARGET SDL3::SDL3-shared)
        return()
    endif()
    # the native string tables (port/ui, plain data): the boxes' words in each language;
    # port/ui's "strings.h" by -iquote, so <strings.h> stays the C library's
    set(_iso_import_tables)
    foreach(_lang en fr de it es ja ko zh zh_cn)
        list(APPEND _iso_import_tables "${CMAKE_SOURCE_DIR}/port/ui/strings_${_lang}.c")
    endforeach()
    add_executable(iso_import_test "${CMAKE_SOURCE_DIR}/port/data/test/iso_import_test.c"
                                   "${CMAKE_SOURCE_DIR}/port/platform/android/iso_import.c"
                                   ${_iso_import_tables})
    target_include_directories(iso_import_test PRIVATE "${CMAKE_SOURCE_DIR}/port/data"
                               "${CMAKE_SOURCE_DIR}/port/platform/android")
    target_compile_options(iso_import_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS}
                           "SHELL:-iquote ${CMAKE_SOURCE_DIR}/port/ui")
    target_link_libraries(iso_import_test PRIVATE SDL3::SDL3-shared)
    add_test(NAME iso_import COMMAND iso_import_test "${CMAKE_BINARY_DIR}/port/data")
endfunction()
if(NOT ICO_HEADLESS AND CMAKE_SYSTEM_NAME STREQUAL "Linux" AND NOT CMAKE_CROSSCOMPILING)
    cmake_language(DEFER DIRECTORY "${CMAKE_SOURCE_DIR}" CALL _ico_data_iso_import_test)
endif()

# --- The data tables' runtime loader --
# The game's copy (port/data/tables.c and port/data/gen/) is compiled into
# ico_game by the top-level CMakeLists.txt, which includes
# port/data/gen/tables.cmake (ICO_TABLE_SOURCES, ICO_TABLE_SYMBOLS). Here:
# its tests.
set(ICO_DATA_PYTHON "${Python3_EXECUTABLE}")
if(EXISTS "${CMAKE_SOURCE_DIR}/.venv/bin/python")
    set(ICO_DATA_PYTHON "${CMAKE_SOURCE_DIR}/.venv/bin/python")
endif()
if(ICO_DATA_PYTHON)
    # port/data/gen/ must be what the generator writes from the committed
    # schemas, headers, layouts, symbol lists and manifests, every descriptor
    # set at once (config/regions.txt), with its audit of MotionDef's bit
    # reads. --check never opens an ELF, so this also shows the generated
    # files carry no disc bytes.
    add_test(NAME data_desc_fresh
             COMMAND "${ICO_DATA_PYTHON}" "${CMAKE_SOURCE_DIR}/tools/gen_data_desc.py" --check
             WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}")
    # the USA disc's, the August 2001 disc's, the June 2001 demo's and the Asian disc's sets, each
    # checked alone (written before config/regions.txt listed their rows):
    # port/data/gen/<slug>/ must be what the table with the pending rows up to
    # that slug gives (once the rows land, data_desc_fresh checks them with
    # the others and these check them again)
    foreach(_slug ntsc aug6 jun26 cn chn)
        add_test(NAME data_desc_fresh_${_slug}
                 COMMAND "${ICO_DATA_PYTHON}" "${CMAKE_SOURCE_DIR}/tools/gen_data_desc.py" --check
                         --version ${_slug}
                 WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}")
    endforeach()
    # the record map's rules (extend, drop, default, narrow, a moved
    # bit-field) on a made-up record, with the version-block readers
    add_test(NAME data_map_selftest
             COMMAND "${ICO_DATA_PYTHON}" "${CMAKE_SOURCE_DIR}/tools/gen_ee_layout.py" --selftest
             WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}")
    # each other disc's config/ee_layout.<slug>.txt must be what its recorded
    # upstream revision gives (exit 0 with a note when that revision is not in
    # the clone)
    foreach(_slug jpn kor ntsc aug6 jun26 cn chn)
        add_test(NAME ee_layout_fresh_${_slug}
                 COMMAND "${ICO_DATA_PYTHON}" "${CMAKE_SOURCE_DIR}/tools/gen_ee_layout.py"
                         --version ${_slug} --check
                 WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}")
    endforeach()
endif()

# The reference: the PS2 build's tables, written by tools/gen_data_c.py from
# the user's base ELF (never committed) and compiled under renamed symbols
# (ico_ref_<name>), against which tables_test compares every byte the loader
# writes. With the Japanese or Korean ELF too, a reference per disc
# (ico_ref_<slug>_<name>, gen_data_c.py --version <slug>) of that disc's tables
# in the PAL record's form (config/ee_layout.<slug>.txt's map, the defaults,
# the bit words permuted), for tables_test --set <slug>. Built only where the
# PAL ELF and pyelftools are present; the game's build needs neither.
set(ICO_BASE_ELF "${CMAKE_SOURCE_DIR}/baserom/pal/baseelf.elf" CACHE FILEPATH
    "The PAL base ELF the loader test's reference tables are written from")
set(ICO_BASE_ELF_JPN "${CMAKE_SOURCE_DIR}/baserom/jpn/baseelf.elf" CACHE FILEPATH
    "The Japanese base ELF the loader test's reference tables are written from")
set(ICO_BASE_ELF_KOR "${CMAKE_SOURCE_DIR}/baserom/kor/baseelf.elf" CACHE FILEPATH
    "The Korean base ELF the loader test's reference tables are written from")
set(ICO_BASE_ELF_NTSC "${CMAKE_SOURCE_DIR}/baserom/ntsc/baseelf.elf" CACHE FILEPATH
    "The North American base ELF the loader test's reference tables are written from")
set(ICO_BASE_ELF_AUG6 "${CMAKE_SOURCE_DIR}/baserom/aug6/baseelf.elf" CACHE FILEPATH
    "The August 2001 preview disc's base ELF the loader test's reference tables are written from")
set(ICO_BASE_ELF_JUN26 "${CMAKE_SOURCE_DIR}/baserom/jun26/baseelf.elf" CACHE FILEPATH
    "The June 2001 magazine demo's base ELF (CUS97113/SCPS_000.00) the loader test's reference tables are written from")
set(ICO_BASE_ELF_CN "${CMAKE_SOURCE_DIR}/baserom/cn/baseelf.elf" CACHE FILEPATH
    "The Asian base ELF (SCPS_550.01) the loader test's reference tables are written from")
set(ICO_BASE_ELF_CHN "${CMAKE_SOURCE_DIR}/baserom/chn/baseelf.elf" CACHE FILEPATH
    "The mainland Chinese base ELF (SCCS_400.05) the loader test's reference tables are written from")
# The members a disc's config/data_members.<slug>.txt lists, and the table
# symbols those rows name (name@offset): each disc's reference writes only
# its own members. The symbols a set lacks (the USA disc has no hint table,
# only the June 2001 demo has its enemy-set tables, the enemy table is
# committed source on the discs merged since 2026-10-24) get a stub
# definition and an absent list (ico_ref[_<slug>]_absent, NULL-terminated)
# so tables_test links against every name of ICO_TABLE_SYMBOLS and checks
# the loader left those host tables zero.
function(ico_disc_members slug out_members out_symbols)
    file(STRINGS "${CMAKE_SOURCE_DIR}/config/data_members.${slug}.txt" _lines
         REGEX "^(data|rodata|sdata)[ \t]")
    set(_names "")
    set(_syms "")
    foreach(_line ${_lines})
        string(REGEX REPLACE "^[a-z]+[ \t]+([^ \t]+).*$" "\\1" _name "${_line}")
        list(APPEND _names "${_name}")
        string(REGEX MATCHALL "[A-Za-z0-9_]+@" _at "${_line}")
        foreach(_a ${_at})
            string(REGEX REPLACE "@$" "" _a "${_a}")
            list(APPEND _syms "${_a}")
        endforeach()
    endforeach()
    list(REMOVE_DUPLICATES _names)
    list(REMOVE_DUPLICATES _syms)
    set(${out_members} ${_names} PARENT_SCOPE)
    set(${out_symbols} ${_syms} PARENT_SCOPE)
endfunction()
# ref[_<slug>]/absent.c: a definition per symbol the set's rows do not name
# and the set's absent list (written at configure, replaced only when it
# changes).
function(ico_ref_absent prefix symbols out)
    set(_text "/* Generated at configure (port/data/CMakeLists.txt): the table symbols this\n")
    string(APPEND _text "   disc's member list does not name, each a stub so tables_test links, and\n")
    string(APPEND _text "   the list tables_test skips (checking the host table stayed zero). */\n\n")
    set(_absent "")
    foreach(_sym ${ICO_TABLE_SYMBOLS})
        if(NOT _sym IN_LIST symbols)
            string(APPEND _text "char ${prefix}${_sym}[4];\n")
            list(APPEND _absent "${_sym}")
        endif()
    endforeach()
    string(APPEND _text "\nconst char *const ${prefix}absent[] = {\n")
    foreach(_sym ${_absent})
        string(APPEND _text "    \"${_sym}\",\n")
    endforeach()
    string(APPEND _text "    0,\n};\n")
    file(WRITE "${out}.tmp" "${_text}")
    configure_file("${out}.tmp" "${out}" COPYONLY)
    file(REMOVE "${out}.tmp")
endfunction()
set(_ico_have_elftools 1)
if(ICO_DATA_PYTHON)
    execute_process(COMMAND "${ICO_DATA_PYTHON}" -c "import elftools"
                    RESULT_VARIABLE _ico_have_elftools OUTPUT_QUIET ERROR_QUIET)
endif()
if(ICO_DATA_PYTHON AND _ico_have_elftools EQUAL 0 AND EXISTS "${ICO_BASE_ELF}")
    set(_gen "${CMAKE_SOURCE_DIR}/tools/gen_data_c.py")
    set(_deps "${_gen}" "${ICO_BASE_ELF}"
        "${CMAKE_SOURCE_DIR}/config/data_schema.pal.txt"
        "${CMAKE_SOURCE_DIR}/config/data_members.pal.txt"
        "${CMAKE_SOURCE_DIR}/config/symbol_addrs.pal.txt"
        "${CMAKE_SOURCE_DIR}/config/symbol_addrs.pal.data.txt")
    set(_refs "")
    ico_disc_members(pal _members_pal _symbols_pal)
    foreach(m ${_members_pal})
        set(out "${CMAKE_CURRENT_BINARY_DIR}/ref/${m}.c")
        add_custom_command(
            OUTPUT "${out}"
            COMMAND "${ICO_DATA_PYTHON}" "${_gen}" --c "${m}" --symbol-map
                    --elf "${ICO_BASE_ELF}" --out "${out}"
            DEPENDS ${_deps}
            WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}"
            COMMENT "Generating reference data table ${m}"
            VERBATIM)
        list(APPEND _refs "${out}")
    endforeach()
    set(_renames "")
    foreach(sym ${ICO_TABLE_SYMBOLS})
        list(APPEND _renames "${sym}=ico_ref_${sym}")
    endforeach()
    set_source_files_properties(${_refs} PROPERTIES COMPILE_DEFINITIONS "${_renames}")
    ico_ref_absent(ico_ref_ "${_symbols_pal}" "${CMAKE_CURRENT_BINARY_DIR}/ref/absent.c")
    list(APPEND _refs "${CMAKE_CURRENT_BINARY_DIR}/ref/absent.c")
    # each other disc's reference (jpn, kor, ntsc, aug6, jun26, cn), when its ELF is present:
    # ico_ref_<slug>_<name>, gen_data_c.py --version <slug>, and
    # ICO_TABLES_TEST_<SLUG> for tables_test's table of references
    set(_refs_other "")
    set(_refs_defs "")
    foreach(_slug jpn kor ntsc aug6 jun26 cn chn)
        string(TOUPPER "${_slug}" _up)
        if(NOT EXISTS "${ICO_BASE_ELF_${_up}}")
            continue()
        endif()
        set(_deps_slug "${_gen}" "${CMAKE_SOURCE_DIR}/tools/gen_ee_layout.py"
            "${ICO_BASE_ELF_${_up}}"
            "${CMAKE_SOURCE_DIR}/config/data_schema.${_slug}.txt"
            "${CMAKE_SOURCE_DIR}/config/data_members.${_slug}.txt"
            "${CMAKE_SOURCE_DIR}/config/ee_layout.${_slug}.txt"
            "${CMAKE_SOURCE_DIR}/config/motion_bits.${_slug}.txt"
            "${CMAKE_SOURCE_DIR}/config/symbol_addrs.${_slug}.txt"
            "${CMAKE_SOURCE_DIR}/config/symbol_addrs.${_slug}.data.txt")
        set(_refs_slug "")
        ico_disc_members(${_slug} _members_slug _symbols_slug)
        foreach(m ${_members_slug})
            set(out "${CMAKE_CURRENT_BINARY_DIR}/ref_${_slug}/${m}.c")
            add_custom_command(
                OUTPUT "${out}"
                COMMAND "${ICO_DATA_PYTHON}" "${_gen}" --version ${_slug} --c "${m}" --symbol-map
                        --elf "${ICO_BASE_ELF_${_up}}" --out "${out}"
                DEPENDS ${_deps_slug}
                WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}"
                COMMENT "Generating the ${_slug} reference data table ${m}"
                VERBATIM)
            list(APPEND _refs_slug "${out}")
        endforeach()
        set(_renames_slug "")
        foreach(sym ${ICO_TABLE_SYMBOLS})
            list(APPEND _renames_slug "${sym}=ico_ref_${_slug}_${sym}")
        endforeach()
        set_source_files_properties(${_refs_slug} PROPERTIES COMPILE_DEFINITIONS "${_renames_slug}")
        ico_ref_absent(ico_ref_${_slug}_ "${_symbols_slug}"
                       "${CMAKE_CURRENT_BINARY_DIR}/ref_${_slug}/absent.c")
        list(APPEND _refs_slug "${CMAKE_CURRENT_BINARY_DIR}/ref_${_slug}/absent.c")
        list(APPEND _refs_other ${_refs_slug})
        list(APPEND _refs_defs ICO_TABLES_TEST_${_up}=1)
    endforeach()
    add_executable(tables_test test/tables_test.c tables.c ${ICO_TABLE_SOURCES} ${_refs}
                               ${_refs_other})
    if(_refs_defs)
        target_compile_definitions(tables_test PRIVATE ${_refs_defs})
    endif()
    ico_include_dirs(sugipon _incs)
    target_include_directories(tables_test PRIVATE ${_incs} "${CMAKE_CURRENT_SOURCE_DIR}"
                               "${CMAKE_SOURCE_DIR}")
    target_compile_definitions(tables_test PRIVATE ${ICO_GAME_DEFINITIONS})
    set_source_files_properties(${ICO_TABLE_EE_SYMBOLS} TARGET_DIRECTORY tables_test
                                PROPERTIES COMPILE_DEFINITIONS ICO_EE_SYMBOLS_STUBS=1)
    target_compile_options(tables_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_GAME_LAYOUT_OPTIONS}
                           ${ICO_GAME_WARNINGS})
    target_link_libraries(tables_test PRIVATE ico_port_data)
    if(ICO_RUN_TESTS)
        # through the VFS from the disc image when it is present, else the ELF
        add_test(NAME tables_loader
                 COMMAND tables_test "${ICO_BASE_ELF}" "${ICO_DISC_IMAGE}")
        add_test(NAME tables_manifest
                 COMMAND "${ICO_DATA_PYTHON}" "${CMAKE_SOURCE_DIR}/tools/gen_data_desc.py"
                         --check-manifest --elf "${ICO_BASE_ELF}"
                 WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}")
        # each other disc's set against its ELF (through the VFS when its
        # image is present), each ELF refused by the other's set (the PAL
        # ELF); skipped (77) without that disc's ELF
        foreach(_slug jpn kor ntsc aug6 jun26 cn chn)
            string(TOUPPER "${_slug}" _up)
            add_test(NAME tables_loader_${_slug}
                     COMMAND tables_test --set ${_slug} "${ICO_BASE_ELF_${_up}}"
                             "${ICO_DISC_IMAGE_${_up}}" --other "${ICO_BASE_ELF}")
            set_tests_properties(tables_loader_${_slug} PROPERTIES SKIP_RETURN_CODE 77)
            if(EXISTS "${ICO_BASE_ELF_${_up}}")
                add_test(NAME tables_manifest_${_slug}
                         COMMAND "${ICO_DATA_PYTHON}" "${CMAKE_SOURCE_DIR}/tools/gen_data_desc.py"
                                 --check-manifest --version ${_slug} --elf "${ICO_BASE_ELF_${_up}}"
                         WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}")
            else()
                add_test(NAME tables_manifest_${_slug} COMMAND "${CMAKE_COMMAND}" -E echo
                         "tables_manifest_${_slug}: no ${ICO_BASE_ELF_${_up}}: skipped")
                set_tests_properties(tables_manifest_${_slug} PROPERTIES DISABLED TRUE)
            endif()
        endforeach()
    endif()
else()
    message(STATUS "ico: no base ELF or pyelftools: the table loader's reference test is not built")
endif()
