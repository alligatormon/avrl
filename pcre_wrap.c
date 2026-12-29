#include "pcre_wrap.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

regex_match *avrl_regex_compile(char *pattern)
{
	regex_match *re = calloc(1, sizeof(*re));
	if (!re)
		return NULL;
	re->pattern = strdup(pattern ? pattern : "");
	/* PCRE2 owns its JIT data inside the compiled code; no separate JIT
	 * stack is ever assigned (a shared stack would race between threads). */
	re->jstack = NULL;

	char errbuf[256];
	PCRE2_SIZE err_off = 0;
	re->regex_compiled = pcre2_local_compile(pattern ? pattern : "", 0,
						 /* jit */ 1, errbuf, sizeof(errbuf),
						 &err_off, &re->jit);
	if (!re->regex_compiled) {
		fprintf(stderr, "avrl: could not compile regex '%s': %s\n",
			pattern ? pattern : "", errbuf);
		free(re->pattern);
		free(re);
		return NULL;
	}
	/* JIT failure is not fatal: re->jit is 0 and matching falls back to
	 * the interpreter (pcre2_local_match picks the entry point). */

	re->match_context = pcre2_local_match_context();
	if (!re->match_context) {
		fprintf(stderr, "avrl: out of memory for regex match context\n");
		pcre2_local_code_free(re->regex_compiled);
		free(re->pattern);
		free(re);
		return NULL;
	}

	/* The name table has the same layout PCRE1's pcre_fullinfo returned:
	 * per entry, a 2-byte big-endian group number, then the NUL-terminated
	 * name, padded to the entry size. Filled once here; callers walk it
	 * directly instead of querying the pattern on every match. */
	uint32_t nc = 0, esz = 0;
	const void *ntab = NULL;
	if (pcre2_pattern_info(re->regex_compiled, PCRE2_INFO_NAMECOUNT, &nc) == 0 &&
	    pcre2_pattern_info(re->regex_compiled, PCRE2_INFO_NAMEENTRYSIZE, &esz) == 0 &&
	    pcre2_pattern_info(re->regex_compiled, PCRE2_INFO_NAMETABLE, &ntab) == 0 &&
	    nc > 0 && esz > 0 && ntab) {
		re->pcre_name_count = (int)nc;
		re->pcre_name_entry_size = (int)esz;
		re->pcre_name_table = (const unsigned char *)ntab;
	}

	return re;
}

void avrl_regex_free(regex_match *re)
{
	if (!re)
		return;
	if (re->pattern)
		free(re->pattern);
	/* pcre2_code_free also releases the JIT data owned by the code. */
	if (re->regex_compiled)
		pcre2_local_code_free(re->regex_compiled);
	if (re->match_context)
		pcre2_local_match_context_free(re->match_context);
	/* re->jstack is always NULL; nothing to free. */
	free(re);
}

int avrl_regex_exec_at(regex_match *re, const char *subject, size_t subject_len,
		       PCRE2_SIZE start_offset, uint32_t options,
		       pcre2_match_data **out_md, avrl_log_level ll)
{
	if (out_md)
		*out_md = NULL;
	if (!re || !re->regex_compiled || !out_md)
		return 0;
	/* Match data belongs to one thread: create it per call, never store
	 * it in the shared regex_match. */
	pcre2_match_data *md = pcre2_local_match_data(re->regex_compiled);
	if (!md)
		return 0;
	int rc = pcre2_local_match(re->regex_compiled, md, re->match_context,
				   re->jit, subject, subject_len, start_offset,
				   options);
	if (rc <= 0) {
		if (rc < 0 && rc != PCRE2_ERROR_NOMATCH && ll.pcre > 0)
			fprintf(stderr, "avrl: pcre2 match error %d for /%s/\n",
				rc, re->pattern ? re->pattern : "");
		/* rc == 0 (output buffer too small) cannot happen with match
		 * data sized from the pattern; treat it defensively as no
		 * captures. */
		pcre2_local_match_data_free(md);
		return 0;
	}
	*out_md = md;
	return rc;
}

int avrl_regex_exec(regex_match *re, const char *subject, size_t subject_len,
		    pcre2_match_data **out_md, avrl_log_level ll)
{
	return avrl_regex_exec_at(re, subject, subject_len, 0, 0, out_md, ll);
}