/*
TAG_VALIDATE_CLAIMS.H

(port) tag_validate.c's claims - a bit for each byte of the largest tag
cache - cleared before a map's check and kept while another map's tags are
checked.

The 64-bit desktop clients' Halo 3 tag cache is 256 MB of address space
(halo_port_capacity.h, a Halo 3 level's room) and the claims 64 MB with
it. Cleared and copied whole they would all be memory in use at every map,
in every mode. There only the words a check has set are cleared and
copied: the rest are zero as they began, so a map's check takes what its
own size needs. The other builds clear and copy them whole, as before.

Included by tag_validate.c alone, where its claims are declared.
*/

#ifndef __TAG_VALIDATE_CLAIMS_H
#define __TAG_VALIDATE_CLAIMS_H

#ifdef HALO_PORT_H3_WHOLE_LEVELS

/* the words of the claims that may hold a bit: none past them does */
static unsigned long tag_validate_claim_words;

/* (a claim to end, a byte's offset in the tag cache) */
#define CLAIM_WORDS_SET(end) \
	do \
	{ \
		unsigned long words_ = ((unsigned long)(end) + CLAIM_BITS - 1) / CLAIM_BITS; \
		if (words_ > (unsigned long)CLAIM_WORDS) \
			words_ = CLAIM_WORDS; \
		if (words_ > tag_validate_claim_words) \
			tag_validate_claim_words = words_; \
	} while (0)

/* (the kept state's own count) */
#define CLAIM_WORDS_KEPT_FIELD unsigned long claim_words;

#define CLAIMS_CLEAR() \
	do \
	{ \
		memset(tag_validate_claims, 0, tag_validate_claim_words * sizeof(*tag_validate_claims)); \
		tag_validate_claim_words = 0; \
	} while (0)

#define CLAIMS_KEEP(kept) \
	do \
	{ \
		(kept)->claim_words = tag_validate_claim_words; \
		memcpy((kept)->claims, tag_validate_claims, (kept)->claim_words * sizeof((kept)->claims[0])); \
	} while (0)

/* (the other map's claims past the kept ones cleared, the kept ones back) */
#define CLAIMS_RESTORE(kept) \
	do \
	{ \
		if (tag_validate_claim_words > (kept)->claim_words) \
			memset(tag_validate_claims + (kept)->claim_words, 0, \
				(tag_validate_claim_words - (kept)->claim_words) * sizeof(*tag_validate_claims)); \
		memcpy(tag_validate_claims, (kept)->claims, (kept)->claim_words * sizeof((kept)->claims[0])); \
		tag_validate_claim_words = (kept)->claim_words; \
	} while (0)

#else

#define CLAIM_WORDS_SET(end)
#define CLAIM_WORDS_KEPT_FIELD
#define CLAIMS_CLEAR() memset(tag_validate_claims, 0, CLAIM_WORDS * sizeof(*tag_validate_claims))
#define CLAIMS_KEEP(kept) memcpy((kept)->claims, tag_validate_claims, sizeof((kept)->claims))
#define CLAIMS_RESTORE(kept) memcpy(tag_validate_claims, (kept)->claims, sizeof((kept)->claims))

#endif

#endif // __TAG_VALIDATE_CLAIMS_H
