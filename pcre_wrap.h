#pragma once
#include "common/pcre_parser.h"
#include "log.h"

/*
 * Thin PCRE2 wrapper for avrl. Reuses alligator's `regex_match` struct (the
 * shared owner of the compiled pattern and its shared read-only match
 * context) and the common pcre2_local helpers, so ovector handling lives in
 * one place and no dependency beyond libpcre2-8 is added.
 *
 * Thread model: a compiled regex_match is read-only and safe to share
 * between threads. pcre2_match_data belongs to ONE thread, so the exec
 * functions below create it per call and hand it back through an out
 * parameter; it is never stored in the shared regex_match.
 */

regex_match *avrl_regex_compile(char *pattern);
void avrl_regex_free(regex_match *re);

/*
 * Match `re` against subject (exactly subject_len bytes; not assumed
 * NUL-terminated). On a match, returns the number of captured pairs (> 0)
 * and stores freshly allocated per-call match data in *out_md. The caller
 * reads capture offsets with pcre2_get_ovector_pointer() (group i span is
 * [ov[2*i], ov[2*i+1]); unset groups are PCRE2_UNSET) and MUST release the
 * match data with pcre2_local_match_data_free(). On no match or error,
 * returns 0 and sets *out_md to NULL; real errors are logged when
 * ll.pcre > 0.
 */
int avrl_regex_exec(regex_match *re, const char *subject, size_t subject_len,
		    pcre2_match_data **out_md, avrl_log_level ll);

/*
 * As avrl_regex_exec(), but starting the match at start_offset and passing
 * PCRE2 match options such as PCRE2_ANCHORED.
 */
int avrl_regex_exec_at(regex_match *re, const char *subject, size_t subject_len,
		       PCRE2_SIZE start_offset, uint32_t options,
		       pcre2_match_data **out_md, avrl_log_level ll);