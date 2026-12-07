// Original IJG 6 library bindings. PORTING.md records the source and ABI evidence.
// Unique bodies were checked against the retail instruction stream; callback tables
// and callers disambiguate identical allocation, destruction and empty routines.

// LIBRARY: ROADRASH 0x004244e0
// jpeg_abort

// LIBRARY: ROADRASH 0x00424510
// jpeg_destroy

// LIBRARY: ROADRASH 0x00424530
// jpeg_alloc_quant_table

// LIBRARY: ROADRASH 0x00424550
// jpeg_alloc_huff_table

// LIBRARY: ROADRASH 0x00424570
// jpeg_create_decompress

// LIBRARY: ROADRASH 0x004245e0
// jpeg_destroy_decompress

// LIBRARY: ROADRASH 0x004245f0
// jpeg_read_header

// LIBRARY: ROADRASH 0x00424660
// jpeg_consume_input

// LIBRARY: ROADRASH 0x00424720
// default_decompress_parms

// LIBRARY: ROADRASH 0x004248c0
// jpeg_finish_decompress

// LIBRARY: ROADRASH 0x00424970
// jpeg_start_decompress

// LIBRARY: ROADRASH 0x00424a00
// output_pass_setup

// LIBRARY: ROADRASH 0x00424ab0
// jpeg_read_scanlines

// LIBRARY: ROADRASH 0x00424b60
// jpeg_stdio_src

// LIBRARY: ROADRASH 0x00424bd0
// init_source

// LIBRARY: ROADRASH 0x00424be0
// fill_input_buffer

// LIBRARY: ROADRASH 0x00424c50
// skip_input_data

// LIBRARY: ROADRASH 0x00424c80
// term_source

// LIBRARY: ROADRASH 0x00424c90
// jinit_d_coef_controller

// LIBRARY: ROADRASH 0x00424d20
// start_iMCU_row

// LIBRARY: ROADRASH 0x00424d80
// start_output_pass

// LIBRARY: ROADRASH 0x00424d90
// decompress_onepass

// LIBRARY: ROADRASH 0x00425020
// dummy_consume_data

// LIBRARY: ROADRASH 0x00425030
// jinit_color_deconverter

// LIBRARY: ROADRASH 0x00425290
// ycc_rgb_convert

// LIBRARY: ROADRASH 0x004253f0
// null_convert

// LIBRARY: ROADRASH 0x00425470
// grayscale_convert

// LIBRARY: ROADRASH 0x00425490
// ycck_cmyk_convert

// LIBRARY: ROADRASH 0x00425610
// start_pass_dcolor

// LIBRARY: ROADRASH 0x00425620
// jinit_inverse_dct

// LIBRARY: ROADRASH 0x004256a0
// start_pass

// LIBRARY: ROADRASH 0x00425930
// jpeg_make_d_derived_tbl

// LIBRARY: ROADRASH 0x00425af0
// jpeg_fill_bit_buffer

// LIBRARY: ROADRASH 0x00425c00
// jpeg_huff_decode

// LIBRARY: ROADRASH 0x00425d10
// jinit_huff_decoder

// LIBRARY: ROADRASH 0x00425d50
// start_pass_huff_decoder

// LIBRARY: ROADRASH 0x00425ea0
// decode_mcu

// LIBRARY: ROADRASH 0x00426350
// process_restart

// LIBRARY: ROADRASH 0x004263d0
// jinit_input_controller

// LIBRARY: ROADRASH 0x00426450
// per_scan_setup

// LIBRARY: ROADRASH 0x004265e0
// latch_quant_tables

// LIBRARY: ROADRASH 0x00426690
// finish_input_pass

// LIBRARY: ROADRASH 0x004266a0
// consume_markers

// LIBRARY: ROADRASH 0x00426760
// initial_setup

// LIBRARY: ROADRASH 0x00426940
// reset_input_controller

// LIBRARY: ROADRASH 0x00426980
// jinit_d_main_controller

// LIBRARY: ROADRASH 0x00426a60
// alloc_funny_pointers

// LIBRARY: ROADRASH 0x00426b30
// start_pass_main

// LIBRARY: ROADRASH 0x00426ba0
// make_funny_pointers

// LIBRARY: ROADRASH 0x00426d30
// process_data_simple_main

// LIBRARY: ROADRASH 0x00426da0
// process_data_context_main

// LIBRARY: ROADRASH 0x00426ee0
// set_wraparound_pointers

// LIBRARY: ROADRASH 0x00427030
// set_bottom_pointers

// LIBRARY: ROADRASH 0x004270d0
// process_data_crank_post

// LIBRARY: ROADRASH 0x00427100
// jpeg_resync_to_restart

// LIBRARY: ROADRASH 0x00427210
// next_marker

// LIBRARY: ROADRASH 0x00427340
// jinit_marker_reader

// LIBRARY: ROADRASH 0x004273c0
// get_app0

// LIBRARY: ROADRASH 0x00427660
// get_app14

// LIBRARY: ROADRASH 0x00427840
// skip_variable

// LIBRARY: ROADRASH 0x004278f0
// read_markers

// LIBRARY: ROADRASH 0x00427c90
// get_soi

// LIBRARY: ROADRASH 0x00427d40
// get_sof

// LIBRARY: ROADRASH 0x004280c0
// get_sos

// LIBRARY: ROADRASH 0x00428490
// get_dac

// LIBRARY: ROADRASH 0x00428650
// get_dht

// LIBRARY: ROADRASH 0x004289c0
// get_dqt

// LIBRARY: ROADRASH 0x00428c80
// get_dri

// LIBRARY: ROADRASH 0x00428d90
// first_marker

// LIBRARY: ROADRASH 0x00428e40
// read_restart_marker

// LIBRARY: ROADRASH 0x00428ed0
// reset_marker_reader

// LIBRARY: ROADRASH 0x00428f00
// jpeg_calc_output_dimensions

// LIBRARY: ROADRASH 0x00429130
// use_merged_upsample

// LIBRARY: ROADRASH 0x004291e0
// jinit_master_decompress

// LIBRARY: ROADRASH 0x00429210
// master_selection

// LIBRARY: ROADRASH 0x004293a0
// prepare_range_limit_table

// LIBRARY: ROADRASH 0x00429420
// prepare_for_output_pass

// LIBRARY: ROADRASH 0x00429570
// finish_output_pass

// LIBRARY: ROADRASH 0x00429590
// jinit_merged_upsampler

// LIBRARY: ROADRASH 0x00429700
// start_pass_merged_upsample

// LIBRARY: ROADRASH 0x00429720
// merged_2v_upsample

// LIBRARY: ROADRASH 0x004297e0
// merged_1v_upsample

// LIBRARY: ROADRASH 0x00429810
// h2v1_merged_upsample

// LIBRARY: ROADRASH 0x004299a0
// h2v2_merged_upsample

// LIBRARY: ROADRASH 0x00429c00
// jinit_d_post_controller

// LIBRARY: ROADRASH 0x00429c90
// start_pass_dpost

// LIBRARY: ROADRASH 0x00429d60
// post_process_1pass

// LIBRARY: ROADRASH 0x00429de0
// post_process_prepass

// LIBRARY: ROADRASH 0x00429e80
// post_process_2pass

// LIBRARY: ROADRASH 0x00429f10
// jinit_upsampler

// LIBRARY: ROADRASH 0x0042a130
// start_pass_upsample

// LIBRARY: ROADRASH 0x0042a150
// sep_upsample

// LIBRARY: ROADRASH 0x0042a240
// fullsize_upsample

// LIBRARY: ROADRASH 0x0042a250
// noop_upsample

// LIBRARY: ROADRASH 0x0042a260
// int_upsample

// LIBRARY: ROADRASH 0x0042a390
// h2v1_upsample

// LIBRARY: ROADRASH 0x0042a400
// h2v2_upsample

// LIBRARY: ROADRASH 0x0042a490
// h2v1_fancy_upsample

// LIBRARY: ROADRASH 0x0042a5a0
// h2v2_fancy_upsample

// LIBRARY: ROADRASH 0x0042a770
// jpeg_std_error

// LIBRARY: ROADRASH 0x0042a7c0
// error_exit

// LIBRARY: ROADRASH 0x0042a7e0
// output_message

// LIBRARY: ROADRASH 0x0042a810
// emit_message

// LIBRARY: ROADRASH 0x0042a840
// format_message

// LIBRARY: ROADRASH 0x0042a8f0
// reset_error_mgr

// LIBRARY: ROADRASH 0x0042a900
// jpeg_idct_float

// LIBRARY: ROADRASH 0x0042ad90
// jpeg_idct_ifast

// LIBRARY: ROADRASH 0x0042b240
// jpeg_idct_islow

// LIBRARY: ROADRASH 0x0042b9b0
// jpeg_idct_4x4

// LIBRARY: ROADRASH 0x0042be30
// jpeg_idct_2x2

// LIBRARY: ROADRASH 0x0042c080
// jpeg_idct_1x1

// LIBRARY: ROADRASH 0x0042c0c0
// jinit_memory_mgr

// LIBRARY: ROADRASH 0x0042c200
// alloc_small

// LIBRARY: ROADRASH 0x0042c340
// out_of_memory

// LIBRARY: ROADRASH 0x0042c360
// alloc_large

// LIBRARY: ROADRASH 0x0042c400
// alloc_sarray

// LIBRARY: ROADRASH 0x0042c4b0
// alloc_barray

// LIBRARY: ROADRASH 0x0042c570
// request_virt_sarray

// LIBRARY: ROADRASH 0x0042c5e0
// request_virt_barray

// LIBRARY: ROADRASH 0x0042c650
// realize_virt_arrays

// LIBRARY: ROADRASH 0x0042c7f0
// access_virt_sarray

// LIBRARY: ROADRASH 0x0042c940
// do_sarray_io

// LIBRARY: ROADRASH 0x0042c9d0
// access_virt_barray

// LIBRARY: ROADRASH 0x0042cb20
// do_barray_io

// LIBRARY: ROADRASH 0x0042cbb0
// free_pool

// LIBRARY: ROADRASH 0x0042ccb0
// self_destruct

// LIBRARY: ROADRASH 0x0042ccf0
// jpeg_get_small

// LIBRARY: ROADRASH 0x0042cd00
// jpeg_free_small

// LIBRARY: ROADRASH 0x0042cd10
// jpeg_get_large

// LIBRARY: ROADRASH 0x0042cd20
// jpeg_free_large

// LIBRARY: ROADRASH 0x0042cd30
// jpeg_mem_available

// LIBRARY: ROADRASH 0x0042cd40
// jpeg_open_backing_store

// LIBRARY: ROADRASH 0x0042cd50
// jpeg_mem_init

// LIBRARY: ROADRASH 0x0042cd60
// jpeg_mem_term

// LIBRARY: ROADRASH 0x0042cd70
// jinit_1pass_quantizer

// LIBRARY: ROADRASH 0x0042ce00
// create_colormap

// LIBRARY: ROADRASH 0x0042cf80
// select_ncolors

// LIBRARY: ROADRASH 0x0042d060
// output_value

// LIBRARY: ROADRASH 0x0042d080
// create_colorindex

// LIBRARY: ROADRASH 0x0042d1f0
// largest_input_value

// LIBRARY: ROADRASH 0x0042d220
// alloc_fs_workspace

// LIBRARY: ROADRASH 0x0042d270
// start_pass_1_quant

// LIBRARY: ROADRASH 0x0042d360
// create_odither_tables

// LIBRARY: ROADRASH 0x0042d3e0
// make_odither_array

// LIBRARY: ROADRASH 0x0042d440
// color_quantize

// LIBRARY: ROADRASH 0x0042d500
// color_quantize3

// LIBRARY: ROADRASH 0x0042d5c0
// quantize_ord_dither

// LIBRARY: ROADRASH 0x0042d700
// quantize3_ord_dither

// LIBRARY: ROADRASH 0x0042d830
// quantize_fs_dither

// LIBRARY: ROADRASH 0x0042da40
// finish_pass_1_quant

// LIBRARY: ROADRASH 0x0042da50
// new_color_map_1_quant

// LIBRARY: ROADRASH 0x0042da60
// jinit_2pass_quantizer

// LIBRARY: ROADRASH 0x0042db90
// init_error_limit

// LIBRARY: ROADRASH 0x0042dc30
// start_pass_2_quant

// LIBRARY: ROADRASH 0x0042dd40
// prescan_quantize

// LIBRARY: ROADRASH 0x0042ddd0
// pass2_no_dither

// LIBRARY: ROADRASH 0x0042deb0
// fill_inverse_cmap

// LIBRARY: ROADRASH 0x0042dfb0
// find_nearby_colors

// LIBRARY: ROADRASH 0x0042e1a0
// find_best_colors

// LIBRARY: ROADRASH 0x0042e330
// pass2_fs_dither

// LIBRARY: ROADRASH 0x0042e6a0
// finish_pass1

// LIBRARY: ROADRASH 0x0042e6c0
// select_colors

// LIBRARY: ROADRASH 0x0042e750
// update_box

// LIBRARY: ROADRASH 0x0042ebb0
// median_cut

// LIBRARY: ROADRASH 0x0042ed20
// find_biggest_color_pop

// LIBRARY: ROADRASH 0x0042ed50
// find_biggest_volume

// LIBRARY: ROADRASH 0x0042ed70
// compute_color

// LIBRARY: ROADRASH 0x0042ef00
// finish_pass2

// LIBRARY: ROADRASH 0x0042ef10
// new_color_map_2_quant

// The four helpers at 0x0042ef20..0x0042efa0 have FUNCTION bindings in jutils.c
// under jconfig.h's existing exported names.

// Read-only IJG tables. Their image values and indexed references distinguish
// these from similarly named tables in the progressive decoder source.
// GLOBAL: ROADRASH 0x00462018
// aanscales

// GLOBAL: ROADRASH 0x00462098
// aanscalefactor

// GLOBAL: ROADRASH 0x004620d8
// extend_test

// GLOBAL: ROADRASH 0x00462118
// extend_offset

// GLOBAL: ROADRASH 0x00462158
// jpeg_std_message_table

// GLOBAL: ROADRASH 0x00462348
// first_pool_slop

// GLOBAL: ROADRASH 0x00462350
// extra_pool_slop

// GLOBAL: ROADRASH 0x00462358
// base_dither_matrix

// GLOBAL: ROADRASH 0x00462458
// RGB_order

// GLOBAL: ROADRASH 0x00462468
// jpeg_zigzag_order

// GLOBAL: ROADRASH 0x00462568
// jpeg_natural_order

